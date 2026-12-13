'use strict';

/**
 * CampusX access policy — the single source of truth for route access.
 *
 * Public routes are declared exactly once in PUBLIC_ROUTE_RULES, mirroring
 * src/docs/contract.js. Everything else mounted under /api/v1 requires either a
 * valid dashboard session cookie (campusx_session, resolved once by
 * middleware/dashboardAuth.sessionMiddleware) or a valid X-API-Key header.
 *
 * Callers:
 *   - app.js: createApiAccessGuard(...) mounted on /api/v1 and
 *     /api/v1/computer-vision, so the public bypass exists in one place.
 *   - middleware/dashboardAuth.js: isPublicRequest() replaces the local
 *     `req.path === '/health'` bypass.
 *   - middleware/security.js: isPublicRequest() and allowsSseQueryKey()
 *     replace local path literals; role guards come from requireRole().
 *
 * Rule changes belong here, never inside individual route handlers.
 */

const env = require('../config/env');

const SESSION_COOKIE_NAME = 'campusx_session';

/** Methods that may mutate state; exposed so role rules can target writes only. */
const WRITE_METHODS = Object.freeze(['POST', 'PUT', 'PATCH', 'DELETE']);

/**
 * Public routes per contract.js. Matching is case-insensitive (Express routing
 * is case-insensitive by default) and ignores trailing slashes. Prefix rules
 * are supported for future namespaces but none are needed today, because
 * /auth/account and /auth/admin/* are session-protected.
 */
const PUBLIC_ROUTE_RULES = Object.freeze([
  { path: '/api/v1/health', methods: ['GET', 'HEAD'], note: 'Liveness JSON (contract: public)' },
  { path: '/docs', methods: ['GET', 'HEAD'], note: 'Human-readable contract landing page' },
  { path: '/docs/contract.json', methods: ['GET', 'HEAD'], note: 'Machine-readable contract JSON' },
  { path: '/auth/login', methods: ['POST'], note: 'Dashboard session login' },
  { path: '/auth/logout', methods: ['POST'], note: 'Dashboard session logout' },
  { path: '/auth/register', methods: ['POST'], note: 'Dashboard signup' },
  { path: '/auth/session', methods: ['GET', 'HEAD'], note: 'Session probe; 401 JSON when signed out' },
  { path: '/login.html', methods: ['GET', 'HEAD'], note: 'Legacy standalone login page' },
  { path: '/login', methods: ['GET', 'HEAD'], note: 'Legacy login redirect' },
  { path: '/register.html', methods: ['GET', 'HEAD'], note: 'Legacy standalone register page' },
  { path: '/register', methods: ['GET', 'HEAD'], note: 'Legacy register redirect' },
]);

/** SSE clients (EventSource) cannot set headers; this one route accepts ?apiKey=. */
const SSE_QUERY_KEY_PATH = '/api/v1/stream';

function normalizePath(value) {
  let full = String(value || '/');
  if (!full.startsWith('/')) full = `/${full}`;
  try {
    full = decodeURIComponent(full);
  } catch {
    // Malformed escape sequences keep the raw path; routing will reject them.
  }
  full = full.replace(/\/{2,}/g, '/');
  if (full.length > 1) full = full.replace(/\/+$/, '');
  return full || '/';
}

/**
 * Full request path, independent of where a middleware is mounted. Express sets
 * req.baseUrl to the mount prefix ('/api/v1'), so both global middleware and
 * router-level middleware classify the same URL identically.
 */
function requestPath(req) {
  const base = req && typeof req.baseUrl === 'string' ? req.baseUrl : '';
  const path = req && typeof req.path === 'string' ? req.path : '/';
  return normalizePath(`${base}${path}`);
}

function methodMatches(methods, method) {
  const list = methods || ['*'];
  if (list.includes('*')) return true;
  const upper = String(method || 'GET').toUpperCase();
  return list.includes(upper) || (upper === 'HEAD' && list.includes('GET'));
}

function matchesRule(rule, path, method) {
  if (!methodMatches(rule.methods, method)) return false;
  const target = path.toLowerCase();
  if (rule.prefix) {
    const prefix = String(rule.prefix).toLowerCase().replace(/\/+$/, '');
    return target === prefix || target.startsWith(`${prefix}/`);
  }
  return target === String(rule.path || '').toLowerCase();
}

function matchingPublicRule(req) {
  const path = requestPath(req);
  const method = String(req?.method || 'GET').toUpperCase();
  return PUBLIC_ROUTE_RULES.find((rule) => matchesRule(rule, path, method)) || null;
}

function isPublicRequest(req) {
  return Boolean(matchingPublicRule(req));
}

