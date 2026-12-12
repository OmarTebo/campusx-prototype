'use strict';

const http = require('node:http');
const env = require('../config/env');

const cameraHost = String(process.env.CV_WEB_HOST || 'cv-headcounter').trim();
const cameraPort = Number.parseInt(process.env.CV_WEB_PORT || '5000', 10);
const previewUrl = `http://${cameraHost}:${cameraPort}/`;
let activeOperation = null;

function getJson(url, timeoutMs = 700) {
  return new Promise((resolve) => {
    const request = http.get(url, { headers: { accept: 'application/json' } }, (response) => {
      let body = '';
      response.setEncoding('utf8');
      response.on('data', (chunk) => {
        body += chunk;
        if (body.length > 64 * 1024) request.destroy(new Error('CV health response too large'));
      });
      response.on('end', () => {
        if (response.statusCode !== 200) return resolve(null);
        try {
          const parsed = JSON.parse(body);
          resolve(parsed && typeof parsed === 'object' ? parsed : null);
        } catch {
          resolve(null);
        }
      });
    });
    request.setTimeout(timeoutMs, () => request.destroy(new Error('CV health timeout')));
    request.on('error', () => resolve(null));
  });
}

async function getStatus() {
  const snapshot = await getJson(`http://${cameraHost}:${cameraPort}/json`);

  const cameraRunning = Boolean(snapshot);

  return {
    enabled: true,
    configured: true,
    running: cameraRunning,
    partiallyRunning: false,
    busy: Boolean(activeOperation),
    operation: activeOperation ? activeOperation.name : null,
    camera: {
      running: cameraRunning,
      managed: false,
      pid: null,
      currentPeople: Number.isFinite(Number(snapshot?.raw)) ? Number(snapshot.raw) : null,
      inferenceMs: Number.isFinite(Number(snapshot?.infer_ms)) ? Number(snapshot.infer_ms) : null,
      lastFrameAt: snapshot?.ts || null,
    },
    bridge: {
      running: false,
      managed: false,
      pid: null,
    },
    previewUrl,
    scripts: {
      start: false,
      stop: false,
      python: false,
      camera: false,
      bridge: false,
    },
  };
}

async function waitForActiveOperation(requestedName) {
  if (!activeOperation || activeOperation.name === requestedName) return;
  const current = activeOperation;
  let timer;
  const timedOut = new Promise((resolve, reject) => {
    timer = setTimeout(() => {
      const error = new Error(`Timed out waiting for the in-progress Computer Vision ${current.name} request to finish.`);
      error.code = 'CV_OPERATION_WAIT_TIMEOUT';
      reject(error);
    }, env.cvOperationWaitMs);
    if (timer.unref) timer.unref();
  });
  try {
    await Promise.race([current.promise.catch(() => undefined), timedOut]);
  } finally {
    clearTimeout(timer);
  }
}

function runOperation(name, fn) {
  if (activeOperation) {
    if (activeOperation.name === name) return activeOperation.promise;
    const error = new Error(`Computer Vision is already processing a ${activeOperation.name} request.`);
    error.code = 'CV_OPERATION_IN_PROGRESS';
    throw error;
  }

  const operation = { name, promise: null };
  operation.promise = Promise.resolve()
    .then(fn)
    .finally(() => {
      if (activeOperation === operation) activeOperation = null;
    });
  activeOperation = operation;
  return operation.promise;
}

async function start() {
  const error = new Error('Computer Vision start/stop is managed by Docker, not by the backend.');
  error.code = 'CV_PLATFORM_UNSUPPORTED';
  throw error;
}

async function stop() {
  const error = new Error('Computer Vision start/stop is managed by Docker, not by the backend.');
  error.code = 'CV_PLATFORM_UNSUPPORTED';
  throw error;
}

module.exports = { getStatus, start, stop };
