'use strict';

/**
 * Device-capability policy — the only place that decides whether a device may
 * report a metric (read) or accept an actuator command (write).
 *
 * Source of truth: dbo.Device_Capabilities (DeviceTypeId, MetricId,
 * CapabilityType IN ('read','write','event')), joined to dbo.Metrics.
 *
 * Documented fallback / allow rules:
 *   1. A device type with no capability rows is treated as "undeclared": all
 *      readings and commands are accepted. Seed data has no capability rows yet,
 *      so this preserves every existing device/telemetry path.
 *   2. Telemetry is authorized by a `read` or `event` capability for the metric.
 *      Once a type declares read capabilities, an undeclared metric is denied
 *      per reading, so Stage 2.2 per-reading fault isolation still holds
 *      (valid sibling readings in the same MQTT batch are persisted).
 *   3. Commands are authorized by `write` capabilities. Commands mapped to a
 *      metric (COMMAND_METRIC_MAP) must have that metric declared. Commands
 *      with no metric mapping (for example the generic `set_state`) are
 *      accepted as soon as the type declares any write capability.
 *   4. CAPABILITY_ENFORCEMENT=false disables rules 2-3 without code changes.
 *
 * Capability changes made through the API invalidate the cache immediately;
 * direct SQL edits are picked up after CAPABILITY_CACHE_TTL_SECONDS.
 */

const env = require('../config/env');
const { sql } = require('../db/sqlserver');

const READ_CAPABILITY_TYPES = Object.freeze(['read', 'event']);
const WRITE_CAPABILITY_TYPES = Object.freeze(['write']);

/**
 * Command verbs that address one specific metric. Everything else (notably
 * `set_state`, which targets the generic relay_state audit row) is treated as
 * a generic actuator command and only needs a declared write capability.
 */
const COMMAND_METRIC_MAP = Object.freeze({
  set_brightness: 'brightness',
  set_fan: 'fan_state',
  set_fan_state: 'fan_state',
  set_mode: 'fan_mode',
  set_speed: 'fan_speed',
});

/** deviceTypeId -> { expiresAt, capabilities: [{ type, metricCode }] } */
const capabilityCache = new Map();

function normalize(value) {
  return String(value ?? '').trim().toLowerCase();
}

function allow(code, reason) {
  return { allowed: true, code, reason };
}

function deny(code, reason) {
  return { allowed: false, code, reason };
}

async function loadDeclaredCapabilities(executor, deviceTypeId) {
  const cacheKey = Number(deviceTypeId);
  const now = Date.now();
  const cached = capabilityCache.get(cacheKey);
  if (cached && cached.expiresAt > now) return cached.capabilities;

  const result = await executor.request()
    .input('deviceTypeId', sql.Int, cacheKey)
    .query(`
      SELECT dc.CapabilityType AS capabilityType, m.MetricCode AS metricCode
      FROM dbo.Device_Capabilities dc
      INNER JOIN dbo.Metrics m ON m.MetricId = dc.MetricId
      WHERE dc.DeviceTypeId = @deviceTypeId
    `);

  const capabilities = result.recordset.map((row) => ({
    type: normalize(row.capabilityType),
    metricCode: normalize(row.metricCode),
  }));
  capabilityCache.set(cacheKey, {
    expiresAt: now + env.capabilityCacheTtlSeconds * 1000,
    capabilities,
  });
  return capabilities;
}

async function safeLoadDeclaredCapabilities(executor, deviceTypeId) {
  try {
    return await loadDeclaredCapabilities(executor, deviceTypeId);
  } catch (error) {
    console.warn(`[CapabilityPolicy] Lookup failed for device type ${deviceTypeId} (${error.message}); falling back to allow.`);
    return null;
  }
}

/** Authorize one telemetry reading for a device type. Never throws on DB failure. */
async function authorizeReading({ executor, deviceTypeId, metricCode }) {
  if (!env.capabilityEnforcement) {
    return allow('CAPABILITY_ENFORCEMENT_DISABLED', 'Capability enforcement is disabled by CAPABILITY_ENFORCEMENT.');
  }
  if (deviceTypeId == null || !Number.isInteger(Number(deviceTypeId))) {
    return allow('CAPABILITY_UNDECLARED', 'Device type is unknown; capability checks skipped.');
  }

  const capabilities = await safeLoadDeclaredCapabilities(executor, deviceTypeId);
  if (!capabilities) return allow('CAPABILITY_LOOKUP_FAILED', 'Capability lookup failed; reading accepted by fallback.');

  const reads = capabilities.filter((capability) => READ_CAPABILITY_TYPES.includes(capability.type));
  if (reads.length === 0) {
    return allow('CAPABILITY_UNDECLARED', 'Device type declares no read capabilities; reading accepted by fallback.');
  }

  const wanted = normalize(metricCode);
  if (reads.some((capability) => capability.metricCode === wanted)) {
    return allow('CAPABILITY_GRANTED', `Metric '${metricCode}' is a declared read capability.`);
  }
  return deny('CAPABILITY_NOT_DECLARED', `Metric '${metricCode}' is not a declared read capability of device type ${deviceTypeId}.`);
}

/** Authorize an actuator command for a device type. Never throws on DB failure. */
async function authorizeCommand({ executor, deviceTypeId, commandType }) {
  if (!env.capabilityEnforcement) {
    return allow('CAPABILITY_ENFORCEMENT_DISABLED', 'Capability enforcement is disabled by CAPABILITY_ENFORCEMENT.');
  }
  if (deviceTypeId == null || !Number.isInteger(Number(deviceTypeId))) {
    return allow('CAPABILITY_UNDECLARED', 'Device type is unknown; capability checks skipped.');
  }

  const capabilities = await safeLoadDeclaredCapabilities(executor, deviceTypeId);
  if (!capabilities) return allow('CAPABILITY_LOOKUP_FAILED', 'Capability lookup failed; command accepted by fallback.');

  const writes = capabilities.filter((capability) => WRITE_CAPABILITY_TYPES.includes(capability.type));
  if (writes.length === 0) {
    return allow('CAPABILITY_UNDECLARED', 'Device type declares no write capabilities; command accepted by fallback.');
  }

  const verb = normalize(commandType);
  const mappedMetric = COMMAND_METRIC_MAP[verb];
  if (!mappedMetric) {
    return allow(
      'CAPABILITY_GENERIC_COMMAND',
      `Command '${verb}' has no metric mapping; accepted because the device type declares write capabilities.`
    );
  }
  if (writes.some((capability) => capability.metricCode === normalize(mappedMetric))) {
    return allow('CAPABILITY_GRANTED', `Command '${verb}' maps to declared write metric '${mappedMetric}'.`);
  }
  return deny(
    'CAPABILITY_NOT_DECLARED',
    `Command '${verb}' targets metric '${mappedMetric}', which is not a declared write capability of device type ${deviceTypeId}.`
  );
}

/** Call after any dbo.Device_Capabilities write; omit id to clear everything. */
function invalidateCapabilityCache(deviceTypeId) {
  if (deviceTypeId == null) {
    capabilityCache.clear();
    return;
  }
  capabilityCache.delete(Number(deviceTypeId));
}

module.exports = {
  READ_CAPABILITY_TYPES,
  WRITE_CAPABILITY_TYPES,
  COMMAND_METRIC_MAP,
  authorizeReading,
  authorizeCommand,
  invalidateCapabilityCache,
};