function allowsSseQueryKey(req) {
  return requestPath(req).toLowerCase() === SSE_QUERY_KEY_PATH;
}

function isWriteRequest(req) {
  return WRITE_METHODS.includes(String(req?.method || 'GET').toUpperCase());
}

/** Observability helper: never use the result to make an auth decision twice. */
function classifyRequest(req) {
  const rule = matchingPublicRule(req);
  return {
    method: String(req?.method || 'GET').toUpperCase(),
    path: requestPath(req),
    access: rule ? 'public' : 'protected',
    public: Boolean(rule),
    note: rule ? rule.note : 'Dashboard session or X-API-Key required',
  };
}

const ROLE_FAILURES = Object.freeze({
  admin: { code: 'ADMIN_REQUIRED', message: 'Administrator access is required.' },
});

/**
 * Role guard for session-authenticated routes (used by admin account routes).
 * API-key principals are machine credentials and carry no dashboard role.
 */
function requireRole(role, options = {}) {
  const fallback = ROLE_FAILURES[role] || {
    code: 'FORBIDDEN',
    message: `Role '${role}' is required.`,
  };
  const code = options.code || fallback.code;
  const message = options.message || fallback.message;
  return function roleGuard(req, res, next) {
    if (!req.dashboardUser) {
      return res.status(401).json({
        status: 'error',
        error: { code: 'AUTH_REQUIRED', message: 'Please sign in.' },
      });
    }
    if (req.dashboardUser.role !== role) {
      return res.status(403).json({ status: 'error', error: { code, message } });
    }
    return next();
  };
}

/**
 * Write-only role guard. Existing API writes stay open to any authenticated
 * principal; this is the single hook for tightening them later without
 * touching route handlers.
 */
function requireWriteAccess(role, options = {}) {
  const guard = requireRole(role, options);
  return function writeRoleGuard(req, res, next) {
    if (!isWriteRequest(req)) return next();
    return guard(req, res, next);
  };
}

/**
 * Unified /api/v1 guard: public routes pass; otherwise a dashboard session OR a
 * configured API key is accepted. `requireApiKey` is injected by app.js so this
 * module stays free of middleware dependencies (no require cycles).
 *
 * Error semantics are part of the frontend contract:
 *   - no session and no key      -> 401 AUTH_REQUIRED (dashboard UI redirects)
 *   - supplied key is wrong      -> 401 API_KEY_INVALID (UI may prompt again)
 *   - dashboard auth uninitialized and no key -> 503 AUTH_NOT_CONFIGURED
 */
function suppliedApiKey(req) {
  if (typeof req.get === 'function') {
    const header = req.get('x-api-key');
    if (header) return header;
  }
  return allowsSseQueryKey(req) ? (req.query.apiKey ?? req.query.api_key) : undefined;
}

function createApiAccessGuard({ requireApiKey, isAuthConfigured } = {}) {
  if (typeof requireApiKey !== 'function') {
    throw new TypeError('createApiAccessGuard requires a requireApiKey middleware');
  }
  return function apiAccessGuard(req, res, next) {
    if (isPublicRequest(req)) return next();
    if (req.dashboardUser) return next();
    // Machine credentials do not depend on SQL dashboard accounts, so a valid
    // key is honoured even while /auth initialization is still running.
    if (env.apiKey) {
      if (!suppliedApiKey(req)) {
        if (typeof isAuthConfigured === 'function' && !isAuthConfigured()) {
          return res.status(503).json({
            status: 'error',
            error: {
              code: 'AUTH_NOT_CONFIGURED',
              message: 'Dashboard authentication is not initialized.',
            },
          });
        }
        return res.status(401).json({
          status: 'error',
          error: {
            code: 'AUTH_REQUIRED',
            message: 'Please sign in to CampusX or send a valid X-API-Key header.',
          },
        });
      }
      return requireApiKey(req, res, next);
    }
    if (typeof isAuthConfigured === 'function' && !isAuthConfigured()) {
      return res.status(503).json({
        status: 'error',
        error: {
          code: 'AUTH_NOT_CONFIGURED',
          message: 'Dashboard authentication is not initialized.',
        },
      });
    }
    return res.status(401).json({
      status: 'error',
      error: { code: 'AUTH_REQUIRED', message: 'Please sign in to CampusX.' },
    });
  };
}

module.exports = {
  SESSION_COOKIE_NAME,
  WRITE_METHODS,
  PUBLIC_ROUTE_RULES,
  requestPath,
  isPublicRequest,
  allowsSseQueryKey,
  isWriteRequest,
  classifyRequest,
  requireRole,
  requireWriteAccess,
  createApiAccessGuard,
};
