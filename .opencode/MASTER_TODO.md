# CampusX Master TODO (Tracks `MASTER_PLAN.md`)

**Rule:** Update statuses here after each completed step. Always check `CONTEXT.MD` before editing.

---

## Stage 1: Dev Bind Mounts, Bandwidth Cuts & Portability (HIGHEST PRIO)
- [x] **1.1 Git & `.gitignore` prep:** Un-ignored `.env.example` and `wifi_secrets.example.h` in `.gitignore`; created root `.env.example`.
- [x] **1.2 Clean `docker-compose.yml`:** Removed RPi5 comments; parameterized secrets via `.env` with defaults; added idempotent `mssql-init` reusing `mcr.microsoft.com/mssql/server:2022-latest` (`sqlcmd -b`); fixed missing `USE CampusX;` in `sqlserver-init/05-add-requested-by.sql`.
- [x] **1.3 Create `docker-compose.dev.yml`:** Bind-mounted `CampusX_Backend_v2/src`, `CampusX_Backend_v2/scripts`, `frontend/`, `headcount/web_count1.py`, and `CampusX_Backend_v2/computer-vision/mqtt_bridge.py`; added zero-dep polling watcher `CampusX_Backend_v2/scripts/dev-watch.js` (replaces `node --watch` which missed Windows bind-mount edits); exposes `3000:3000`.
- [x] **1.4 Slim `mqtt-bridge` image:** Pointed `CampusX_Backend_v2/computer-vision/Dockerfile` to pinned `requirements-bridge.txt` (`paho-mqtt==2.2.0`, `python-dotenv==1.2.4`). Built & verified: **9.76 GB → 205 MB**.
- [x] **1.5 Pin `headcount` pip versions:** Froze exact versions from working `cv-headcounter` image into `headcount/requirements.txt` (`Flask==3.1.3`, `numpy==2.4.6`, `opencv-python==4.14.0.94`, `python-dotenv==1.2.4`, `requests==2.34.2`, `torch==2.15.0`, `torchvision==0.29.2`, `ultralytics==8.4.216`, `ultralytics-platform==0.1.120`, `ultralytics-thop==2.2.5`). *(Optional future CI tweak: CPU-only PyTorch wheel index if GHCR/Docker Hub image size needs cutting below 10 GB.)*
- [x] **1.6 Spam-test dev & registry flow:** Verified `dev-watch.js` auto-restart on edit (<2s, zero rebuild), `frontend/` live nginx bind-mount refresh, `mssql-init` repeated runs (`Rooms=2, Nodes=2, Devices=2, Metrics=10, AlertRules=2`), and Docker Hub publish + pull (`docker.io/omartebo/campusx-frontend:latest`).
- [~] **1.7 GitHub / Registry CI/CD & Teammate Portability:** Root `origin` set to `https://github.com/OmarTebo/campusx-prototype.git`, `gh` CLI authenticated as `OmarTebo`, Docker Hub authenticated as `omartebo`, `docker-compose.prod.yml` defaults to `omartebo`. **Blocker before first `git push`:** `CampusX_Backend_v2`, `CampusX-Firmware`, and `headcount` are `160000` gitlinks without `.gitmodules` and have local commits not on teammate upstream repos — must convert to tracked monorepo folders (or fork submodules) before pushing `main` so teammates & CI get the files.

## Stage 2: Deep Code Audit & Git Hygiene ("Dig the Past")
- [ ] **2.1 Reconcile dirty working tree:** Review & commit current encoding/UI fixes across root, `CampusX_Backend_v2`, and `CampusX-Firmware`; consolidate `frontend/` as the single debug UI source (stop `CampusX_Backend_v2/public/` drift).
- [ ] **2.2 Backend audit:** Inspect `telemetryService.js`, `mqttService.js`, `commandResponseService.js`, `occupancyAutomationService.js`, `dashboardAuth.js`, `security.js`, `sqlserver.js` vs `sqlserver-init/*.sql`; log real bugs (SQL downtime, NaN/-127, schema mismatches).
- [ ] **2.3 CV & Firmware audit:** Verify `espcam-firmware` `/jpg` -> `web_count1.py` `/json` -> `mqtt_bridge.py` -> `telemetryService.js` contract, and `CampusX-Firmware/board3` topics/payloads vs `mqttTopics.js` / `contract.js` (using locally installed `pio`).

## Stage 3: Backend Re-architecture & Minimal Debug UI
- [ ] **3.1 Isolate auth & capability policy:** Extract `requireDashboardApi`, `apiKeyGuard`, and device-capability checks into a dedicated policy module; keep `/api/v1/health` contract-clean.
- [ ] **3.2 Verify provisioning & dynamic metrics:** Verify `POST/GET/PATCH` (`/rooms`, `/nodes`, `/devices`, `/metrics`, `/device-capabilities`) status codes (`201`/`400`/`409`) and dynamic `dbo.Metrics` ingestion with zero manual SQL.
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
