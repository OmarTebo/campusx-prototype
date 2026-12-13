'use strict';

require('dotenv').config();

const sql = require('mssql');
const env = require('../config/env');

function requiredEnv(name) {
  const value = String(process.env[name] || '').trim();
  if (!value) throw new Error(`${name} is required. Set it in .env or the process environment.`);
  return value;
}

function booleanEnv(name, fallback) {
  const raw = process.env[name];
  if (raw === undefined || raw === '') return fallback;
  const value = String(raw).trim().toLowerCase();
  if (['true', '1', 'yes', 'on'].includes(value)) return true;
  if (['false', '0', 'no', 'off'].includes(value)) return false;
  throw new Error(`${name} must be true or false`);
}

const server = requiredEnv('SQL_SERVER');
const database = requiredEnv('SQL_DATABASE');
const encrypt = booleanEnv('SQL_ENCRYPT', true);
const trustServerCertificate = booleanEnv('SQL_TRUST_SERVER_CERTIFICATE', true);

const sqlUsername = requiredEnv('SQL_USERNAME');
const sqlPassword = requiredEnv('SQL_PASSWORD');

if (env.sqlPoolMin > env.sqlPoolMax) {
  throw new Error('SQL_POOL_MIN cannot be greater than SQL_POOL_MAX.');
}

// Tedious driver config object (Linux-compatible, pure-JS).
const config = {
  server,
  database,
  user: sqlUsername,
  password: sqlPassword,
  port: 1433,
  connectionTimeout: env.sqlConnectionTimeoutMs,
  requestTimeout: env.sqlRequestTimeoutMs,
  pool: {
    max: env.sqlPoolMax,
    min: env.sqlPoolMin,
    idleTimeoutMillis: env.sqlPoolIdleTimeoutMs,
  },
  options: {
    encrypt,
    trustServerCertificate,
    enableArithAbort: true,
  },
};

let activePool = null;
let connectingPromise = null;
let lastFailure = null;
let lastFailureAt = 0;

async function createPool() {
  const candidate = new sql.ConnectionPool(config);
  candidate.on('error', (error) => {
    console.error('[SQL Server] Pool error:', error.message);
    if (activePool === candidate) activePool = null;
  });
  await candidate.connect();
  await candidate.request().query('SELECT 1 AS ok');
  return candidate;
}

async function getPool() {
  if (activePool?.connected) return activePool;
  if (connectingPromise) return connectingPromise;

  const now = Date.now();
  if (lastFailure && now - lastFailureAt < env.sqlRetryCooldownMs) {
    throw lastFailure;
  }

  connectingPromise = (async () => {
    try {
      if (activePool) {
        try { await activePool.close(); } catch { /* stale pool; discard */ }
        activePool = null;
      }
      const pool = await createPool();
      activePool = pool;
      lastFailure = null;
      lastFailureAt = 0;
      console.log(`[SQL Server] Connected to ${database} on ${server}`);
      return pool;
    } catch (error) {
      lastFailure = error;
      lastFailureAt = Date.now();
      console.error('[SQL Server] Connection failed:', error.message);
      throw error;
    } finally {
      connectingPromise = null;
    }
  })();

  return connectingPromise;
}

async function closePool() {
  // Wait for an in-flight connection before closing; otherwise a late-resolving
  // connect() could publish a pool after shutdown already cleaned up.
  if (connectingPromise) {
    try { await connectingPromise; } catch { /* connection already failed */ }
  }
  const pool = activePool;
  activePool = null;
  if (pool) {
    try { await pool.close(); } catch { /* already closed */ }
  }
}

function isConnectionError(error) {
  const code = String(error?.code || '').toUpperCase();
  const name = String(error?.name || '');
  return name === 'ConnectionError' || ['ESOCKET', 'ECONNCLOSED', 'ENOTOPEN', 'ECONNRESET', 'ETIMEDOUT'].includes(code);
}

function invalidatePool(error) {
  if (error && !isConnectionError(error)) return false;
  const stale = activePool;
  activePool = null;
  if (error) {
    lastFailure = error;
    lastFailureAt = Date.now();
  }
  if (stale) {
    try { void stale.close(); } catch { /* ignore stale close error */ }
  }
  return true;
}

function getPoolState() {
  return {
    connected: Boolean(activePool?.connected),
    connecting: Boolean(connectingPromise),
    lastError: lastFailure?.message || null,
  };
}

/**
 * Backwards-compatible thenable for the ~50 legacy `await poolPromise` calls.
 * Unlike a real Promise, it reconnects on every use instead of staying rejected.
 */
const poolPromise = {
  then(onFulfilled, onRejected) {
    return getPool().then(onFulfilled, onRejected);
  },
  catch(onRejected) {
    return getPool().catch(onRejected);
  },
  finally(onFinally) {
    return getPool().finally(onFinally);
  },
  get [Symbol.toStringTag]() {
    return 'Promise';
  },
};

const poolCompatibility = {
  get connected() { return Boolean(activePool?.connected); },
  get connecting() { return Boolean(connectingPromise); },
  request() {
    if (!activePool?.connected) {
      throw new Error('SQL pool is not connected. Use getPool() before issuing a request.');
    }
    return activePool.request();
  },
};

module.exports = {
  sql,
  configSummary: { server, database, driver: 'tedious', trustedConnection: false },
  getPool,
  closePool,
  invalidatePool,
  isConnectionError,
  getPoolState,
  poolPromise,
  get pool() { return poolCompatibility; },
};
