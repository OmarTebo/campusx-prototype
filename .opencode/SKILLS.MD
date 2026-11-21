# SKILLS.MD — Recurring Problem Solutions (don't re-think these)

## Problem: `msnodesqlv8` won't install on Linux
**Fix:** Replace with `mssql` + `tedious` driver.
- `package.json`: remove `msnodesqlv8`, add `tedious`
- `src/db/sqlserver.js`: change `require('mssql/msnodesqlv8')` to `require('mssql')`; replace ODBC connection string with tedious config object `{ server, database, user, password, port: 1433, options: { encrypt, trustServerCertificate } }`
- `.env`: `SQL_DRIVER=tedious`, `SQL_TRUSTED_CONNECTION=false`, `SQL_USERNAME=sa`, `SQL_PASSWORD=<same as SA_PASSWORD>`

## Problem: `cv2.CAP_DSHOW` / Windows-only CV code on Linux
**Fix:** Remove `cv2.CAP_DSHOW` (use `cv2.VideoCapture(0)` or HTTP URL source). For Docker, run CV as separate container; backend should not spawn PowerShell processes.

## Problem: `computerVisionManager.js` is Windows-only (PowerShell/WMI)
**Fix:** Strip start/stop logic. Keep only `GET /status` that does an HTTP health check to `http://cv-headcounter:5000/json`. Remove `start`/`stop` endpoints or make them return 501.

## Problem: JSON shape mismatch between CV app and MQTT bridge
**Fix:** `web_count1.py` returns `{count, ...}` but bridge reads `snapshot.get("raw")`. Change `web_count1.py` `/json` to return `raw` key. Both CV apps now aligned on `{raw, infer_ms, ts}`.

## Problem: Frontend inside `backend/public/`
**Fix:** Copied `public/` → `frontend/` at project root. Created separate `frontend/Dockerfile` (nginx) + `nginx.conf` reverse-proxying `/api` to `backend:3000`. Backend CORS includes `http://frontend:80`. Frontend JS uses relative `/api/v1` so nginx proxy keeps it same-origin.

## Problem: Docker container networking (localhost doesn't work across containers)
**Fix:** Use Docker service names: `sqlserver`, `mqtt`, `cv-headcounter`, `frontend`, `mqtt-bridge`. Update `.env`/compose: `SQL_SERVER=sqlserver`, `MQTT_URL=mqtt://mqtt:1883`, `CV_JSON_URL=http://cv-headcounter:5000/json`, `MQTT_HOST=mqtt`, `CV_WEB_HOST=cv-headcounter`.

## Problem: SQL Server Windows Auth in Docker
**Fix:** `SQL_TRUSTED_CONNECTION=false`, use `sa`/`SQL_PASSWORD`. Set `ACCEPT_EULA=Y` and `SA_PASSWORD` on sqlserver container. Mount `sql/CampusX_CreateDatabase.sql` to `/docker-entrypoint-initdb.d/`.

## Problem: ESP-CAM WiFi credentials hardcoded (compile-time)
**Fix:** Replace `#define WIFI_SSID`/`#define WIFI_PASS` with ESP32 Preferences (NVS) namespace "wifi_config", keys "ssid"/"pass". Add captive portal `/wifi-config` (GET form, POST save + restart). On boot, read NVS; if no credentials, stay in AP-only mode at 192.168.4.1.

## Problem: ESP-CAM needs hostname across networks (mDNS)
**Fix:** 
1. Firmware: `WiFi.setHostname("esp-counter")` before `WiFi.begin()`; `MDNS.begin("esp-counter")` + `MDNS.addService("_http._tcp", "tcp", 80)` after STA connects; `MDNS.update()` in `loop()`; re-advertise on STA reconnect. Camera discoverable as `esp-counter.local` on any LAN it joins.
2. Docker: mDNS does NOT resolve inside containers. Add `extra_hosts: - "espcam:192.168.x.x"` to `cv-headcounter` (user replaces with ESP-CAM's actual DHCP IP). Or set `CV_SOURCE=http://esp-counter.local:80/jpg` from the host machine only.
3. `/health` returns `"mdns":"esp-counter.local"` for verification.

## Problem: ESP-CAM frame rate (~1Hz, need 4Hz)
**Fix:** Background timer captures JPEG every 250ms into static `s_jpg_buf` (64KB scratch). `/jpg` returns buffered frame immediately (no on-demand capture delay). Resolution already `FRAMESIZE_240X240`.

## Problem: Two duplicate CV apps (`web_count1.py` vs `web_count_campusx.py`)
**Fix:** Standardized both on `{raw, infer_ms, ts}` JSON shape. `web_count1.py` is the Dockerized headcount service; `web_count_campusx.py` is the legacy CampusX-adapted copy (HOST fixed to 0.0.0.0, CAP_DSHOW removed).

## Problem: ESP-CAM not reachable by name from Docker
**Fix:** mDNS (`esp-counter.local`) works from the Docker host and LAN devices, but NOT from inside containers. Options:
- `extra_hosts` mapping `espcam` → ESP-CAM's LAN IP (set in compose)
- Set `CV_SOURCE` to ESP-CAM's IP directly
- Use `host.docker.internal` only if ESP-CAM is on the same machine (it's not — separate hardware)

## Git workflow
- Commit after each functional file edit: `git add <file> && git commit -m "<type>: <description>"`
- Types: `feat`, `fix`, `chore`, `refactor`, `docs`
- Do NOT commit: `.pio/`, `node_modules/`, `wifi_secrets.h`, `.env`, `mssql-data/`
- Submodules: `CampusX_Backend_v2`, `headcount`, `CampusX-Firmware` — commit inside submodule first, then update gitlink in outer repo
