'use strict';

const env = require('../config/env');

class HttpError extends Error {
  constructor(status, code, message) {
    super(message);
    this.status = status;
    this.code = code;
  }
}

function asyncHandler(fn) {
  return function wrapped(req, res, next) {
    Promise.resolve(fn(req, res, next)).catch(next);
  };
}

function databaseErrorNumber(error) {
  return Number(error?.number ?? error?.originalError?.info?.number ?? 0);
}

/**
 * Translate SQL Server constraint violations into API errors so raw 500s never
 * leak. 2627/2601 = unique primary/unique key, 547 = FK or CHECK constraint.
 */
function normalizeDatabaseError(error) {
  const number = databaseErrorNumber(error);
  if (number === 2627 || number === 2601) {
    return new HttpError(409, 'DUPLICATE_RESOURCE', 'A record with the same unique code/key already exists.');
  }
  if (number === 547) {
    return new HttpError(400, 'VALIDATION_ERROR', 'A referenced record does not exist, or a value violates a database constraint.');
  }
  return error;
}

function errorHandler(err, req, res, next) { // eslint-disable-line no-unused-vars
  const error = normalizeDatabaseError(err);
  const status = Number.isInteger(error.status) ? error.status : 500;
  if (status >= 500) console.error(`[HTTP ${req.method} ${req.originalUrl}]`, err.stack || err.message);
  res.status(status).json({
    status: 'error',
    error: {
      code: error.code || (status === 500 ? 'INTERNAL_ERROR' : 'REQUEST_ERROR'),
      message: status === 500 && env.nodeEnv === 'production' ? 'Internal server error' : error.message,
    },
  });
}

module.exports = { HttpError, asyncHandler, errorHandler };
