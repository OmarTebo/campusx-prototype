# CampusX Verified Code Shortcomings (Stage 2 Audit)

**Date:** 2026-12-13  
**Note:** Replaces earlier unverified assumptions. Every item below was verified directly in source files.

---

## 1. Dual Frontend Copy Drift (`frontend/` vs `CampusX_Backend_v2/public/`) — Medium
- `frontend/labs.js`, `frontend/login.js`, and `frontend/settings-account.js` contain newer auth/nginx fixes (`AUTH_REQUIRED` code check, `/index.html` redirect) that `CampusX_Backend_v2/public/` lacks.
- **Action:** Treat `frontend/` as the single canonical debug UI; stop maintaining `CampusX_Backend_v2/public/` separately (or sync/deprecate it).

## 2. Telemetry Batch All-or-Nothing Rollback (`telemetryService.js`) — High
- In `CampusX_Backend_v2/src/services/telemetryService.js`, `prepareStoredValue()` and missing-metric checks throw inside the single batch `sql.Transaction`.
- If one sensor in a 7-metric batch sends `NaN`/`null` or an unregistered metric, **all** valid readings in that message are rolled back.
- **Action:** Validate/skip invalid individual readings (log + track `skippedReadings`) instead of aborting valid siblings, or document strict-batch vs partial-save behavior.

## 3. Provisioning Ergonomics (`routes/api.js`) — Medium
- `POST/GET/PATCH` endpoints for `/rooms`, `/nodes`, `/devices`, `/metrics`, and `/device-capabilities` **already exist** (earlier docs claiming they were missing were false).
- However, `POST /nodes` requires integer `roomId` + `nodeTypeId`, and `POST /devices` requires integer `nodeId` + `deviceTypeId`. Accepting optional code/name lookups (`roomCode`, `nodeCode`, `nodeType`, `deviceType`) eliminates multi-step lookups.

## 4. Auth & Capability Policy Coupling (`app.js`, `security.js`, `dashboardAuth.js`) — Medium
- Route protection (`requireDashboardApi`, `apiKeyGuard`, `requireAdminApi`) is wired across `app.js` and individual routers rather than isolated in a single policy module.
- **Action:** Isolate into a central auth/capability policy module (Stage 3.1) so auth rules can be changed easily later.

## 5. Firmware Buffer & Pointer Bugs — Medium
- `CampusX-Firmware/board3/src/tests/telem_smoke.cpp`: `char payload[512]` is tight for 7 readings (whereas `MqttV2` sets buffer size to `1024`), and `unit_common.cpp` can return `used == bufLen`, causing `payload[used] = '\0'` out-of-bounds write.
- `espcam-firmware/src/main.cpp` (lines 86–90): accesses `fb->width`, `fb->height`, `fb->format` **after** `esp_camera_fb_return(fb)` on JPEG encode failure (use-after-return).
- `CampusX-Firmware/board3/src/mqtt_v2.cpp`: `_on_message` parses JSON via `strstr` instead of `ArduinoJson` (already declared in `platformio.ini`).

## 6. Unfinished Use Cases & Deferred Grand Remake — Planned
- **People counting / occupancy (Stage 4.1):** `cv-headcounter` (`CV_SOURCE=0` in compose) has no camera stream configured yet on Docker Desktop; needs test stream or physical `espcam` IP to verify full `ESP-CAM -> headcount -> mqtt-bridge -> backend -> SQL -> SSE` flow.
- **Fan control (Stage 4.2):** `board3` `telem_smoke` toggles a fake boolean, and `telem_fan_cmd` / real relay control need end-to-end command-response verification.
- **Frontend widget engine + Alert rules UI (Stage 5):** Deferred until backend/use-cases are solid; current `frontend/` remains a debug UI.
