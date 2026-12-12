# CampusX Re-architecture Goals

**Date:** 2026-12-12  
**Source:** User requirements from conversation  
**Cross-agent:** Claude Code Sonnet, FreeLLMAPI router, antigravity/Gemini 4 Hydrogen

---

## Goal 1: Scalable Backend (No Manual SQL)

**Current:** Device/node/room/metric registration requires `sqlcmd` or SSMS  
**Target:** Full HTTP API for all metadata operations

```
POST /api/v1/rooms        — { roomCode, roomName, capacity, locationDetails }
POST /api/v1/nodes        — { nodeCode, roomCode, nodeType, firmwareVersion }
POST /api/v1/devices      — { deviceCode, nodeCode, deviceType, deviceName }
POST /api/v1/metrics      — { metricCode, displayName, defaultUnit, dataType }
POST /api/v1/device-capabilities — { deviceTypeId, metricId, capabilityType }
```

All return 201 on success, 409 on duplicate, 400 on validation error.  
No SQL required by operator.

---

## Goal 2: Dynamic Metric Acceptance

**Current:** Backend rejects unregistered metric codes  
**Target:** Backend accepts any `metricCode` that exists in `dbo.Metrics`; frontend discovers metrics via `GET /api/v1/metrics`  
**Result:** Adding a new sensor type requires only registering the metric code once, no schema change, no code redeploy.

---

## Goal 3: UTF-8 Everywhere

**Current:** Mojibake (`آ`, `â€” `) from encoding mismatches  
**Target:**
- SQL Server connection: `tedious` with `encrypt=true`, `trustServerCertificate=true`, charset UTF-8
- HTTP responses: `Content-Type: application/json; charset=utf-8`
- Frontend: `<meta charset="utf-8">`, `fetch()` with UTF-8 default
- MQTT payloads: UTF-8 JSON (already per contract)

---

## Goal 4: Database Container (Windows Deployment)

**Current:** External SQL Server at `192.168.100.115:1433`  
**Target:** `mcr.microsoft.com/mssql/server` (2022-latest, Express edition) in `docker-compose.yml`

```yaml
mssql:
  image: mcr.microsoft.com/mssql/server:2022-latest
  environment:
    - ACCEPT_EULA=Y
    - SA_PASSWORD=${SA_PASSWORD}
    - MSSQL_PID=Express
  ports:
    - "1433:1433"
  volumes:
    - mssql-data:/var/opt/mssql
```

Backend `SQL_SERVER` → `mssql:1433` (Docker service name)  
RPi5 note: ARM64 cannot run mssql container — RPi5 continues to use external Windows SQL Server. Windows deployment gets container.

---

## Goal 5: CI/CD Pipeline

**Current:** Full `docker compose up -d --build` per change  
**Target:**
- GitHub Actions workflow:
  - Backend: `npm test` + docker build (layer cached)
  - Frontend: `npm run build` + docker build (layer cached)
  - Firmware: `pio run -e <env>` per environment
- Dev mode: volume mounts + hot reload (nodemon for backend, vite/dev server for frontend)
- No full rebuild for single-file source changes

---

## Goal 6: Frontend Widget Engine (Blynk-like)

**Current:** Hardcoded widgets, limited display types  
**Target:** Widget registry with per-metric components

```
Widget types:
- numericGauge   — value + unit (°C, %, dB, lux)
- booleanSwitch  — on/off, motion detected/idle
- timeSeriesChart — historical readings
- textDisplay    — raw string value
- occupancyWidget — current count vs capacity

Widget config (JSON):
{
  "widgetId": "temp-01",
  "type": "numericGauge",
  "metricCode": "temperature",
  "deviceCode": "esp32-lab-03",
  "unit": "°C",
  "updateIntervalSeconds": 5
}
```

Frontend fetches `GET /api/v1/metrics` to know available metrics, renders appropriate widget per metric dataType.

---

## Goal 7: Use Case Coverage

| Use Case | Backend | Frontend | Firmware |
|---|---|---|---|
| Telemetry publish | ✅ (receives) | ❌ (corrupted display) | ✅ (publishes) |
| Device registration | ❌ (SQL only) | ❌ | — |
| Fan control ON/OFF | ⚠️ (command stored) | ❌ (no toggle) | ⚠️ (relay + response stubbed) |
| Occupancy / people count | ⚠️ (metric exists) | ❌ | ❌ (Board 2 not integrated) |
| Alert rules | ❌ | ❌ | — |
| Metric discovery | ✅ (GET /metrics) | ❌ | — |

---

## Goal 8: Cross-Agent Compatibility

All agents (Claude Code Sonnet, FreeLLMAPI router, antigravity/Gemini 4 Hydrogen) must be able to:
1. Read `C:\Users\Om4ri\.opencode\project_state.md` for current status
2. Read `C:\Users\Om4ri\.opencode\todo_plan.md` for next steps
3. Read `C:\Users\Om4ri\.opencode\shortcomings.md` for known bugs
4. Read `C:\Users\Om4ri\.opencode\rearchitecture_goals.md` for target state
5. Build firmware: `cd CampusX-Firmware/board3 && pio run -e telem_smoke -t upload`
6. Run backend: `cd CampusX-Backend_v2 && node .` (local) or `docker compose up` (docker)
7. Run frontend: serve `frontend/` on port 80

**Absolute paths (Windows):**
- Repo root: `D:\school\GRAD_PROJECT\campusx_prototype\`
- Backend: `D:\school\GRAD_PROJECT\campusx_prototype\CampusX-Backend_v2\`
- Firmware: `D:\school\GRAD_PROJECT\campusx_prototype\CampusX-Firmware\board3\`
- SQL seeds: `D:\school\GRAD_PROJECT\campusx_prototype\sqlserver-init\`
- Docker compose: `D:\school\GRAD_PROJECT\campusx_prototype\docker-compose.yml`

**Environment:**
- Local backend: `HOST=127.0.0.1`, `PORT=3000`, `MQTT_URL=mqtt://localhost:1883`, `API_KEY=` (empty)
- Docker backend: `HOST=0.0.0.0`, `PORT=3000`, `MQTT_URL=mqtt://mqtt:1883`, `API_KEY=campusx-dev-key`
- Auth cookie: `campusx_session` (HttpOnly, SameSite=Strict)
- ESP32 smoke test: publishes to `smart-campus/telemetry`, device `esp32-lab-03`, node `node-lab-03`
