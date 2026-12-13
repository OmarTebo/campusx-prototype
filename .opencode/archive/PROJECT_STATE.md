# CampusX Project State — Telemetry Reaching but Corrupted

**Date:** 2026-12-12  
**Status:** Telemetry reaches backend/frontend but readings were corrupted (garbage characters) — Phase 0.2 encoding fix applied to backend. Phase 1.1 mssql container added to docker-compose.  
**Blocker:** Backend not yet restarted with new compose; SA_PASSWORD not yet set; frontend corruption fix not yet verified live.

---

## What Works
- ESP32 (`telem_smoke` env) flashed to COM3, MAC `94:54:c5:2e:95:94`
- ESP32 connects to Wi-Fi (STA IP `192.168.100.27`)
- MQTT connection to `192.168.100.115:1883` succeeds
- Telemetry publishes every 50s to `smart-campus/telemetry` with valid JSON
- Docker backend receives MQTT messages (confirmed in logs)
- Device `esp32-lab-03` / node `node-lab-03` registered in SQL via `sqlserver-init/07-seed-board3-lab-03.sql`
- Frontend shows `node-lab-03` as ACTIVE/ONLINE

## What Is Broken
### 1. Corrupted Readings in Frontend
- Temperature shows `آ` instead of `22.1°C`
- All other metrics show `â€” ` (replacement character / mojibake)
- Image `image.png` shows labs pages with garbled readings
- Root cause: character encoding mismatch between backend SQL (UTF-16/Windows-1252 likely) and frontend (UTF-8 expected), or garbage value strings being emitted from telemetry parsing

### 2. Device Registration Requires Manual SQL
- `sqlserver-init/07-seed-board3-lab-03.sql` had to be run manually
- No API endpoint to register devices/nodes/rooms
- User correctly calls this "bad backend, not security"

### 3. No Database Container
- Windows deployment uses external SQL Server at `192.168.100.115:1433`
- Docker compose has no `mssql` service — only backend, mqtt, frontend, cv-headcounter, mqtt-bridge
- User is angry: RPi5 is ARM (no mssql image), but Windows deployment *does* support x86_64 mssql container

### 4. No CI/CD
- Any change requires full `docker compose up -d --build`
- No automated testing, no staging, no patch without rebuild

### 5. Frontend is a Skeleton
- Limited widgets, no widget engine
- Cannot create custom display components per metric type
- Labs page shows corrupted bytes for non-temperature/humidity readings

### 6. Backend API Availability Near Zero
- No device/node/room provisioning API
- No dynamic metric registration
- SQL queries required for basic operations

---

## Firmware State (`CampusX-Firmware/board3/`)
**Environments:**
- `telem_smoke` — flashed, publishes 7 metrics every 50s (fake values)
- `telem_dht22`, `telem_ldr`, `telem_pir`, `telem_inmp441`, `telem_fan_cmd` — single-test envs
- `telem_all` — combined with Serial CLI menu

**Confirmed working:**
- JSON telemetry now valid: `{"device_id":"...","node_code":"...","message_id":"...","readings":[...]}`
- MQTT buffer 1024 bytes
- Device connects, publishes, backend receives

**Not yet tested:**
- Real DHT22, LDR, PIR, INMP441 sensors (all stubbed with fake values in smoke test)
- Fan command/response bidirectional MQTT
- Occupancy detector / people counting

---

## Project Structure
```
D:\school\GRAD_PROJECT\campusx_prototype\
├── CampusX-Backend_v2\        # Node.js/Express + MQTT + SQL Server (tedious)
├── CampusX-Firmware\
│   └── board3\                # ESP32 unit tests + smoke test
├── campusx_proto_kicad\       # KiCad schematic + netlist
├── docker-compose.yml         # mqtt, backend, frontend, cv, mqtt-bridge (NO mssql)
├── sqlserver-init\            # SQL seed scripts (01-07)
└── frontend\                  # nginx + dashboard UI (skeleton)
```

---

## User Requirements (Goals)
1. Package small version of project without build files for colleague review
2. Introduce CI/CD for easier patching/portability (no full docker rebuild per change)
3. Study current code shortcomings before re-architecture
4. Re-arch backend and frontend into scalable forms (widget engine like Blynk)
5. Cover missing use cases across back+front
6. Add database container to Windows deployment
7. Document everything for cross-agent compatibility (Claude Code Sonnet, FreeLLMAPI router, antigravity/Gemini 4 Hydrogen)
