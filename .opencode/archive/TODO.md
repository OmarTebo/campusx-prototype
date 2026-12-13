# TODO.md — CampusX Docker Deployment Build Plan

Status: Phases 0-9 complete (forge done). Phase 10 verification pending.

---
## COMPLETED (committed)

### Phase 0: Housekeeping (git + .gitignore) ✅
- [x] `.gitignore` added: `node_modules/`, `.pio/`, `.run/`, `logs/`, `wifi_secrets.h`, `.env`, `*.db`, `*.log`, `__pycache__/`, `*.pyc`
- [x] Removed `espcam-firmware/.pio/` build artifacts from git
- [x] Commit: `chore: add .gitignore, remove build artifacts`

### Phase 1: Backend — SQL Driver Swap (msnodesqlv8 → tedious) ✅
- [x] `package.json`: removed `msnodesqlv8`, added `tedious`
- [x] `src/db/sqlserver.js`: rewritten for tedious config object (no ODBC string)
- [x] `.env`: `HOST=127.0.0.1` (local), `SQL_TRUSTED_CONNECTION=false`, `SQL_DRIVER=tedious`, `SQL_USERNAME=sa`
- [x] `Dockerfile`: node:18-alpine, `npm ci --omit=dev`
- [x] Commit: `feat: switch SQL driver from msnodesqlv8 to tedious for Linux Docker`

### Phase 2: Backend — Remove Windows-Only CV Code ✅
- [x] `computerVisionManager.js`: stripped PowerShell/WMI; HTTP health check only; start/stop return `CV_PLATFORM_UNSUPPORTED`
- [x] Commit: `feat: remove Windows-only CV process manager, keep HTTP health check only`

### Phase 3: Frontend — Extract to Separate Directory ✅
- [x] Copied `backend/public/` → `frontend/`
- [x] `frontend/Dockerfile`: nginx:alpine serving static assets
- [x] `frontend/nginx.conf`: reverse-proxy `/api` → `backend:3000`, SSE unbuffered
- [x] Commit: `feat: extract frontend to separate directory for independent deployment`

### Phase 4: CV Headcounter — Dockerize headcount/ ✅
- [x] `headcount/requirements.txt`: Flask, opencv-python, ultralytics, python-dotenv, requests
- [x] Copied `yolov8n.pt` from `computer-vision/` → `headcount/`
- [x] `web_count1.py`: SOURCE from env, YOLO loaded in background thread, `/json` returns `raw` key
- [x] `headcount/Dockerfile`: python:3.11-slim, OpenCV system libs
- [x] Commit: `feat: dockerize headcount CV service with requirements, model, and env-driven source`

### Phase 5: CV Bridge — Dockerize computer-vision/ ✅
- [x] `computer-vision/.env` (Docker): `MQTT_HOST=mqtt`, `CV_JSON_URL=http://cv-headcounter:5000/json`
- [x] `computer-vision/Dockerfile`: python:3.11-slim
- [x] Commit: `feat: add Dockerfile for MQTT bridge (computer-vision)`

### Phase 6: SQL Server — Docker + Init Script ✅
- [x] `sqlserver-init/01-create-database.sql` — base schema
- [x] `sqlserver-init/02-seed-people-counter.sql` — seeds people-counter-lab-01 device
- [x] `sqlserver-init/03-dashboard-accounts.sql` — DashboardAccounts migration
- [x] `sqlserver-init/04-occupancy-automation.sql` — automation settings table
- [x] `sqlserver-init/05-add-requested-by.sql` — Commands.RequestedBy column
- [x] `sqlserver-init/06-seed-alert-rules.sql` — default temperature alert rules
- [x] Commit: `feat: add SQL Server init scripts (schema, people-counter seed, migrations)`

### Phase 7: docker-compose.yml (root) ✅
- [x] 6 services: mqtt, sqlserver, backend, cv-headcounter, mqtt-bridge, frontend
- [x] Service deps, env vars, ports, volumes all defined
- [x] `docker-compose config` validates successfully
- [x] Commit: `feat: add docker-compose.yml, mosquitto.conf, and init volume for full stack`

### Phase 8: ESP-CAM Firmware (not Docker — flashed to hardware) ✅
- [x] `main.cpp`: `WiFi.setHostname("esp-counter")`, mDNS (`esp-counter.local`), `MDNS.update()` in loop
- [x] NVS (Preferences) WiFi credential storage: namespace "wifi_config", keys "ssid"/"pass"
- [x] Captive portal `/wifi-config` (GET form, POST save + restart), `/wifi-reset` (POST clear + restart)
- [x] 4Hz background JPEG buffer; `/jpg` serves instantly
- [x] `WiFi.mode(WIFI_AP_STA)` — AP at 192.168.4.1 + STA to saved credentials
- [x] Removed hardcoded WiFi secrets from `wifi_secrets.example.h`
- [x] Commit: `feat: espcam AP+STA mode, NVS WiFi credentials, captive portal, 4Hz JPEG buffer`

### Phase 9: Endpoint Consistency Audit ✅
- [x] `headcount/web_count1.py` `/json` → `raw` key (bridge expects `snapshot.get("raw")`)
- [x] `mqtt_bridge.py` `CV_JSON_URL` → `http://cv-headcounter:5000/json` (compose override)
- [x] `mqtt_bridge.py` `MQTT_HOST` → `mqtt` (compose override)
- [x] `web_count_campusx.py` `HOST` → `0.0.0.0` (container bind)
- [x] `web_count_campusx.py` removed `cv2.CAP_DSHOW` (Linux incompatible)
- [x] Backend `CORS_ORIGINS` → includes `http://frontend:80` (compose override)
- [x] Commit: `fix: CV web host default 0.0.0.0, remove Windows-only CAP_DSHOW`

---
## REMAINING

### Phase 10: Verification (NOT YET DONE)
- [ ] `docker-compose config` — already validated manually ✅
- [ ] `docker-compose build` all services build
- [ ] `docker-compose up -d` all services start
- [ ] `curl http://localhost:3000/api/v1/health` returns OK
- [ ] `curl http://localhost:5000/json` returns `{raw, infer_ms, ts}`
- [ ] MQTT bridge publishes `people_count` to `smart-campus/telemetry`
- [ ] ESP-CAM firmware compiles with PlatformIO (`pio run -e hiwonder-s3`)
- [ ] ESP-CAM mDNS discoverable as `esp-counter.local` on LAN
- [ ] End-to-end: ESP-CAM → /jpg → headcount /json → mqtt_bridge → MQTT → backend → SQL Server → SSE → dashboard

### Pre-flight checklist before `docker-compose up`
- [ ] Set `$env:SA_PASSWORD` to a strong password (required by sqlserver container)
- [ ] Set `$env:API_KEY` if desired (optional, empty = no API key guard)
- [ ] In `docker-compose.yml`, replace `espcam:192.168.x.x` with the ESP-CAM's actual DHCP IP
- [ ] Or set `CV_SOURCE=http://esp-counter.local:80/jpg` if accessing from host machine (not container)
- [ ] ESP-CAM flashed to hardware and on the same LAN as the Docker host
