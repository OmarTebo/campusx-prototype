# CampusX Master TODO (Tracks `MASTER_PLAN.md`)

**Rule:** Update statuses here after each completed step. Always check `CONTEXT.MD` before editing.

---

## Stage 1: Dev Bind Mounts, Bandwidth Cuts & Portability (HIGHEST PRIO)
- [x] **1.1 Git & `.gitignore` prep:** Un-ignored `.env.example` and `wifi_secrets.example.h` in `.gitignore`; created root `.env.example`.
- [x] **1.2 Clean `docker-compose.yml`:** Removed RPi5 comments; parameterized secrets via `.env` with defaults; added idempotent `mssql-init` reusing `mcr.microsoft.com/mssql/server:2022-latest` (`sqlcmd -b`); fixed missing `USE CampusX;` in `sqlserver-init/05-add-requested-by.sql`.
- [x] **1.3 Create `docker-compose.dev.yml`:** Bind-mounted `CampusX_Backend_v2/src`, `CampusX_Backend_v2/scripts`, `frontend/`, `headcount/web_count1.py`, and `CampusX_Backend_v2/computer-vision/mqtt_bridge.py`; added zero-dep polling watcher `CampusX_Backend_v2/scripts/dev-watch.js` (replaces `node --watch` which missed Windows bind-mount edits); exposes `3000:3000`.
- [x] **1.4 Slim `mqtt-bridge` image:** Pointed `CampusX_Backend_v2/computer-vision/Dockerfile` to pinned `requirements-bridge.txt` (`paho-mqtt==2.2.0`, `python-dotenv==1.2.4`). Built & verified: **9.76 GB → 205 MB**.
- [x] **1.5 Pin `headcount` pip versions (CPU-only + ByteTrack `lap`):** Updated `headcount/requirements.txt` & `headcount/Dockerfile` to CPU-only `torch==2.14.1+cpu`, `torchvision==0.29.1+cpu`, `opencv-python-headless==4.14.0.94`, `lap==0.5.14`, `Flask==3.1.3`, `numpy==2.4.6`, `python-dotenv==1.2.4`, `requests==2.34.2`, `ultralytics==8.4.216`, with build-time sanity check and env-driven `CV_IMGSZ` (default `320`) in `headcount/web_count1.py`. Built remotely via GitHub Actions (not rebuilt/pulled locally).
- [x] **1.6 Spam-test dev & registry flow:** Verified `dev-watch.js` auto-restart on edit (<2s, zero rebuild), `frontend/` live nginx bind-mount refresh, `mssql-init` repeated runs (`Rooms=2, Nodes=2, Devices=2, Metrics=10, AlertRules=2`), and Docker Hub publish + pull (`docker.io/omartebo/campusx-frontend:latest`).
- [x] **1.7 GitHub / Registry CI/CD & Teammate Portability:** Root `origin` set to `https://github.com/OmarTebo/campusx-prototype.git`, converted `CampusX_Backend_v2`, `CampusX-Firmware`, and `headcount` into monorepo directories, `gh` CLI authenticated as `OmarTebo`, Docker Hub authenticated as `omartebo`, `docker-compose.prod.yml` defaults to `omartebo`. Pushed `main` and verified green on GitHub Actions CI (`49033342064`, `49037512998`).

## Stage 2: Deep Code Audit & Grounding Fixes ("Dig the Past")
- [x] **2.1 Consolidate single Debug UI:** Gated `CampusX_Backend_v2/src/app.js` static/HTML routes behind `SERVE_STATIC_PUBLIC` (`true` by default for standalone dev, `false` in `docker-compose.yml`). Verified `:80` serves `frontend/` (`200`) while `:3000` serves pure API/auth/docs (`3000/login.html` → `404`).
- [x] **2.2 Backend grounding fixes (`CampusX_Backend_v2/src/`):**
  - Refactored `telemetryService.js` for per-reading fault isolation (invalid/non-finite/`-127` temperature sentinel/unregistered `metricCode`/missing device skipped individually without rolling back valid sibling readings) and added `mqttService.js` skipped-reading logging.
  - Added `invalidatePool()` / `isConnectionError()` in `sqlserver.js` so dropped SQL connections clear `activePool` cleanly and recover on subsequent messages without crashing Node.
  - Verified `npm run check:syntax` (31 files `OK`) and live mixed MQTT payload (`stage2-mixed-1797119962`: 2 valid readings persisted in `dbo.Telemetry`, 3 bad readings skipped).
