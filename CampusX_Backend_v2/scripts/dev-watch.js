'use strict';

/**
 * Zero-dependency polling watcher for Docker bind mounts on Windows/macOS,
 * where inotify events do not propagate reliably into Linux containers.
 */
const fs = require('node:fs');
const path = require('node:path');
const { spawn } = require('node:child_process');

const ROOT_DIR = path.resolve(__dirname, '..');
const WATCH_DIR = path.join(ROOT_DIR, 'src');
const ENTRYPOINT = path.join(WATCH_DIR, 'server.js');
const POLL_MS = 800;

let child = null;
let restarting = false;
let snapshot = new Map();

function collectFiles(dir, acc = new Map()) {
  let entries = [];
  try {
    entries = fs.readdirSync(dir, { withFileTypes: true });
  } catch {
    return acc;
  }
  for (const entry of entries) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      collectFiles(full, acc);
    } else if (/\.(?:js|cjs|mjs|json)$/i.test(entry.name)) {
      try {
        const st = fs.statSync(full);
        acc.set(full, `${st.mtimeMs}:${st.size}`);
      } catch {
        // Ignore transient file states during atomic editor writes
      }
    }
  }
  return acc;
}

function findChangedFile(prev, next) {
  for (const [file, stamp] of next) {
    if (prev.get(file) !== stamp) return file;
  }
  for (const file of prev.keys()) {
    if (!next.has(file)) return file;
  }
  return null;
}

function startServer() {
  child = spawn(process.execPath, [ENTRYPOINT], {
    cwd: ROOT_DIR,
    stdio: 'inherit',
    env: process.env,
  });
  child.on('exit', (code, signal) => {
    child = null;
    if (restarting) {
      restarting = false;
      startServer();
    } else if (signal !== 'SIGTERM' && signal !== 'SIGINT') {
      console.error(`[dev-watch] Server exited (${code ?? signal}); waiting for file change...`);
    }
  });
}

function restartServer(changedPath) {
  console.log(`[dev-watch] Change detected (${path.relative(ROOT_DIR, changedPath)}); restarting...`);
  if (!child) {
    startServer();
    return;
  }
  restarting = true;
  const dying = child;
  dying.kill('SIGTERM');
  setTimeout(() => {
    if (child === dying) dying.kill('SIGKILL');
  }, 2000).unref();
}

snapshot = collectFiles(WATCH_DIR);
startServer();

const timer = setInterval(() => {
  const next = collectFiles(WATCH_DIR);
  const changed = findChangedFile(snapshot, next);
  if (changed) {
    snapshot = next;
    restartServer(changed);
  }
}, POLL_MS);

function shutdown(sig) {
  clearInterval(timer);
  if (child) {
    child.kill(sig);
  }
  process.exit(0);
}

process.on('SIGINT', () => shutdown('SIGINT'));
process.on('SIGTERM', () => shutdown('SIGTERM'));
