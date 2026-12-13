# CampusX Sequential Todo Plan

**Prerequisite:** Document current state first (done in `PROJECT_STATE.md`).  
**Rule:** No implementation code written until this plan is reviewed and approved by user.  
**Cross-agent compatibility:** All steps must be reproducible by Claude Code Sonnet, FreeLLMAPI router, or antigravity/Gemini 4 Hydrogen agents using only this documentation + repo.

---

## Phase 0: Documentation & Packaging (Week 1)

### 0.1 Create minimal shareable package
- [ ] Strip `.pio/`, `build/`, `*.bin`, `*.elf`, `node_modules/`, `.git/` from project copy
- [ ] Create `campusx_project_minimal.zip` or `.gitkeep`-based lite repo with:
  - `docker-compose.yml`
  - `CampusX-Backend-v2/src/` (source only)
  - `CampusX-Firmware/board3/` (source only)
  - `sqlserver-init/` (seed scripts)
  - `frontend/` (source only)
  - `README.md` with build/run instructions
- [ ] Verify package builds on clean machine

### 0.2 Encoding fix for corrupted readings — IMPLEMENTED
- [x] `CampusX_Backend_v2/src/db/sqlserver.js` — added `enableArithAbort: true` to tedious options
- [x] `CampusX_Backend_v2/src/app.js` — added middleware forcing `Content-Type: application/json; charset=utf-8` on all `res.json()` calls
- [ ] Verify frontend reads show correct characters (not `آ` or `â€” `)

---

## Phase 1: CI/CD & Portability (Week 1-2)

### 1.1 Add database container to docker-compose — IMPLEMENTED
- [x] Added `mssql` service (`mcr.microsoft.com/mssql/server:2022-latest`) to `docker-compose.yml`
- [x] Added `mssql-data` volume
- [x] Added healthcheck with `start_period: 30s`, `retries: 10`
- [x] Changed backend `SQL_SERVER` from `192.168.100.115,1433` to `mssql:1433`
- [x] Added `mssql` to backend `depends_on` with `condition: service_healthy`
- [ ] Set `$env:SA_PASSWORD` and run `docker compose up -d` to verify
- [ ] RPi5 (ARM64) note: cannot run mssql container; use external Windows SQL Server

### 1.2 CI/CD pipeline (GitHub Actions or GitLab CI)
- [ ] Backend: lint + unit tests + docker build on push
- [ ] Frontend: lint + build on push
- [ ] Firmware: PlatformIO build per env on push (`pio run -e <env>`)
- [ ] DB: run seed scripts on container init
- [ ] No full rebuild for single-file changes — use docker layer caching + volume mounts for dev

### 1.3 Dev mode with hot reload
- [ ] Backend: volume mount `CampusX-Backend_v2/src/` → container, `nodemon` or `node --watch`
- [ ] Frontend: volume mount + nginx proxy or vite dev server
- [ ] Firmware: `pio run` + `pio device monitor` on serial port passthrough

---

## Phase 2: Code Study & Shortcomings (Week 2)

### 2.1 Backend code audit
- [ ] Read `CampusX-Backend_v2/src/` all routes
- [ ] Identify missing endpoints: device registration, node registration, room management, metric registration
- [ ] Identify encoding bugs (UTF-8 vs Windows-1252 mojibake)
- [ ] Identify auth gaps (API key required for writes but device provisioning open?)
- [ ] Document all in `SHORTCOMINGS.md`

### 2.2 Frontend code audit
- [ ] Read `frontend/` source
- [ ] Identify widget limitations (hardcoded temperature/humidity only?)
- [ ] Identify reading display corruption source
- [ ] Document all in `SHORTCOMINGS.md`

### 2.3 Firmware code audit
- [ ] Read `CampusX-Firmware/board3/` all files
- [ ] Identify missing sensors (DHT22, LDR, PIR, INMP441 are stubbed in smoke test)
- [ ] Identify missing fan command/response handling
- [ ] Document all in `SHORTCOMINGS.md`

---

## Phase 3: Backend Re-architecture (Week 3-4)

### 3.1 Device/Node/Room provisioning API
- [ ] `POST /api/v1/devices` — register device with node_code, room_code
- [ ] `POST /api/v1/nodes` — register node with room_code
- [ ] `POST /api/v1/rooms` — register room
- [ ] `POST /api/v1/metrics` — register metric code + data type + unit
- [ ] `POST /api/v1/device-capabilities` — link device type to metrics

### 3.2 Dynamic metric handling
- [ ] Backend accepts any registered `metricCode` without schema change
- [ ] Frontend discovers metrics via `GET /api/v1/metrics`
- [ ] No SQL required to add a device

### 3.3 Encoding fix
- [ ] Force UTF-8 on SQL connection (`tedious` options)
- [ ] Force UTF-8 on HTTP responses (`Content-Type: application/json; charset=utf-8`)
- [ ] Force UTF-8 on MQTT payload parsing

---

## Phase 4: Frontend Re-architecture — Widget Engine (Week 5-6)

### 4.1 Widget engine (Blynk-like)
- [ ] Widget registry: temperature gauge, humidity gauge, text display, boolean switch, chart, etc.
- [ ] Widget config: metricCode, deviceCode, displayType, updateInterval
- [ ] Drag-drop or JSON config for dashboard layout

### 4.2 Per-metric display components
- [ ] Numeric with unit (°C, %, dB, lux)
- [ ] Boolean (on/off, motion detected/idle)
- [ ] Gauge/chart for time-series
- [ ] Text for raw values

---

## Phase 5: Use Case Coverage (Week 7+)

### 5.1 Occupancy detector (people counting)
- [ ] Backend: `people_count` metric + room occupancy logic
- [ ] Frontend: occupancy widget showing current count + capacity
- [ ] Firmware: Board 2 (cv-camera) integration or manual trigger

### 5.2 Fan control (actuator feedback)
- [ ] Backend: `set_state` command → `relay_state` in `dbo.Device_States`
- [ ] Frontend: toggle switch for fan ON/OFF
- [ ] Firmware: fan relay + command-response acknowledgement

### 5.3 Alert rules
- [ ] Threshold-based alerts (temperature > X, noise > Y, motion detected)
- [ ] Frontend: alert list + acknowledge/resolve

---

## Edge Cases to Cover
- [ ] ESP32 brownout on Wi-Fi TX (add capacitor, reduce transmit power)
- [ ] MQTT disconnect/reconnect resilience
- [ ] JSON payload too large for PubSubClient buffer
- [ ] Duplicate `message_id` dedupe (backend already handles)
- [ ] Null/NaN sensor readings (skip publish, don't send sentinel -127)
- [ ] SQL Server downtime — backend degrades gracefully
- [ ] Frontend handles missing/garbled readings gracefully (show "No reading" not mojibake)

---

## Cross-Agent Compatibility Notes
For Claude Code Sonnet, FreeLLMAPI router, antigravity/Gemini 4 Hydrogen:
- All paths are absolute Windows paths: `D:\school\GRAD_PROJECT\campusx_prototype\`
- Docker compose at repo root
- Backend: `CampusX-Backend_v2/`
- Firmware: `CampusX-Firmware/board3/`
- SQL seeds: `sqlserver-init/`
- `.env` has `HOST=127.0.0.1`, `PORT=3000`, `MQTT_URL=mqtt://localhost:1883` (local dev)
- Docker overrides: `HOST=0.0.0.0`, `SQL_SERVER=192.168.100.115,1433` (to be changed to container)
- API key for Docker: `campusx-dev-key` (header `X-API-Key`)
- Auth cookie: `campusx_session` (HttpOnly, SameSite=Strict)
