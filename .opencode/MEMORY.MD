# MEMORY.MD — General Project Memory (CampusX Docker Deployment)

## Project Structure (post-forge, commit 178969d)

```
campusx_prototype/
├── .opencode/              ← MEMORY.MD, CONTEXT.MD, SKILLS.MD, TODO.md
├── docker-compose.yml      ← 6 services: mqtt, sqlserver, backend, cv-headcounter, mqtt-bridge, frontend
├── mosquitto.conf          ← Mosquitto broker config (anonymous, port 1883)
├── sqlserver-init/         ← SQL Server init scripts mounted at /docker-entrypoint-initdb.d
│   ├── 01-create-database.sql     ← base schema (Devices, Metrics incl. people_count, Telemetry, etc.)
│   ├── 02-seed-people-counter.sql ← seeds Room lab-01, Node node-lab-01, Device people-counter-lab-01
│   ├── 03-dashboard-accounts.sql  ← DashboardAccounts table migration
│   ├── 04-occupancy-automation.sql ← Occupancy_Automation_Settings + RequestedBy column
│   ├── 05-add-requested-by.sql    ← Commands.RequestedBy column migration
│   └── 06-seed-alert-rules.sql    ← default temperature alert rules
├── frontend/               ← extracted from backend/public/, nginx reverse-proxy /api → backend:3000
│   ├── Dockerfile          ← nginx:alpine, serves static + reverse-proxy
│   ├── nginx.conf          ← /api → http://backend:3000, SSE unbuffered
│   └── (all HTML/CSS/JS dashboard assets)
├── headcount/              ← SUBMODULE: CV headcounter (Flask + YOLOv8n)
│   ├── Dockerfile          ← python:3.11-slim, OpenCV libs, ultralytics
│   ├── requirements.txt    ← Flask, opencv-python, ultralytics, python-dotenv, requests
│   ├── web_count1.py       ← /json returns {raw, infer_ms, ts}; SOURCE from CV_SOURCE env
│   ├── yolov8n.pt          ← copied from computer-vision/
│   ├── head_test.py, cam_test.py, test_image.py, README.md
├── CampusX_Backend_v2/     ← SUBMODULE: Node.js/Express backend (tedious driver)
│   ├── Dockerfile          ← node:18-alpine
│   ├── .env                ← local dev defaults (Docker overrides via compose)
│   ├── package.json        ← tedious replaces msnodesqlv8
│   ├── src/
│   │   ├── server.js       ← HTTP listen (port 3000), MQTT, SQL, auth retry
│   │   ├── app.js          ← Express routes, CV routes at /api/v1/computer-vision
│   │   ├── config/env.js   ← CORS_ORIGINS includes http://frontend:80
│   │   ├── db/sqlserver.js ← tedious config object (no ODBC connection string)
│   │   ├── services/computerVisionManager.js ← HTTP health check only (no PowerShell/WMI)
│   │   └── routes/api.js, computerVision.js, etc.
│   ├── computer-vision/    ← CampusX-adapted CV
│   │   ├── Dockerfile      ← python:3.11-slim, mqtt_bridge.py
│   │   ├── mqtt_bridge.py  ← reads /json from cv-headcounter:5000, publishes to MQTT mqtt:1883
│   │   ├── web_count_campusx.py ← HOST default 0.0.0.0, no CAP_DSHOW
│   │   ├── requirements.txt, yolov8n.pt
│   │   └── .env            ← Docker values (MQTT_HOST=mqtt, CV_JSON_URL=http://cv-headcounter:5000/json)
│   └── sql/                ← original SQL files (source for sqlserver-init/)
├── CampusX-Firmware/       ← SUBMODULE: ESP32 relay firmware (NOT Docker)
└── espcam-firmware/        ← NEW: ESP32-S3 WiFi cam firmware (flashed to hardware, NOT Docker)
    ├── src/main.cpp        ← AP+STA mode, NVS WiFi credentials, mDNS (esp-counter.local), 4Hz JPEG buffer
    ├── include/wifi_secrets.example.h ← notes that NVS replaces hardcoded secrets
    ├── include/wifi_secrets.h      ← gitignored real secrets (if any)
    ├── include/camera_pins.h
    ├── platformio.ini      ← hiwonder-s3 env (ESP32-S3, GC2145, 240x240, no PSRAM)
    └── README.md
```

## Git State
- Branch: `main`
- Last commit: `178969d chore: update CampusX_Backend_v2 submodule for CV consistency fixes`
- Full log: 13 commits from `8601793` (initial import) through forge phases 0-9
- Working tree clean except `CampusX-Firmware` submodule (untracked content) — expected

## Key Technical Facts
- **Backend port:** 3000 (HTTP), SQL Server on 1433, MQTT on 1883
- **CV Headcounter port:** 5000 (Flask)
- **ESP-CAM port:** 80 (HTTP JPEG, mDNS hostname `esp-counter.local`)
- **Frontend port:** 80 (nginx), reverse-proxies `/api` to `backend:3000`
- **Backend DB driver:** `tedious` (replaced `msnodesqlv8` which is Windows ODBC only)
- **Backend SQL auth:** SQL auth (`sa`/`SQL_PASSWORD`), no Windows Auth
- **CV bridge reads `snapshot.get("raw")`** — matches `web_count1.py` `/json` which now returns `raw`
- **`web_count1.py` JSON shape:** `{raw, candidates, status, infer_ms, ts}` — aligned with bridge
- **`computerVisionManager.js`:** HTTP health check only; start/stop return `CV_PLATFORM_UNSUPPORTED` (Docker manages CV)
- **Frontend:** Separate service; CORS includes `http://frontend:80`; relative `/api/v1` calls proxied by nginx
- **ESP-CAM:** mDNS `esp-counter.local`, NVS WiFi credentials, captive portal `/wifi-config`, 4Hz buffered JPEG
- **Docker compose `extra_hosts`:** `espcam:192.168.x.x` — user must replace with ESP-CAM's actual IP (mDNS doesn't resolve inside containers)
