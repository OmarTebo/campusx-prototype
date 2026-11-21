# CONTEXT.MD — Anti-Hallucination Reference (do not compact away)

## ACTUAL FILE CONTENTS VERIFIED (do not assume — read before editing)

### 1. `CampusX_Backend_v2/package.json` (dependencies)
```json
"dependencies": {
    "dotenv": "^16.4.7",
    "express": "^5.2.1",
    "mqtt": "^5.16.1",
    "tedious": "^11.6.0",        ← replaced msnodesqlv8
    "mssql": "^11.0.1"
}
```

### 2. `CampusX_Backend_v2/src/db/sqlserver.js` (tedious rewrite)
- Line 5: `const sql = require('mssql');` (NOT `mssql/msnodesqlv8`)
- Config is a tedious object: `{ server, database, user, password, port: 1433, options: { encrypt, trustServerCertificate } }`
- No ODBC connection string, no `Trusted_Connection`, no `odbcPart()`
- `SQL_USERNAME` and `SQL_PASSWORD` are required via `requiredEnv()`

### 3. `CampusX_Backend_v2/src/config/env.js` (verified earlier)
- `corsOrigins` default includes `http://localhost:5173` — compose overrides with `http://frontend:80`
- `host` default `127.0.0.1` — compose overrides with `0.0.0.0`

### 4. `CampusX_Backend_v2/src/services/computerVisionManager.js` (rewritten)
- No `child_process`, no PowerShell, no WMI, no `fs.existsSync` for `.ps1` scripts
- `getStatus()` does HTTP GET to `http://${cameraHost}:${cameraPort}/json`
- `start()`/`stop()` throw `CV_PLATFORM_UNSUPPORTED` (Docker manages CV containers)

### 5. `CampusX_Backend_v2/.env` (Docker-ready, but local defaults)
- `HOST=127.0.0.1` (local); compose overrides to `0.0.0.0`
- `SQL_SERVER=localhost` (local); compose overrides to `sqlserver`
- `SQL_TRUSTED_CONNECTION=false`, `SQL_DRIVER=tedious`
- `CORS_ORIGINS` includes `http://localhost:5173` (local); compose overrides

### 6. `headcount/web_count1.py` (edited)
- `SOURCE = os.getenv("CV_SOURCE", "0")` — env-driven, default webcam
- `read_frame()` handles both int (webcam) and URL (ESP-CAM HTTP)
- `model` loaded inside `loop()` background thread (not module level)
- `/json` returns `raw=state["count"]` (bridge expects `snapshot.get("raw")`)
- `app.run(host="0.0.0.0", port=5000)` — binds all interfaces

### 7. `CampusX_Backend_v2/computer-vision/web_count_campusx.py` (edited)
- `HOST = os.getenv("CV_WEB_HOST", "0.0.0.0").strip()` (was `127.0.0.1`)
- `cap = cv2.VideoCapture(0)` (was `cv2.CAP_DSHOW` — Windows-only)
- `/json` returns `{raw, infer_ms, ts}` — matches bridge

### 8. `CampusX_Backend_v2/computer-vision/mqtt_bridge.py` (verified)
- `CV_JSON_URL` default `http://127.0.0.1:5000/json` — compose overrides to `http://cv-headcounter:5000/json`
- `MQTT_HOST` default `127.0.0.1` — compose overrides to `mqtt`
- Reads `snapshot.get("raw")` — matches `web_count1.py` shape

### 9. `espcam-firmware/src/main.cpp` (rewritten)
- `WiFi.setHostname("esp-counter")` in `startSta()`
- `startMdns()`: `MDNS.begin("esp-counter")` + `MDNS.addService("_http._tcp", "tcp", 80)`
- `MDNS.update()` called in `loop()`
- mDNS started after AP startup AND after STA reconnect
- `/health` returns `"hostname":"esp-counter","mdns":"esp-counter.local"`
- NVS (Preferences) stores WiFi credentials in namespace "wifi_config", keys "ssid"/"pass"
- Captive portal `/wifi-config` (GET form, POST save + restart), `/wifi-reset` (POST clear + restart)
- 4Hz background JPEG capture into `s_jpg_buf` (64KB scratch); `/jpg` serves buffer instantly
- `WiFi.mode(WIFI_AP_STA)` — AP always on at 192.168.4.1 + STA to saved credentials

### 10. `docker-compose.yml` (verified)
- 6 services: mqtt, sqlserver, backend, cv-headcounter, mqtt-bridge, frontend
- `cv-headcounter` has `extra_hosts: - "espcam:192.168.x.x"` — USER MUST REPLACE IP
- `CV_SOURCE=http://espcam:80/jpg` — user must set to actual ESP-CAM IP or `http://esp-counter.local:80/jpg`
- `backend` depends on `mqtt` + `sqlserver`; `mqtt-bridge` depends on `mqtt` + `cv-headcounter`
- `sqlserver` mounts `./sqlserver-init` to `/docker-entrypoint-initdb.d`

### 11. `sqlserver-init/` (verified)
- `01-create-database.sql` — base schema with `dbo.Devices.DeviceCode`, `dbo.Metrics.people_count`
- `02-seed-people-counter.sql` — seeds room lab-01, node node-lab-01, device people-counter-lab-01 (active)
- `03-dashboard-accounts.sql` — DashboardAccounts table
- `04-occupancy-automation.sql` — Occupancy_Automation_Settings table
- `05-add-requested-by.sql` — Commands.RequestedBy column
- `06-seed-alert-rules.sql` — default temperature alert rules

## DO NOT ASSUME (verify before editing)

| Assumption | Reality |
|------------|---------|
| mDNS resolves inside Docker containers | **NO** — Docker on Windows doesn't resolve `.local`; use `extra_hosts` or direct IP |
| `espcam` is a Docker service | **NO** — it's physical hardware; `extra_hosts` maps name to its LAN IP |
| `web_count1.py` returns `{count}` | **NO** — now returns `{raw}` to match bridge |
| `msnodesqlv8` still in package.json | **NO** — replaced with `tedious` |
| `computerVisionManager.js` spawns PowerShell | **NO** — HTTP health check only |
| `CV_SOURCE` default works out of box | **NO** — user must set ESP-CAM IP or `esp-counter.local` |
| `wifi_secrets.h` still has hardcoded SSID | **NO** — credentials now in NVS via `/wifi-config` captive portal |