- [x] **2.3 `board3` bounds fix & contract audit:**
  - Fixed NUL-bounds / `snprintf` truncation in `CampusX-Firmware/board3/src/unit_common.cpp`, bumped `telem_smoke.cpp` payload buffer `512` → `1024`, added truncation guards, and validated `set_state` command type/values.
  - Fixed `mod_fan_cmd.cpp` missing `"readings"` array key, fixed `telem_fan_cmd.cpp` missing `g_mqtt.begin()`/`g_mqtt.run()` + `mod_fan_cmd_set_active(true)` + `#include "tests/mod_fan_cmd.h"` + `platformio.ini` `+<tests/mod_fan_cmd.cpp>`.
  - Compile-verified `pio run -d CampusX-Firmware/board3 -e telem_smoke -e telem_fan_cmd` (both `SUCCESS`, compile-only). *(Remaining contract note for Stage 4.2: `mqtt_v2.cpp` uses `strstr` instead of `ArduinoJson` for command parsing.)*

## Stage 3: Backend Re-architecture & Minimal Debug UI
- [x] **3.1 Isolate auth & capability policy:** Added `src/policy/accessPolicy.js` (single public-route table, unified `campusx_session` OR `X-API-Key` guard, `requireRole`/`requireWriteAccess`) and `src/policy/capabilityPolicy.js` (`dbo.Device_Capabilities` read/write decisions, sparse-table fallback-allow, cache invalidation, per-reading denials). Removed the `/health` literals from `dashboardAuth.js`/`security.js`, made `X-API-Key` alone sufficient for `/api/v1/*`, and added the `location ^~ /docs` proxy to `frontend/nginx.conf`. Verified 35 syntax files `OK`, 3-file compose config, live 200/401 checks (`/docs/contract.json` JSON, `/api/v1/health` public, protected GET/write rejected unauthenticated), CV `:5000/json` 200, and `esp32-lab-03` latest telemetry (7 metrics) after reload.
- [x] **3.2 Verify provisioning & dynamic metrics:** Added SQL constraint normalization in `src/middleware/errors.js` (`2627`/`2601` → `409 DUPLICATE_RESOURCE`, `547` → `400 VALIDATION_ERROR`). Live-verified `POST/GET/PATCH` for `/rooms`, `/nodes`, `/devices`, `/metrics`, `/device-capabilities`: valid create `201`, missing/invalid fields + bad FK `400`, duplicate code/unique triple `409`, empty PATCH `400`, valid PATCH `200`. Registered `test_stage32_metric` via `POST /api/v1/metrics`, published it over MQTT to `esp32-lab-03`, and read it back from `GET /telemetry/latest` + `dbo.Telemetry` with no backend restart (StartedAt unchanged). Proved real capability enforcement on device type 6: allowed `test_stage32_metric` persisted while undeclared `humidity` was skipped individually (`CAPABILITY_NOT_DECLARED`), `POST /commands set_fan` returned `403 CAPABILITY_DENIED`, cache invalidation was immediate. Deleted all temp rows/accounts (0 leftovers); `esp32-lab-03` resumed 7-metric ingestion after the 30s stale-cache TTL for direct SQL deletes. `check:syntax` OK.
- [ ] **3.3 Keep `frontend/` as minimal Debug UI:** Live telemetry viewer, quick provisioning forms, command sender, CV health/count panel.

## Stage 4: Core Use Cases (Priority Order)
- [ ] **4.1 People Counting / Occupancy:** End-to-end `ESP-CAM or test source -> cv-headcounter -> mqtt-bridge -> MQTT -> backend -> SQL Server -> SSE -> Debug UI`.
- [ ] **4.2 Bidirectional Fan Control:** End-to-end `Debug UI / POST /api/v1/commands -> MQTT -> board3 (or simulated responder) -> response/state -> Device_States (relay_state) -> SSE -> Debug UI`.

## Stage 5: Frontend Grand Remake + Alert Rules (Final Stage)
- [ ] **5.1 New SPA frontend:** React / Vite / Vue app with dev hot-reload and multi-stage `nginx:alpine` prod build.
- [ ] **5.2 JSON Blynk-like grid widget engine:** Grid layout + widget registry driven by `GET /api/v1/metrics` and JSON configs.
- [ ] **5.3 Alert rules engine & UI:** Threshold alert rules, active alerts feed, acknowledge/resolve flows.

## On-Demand Packaging
- [ ] **P.1 Minimal colleague archive:** Stripped source zip (excluding `.pio/`, `node_modules/`, `__pycache__/`, `.git/`, `*.bin`, `*.elf`, `.env`, `wifi_secrets.h`) + `.env.example` + `README.md`.
