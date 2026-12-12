# CampusX Code Shortcomings Analysis

**Source:** Live observation of running system + source review  
**Date:** 2026-12-12

---

## 1. Frontend — Corrupted Readings (Critical)
**Symptom:** Labs page shows `آ` for temperature, `â€” ` for other metrics  
**Image evidence:** `image.png` (attached to conversation)

**Likely causes:**
- SQL Server stores strings as UTF-16 (Windows default), Node.js `tedious` driver may not convert to UTF-8 properly
- Frontend fetch/JSON.parse assumes UTF-8 but receives Windows-1252 or raw bytes
- Backend emits raw SQL strings without encoding normalization
- Frontend HTML may lack `<meta charset="utf-8">`

**Fix needed:** Force UTF-8 at SQL connection, HTTP response, and frontend parse boundaries.

---

## 2. Backend — Manual SQL for Device Registration (Critical)
**Symptom:** User must run `sqlcmd` or SSMS to add `esp32-lab-03` / `node-lab-03`  
**Files affected:** `sqlserver-init/07-seed-board3-lab-03.sql` was created manually

**Missing API endpoints:**
- `POST /api/v1/devices` — no device registration via HTTP
- `POST /api/v1/nodes` — no node registration via HTTP  
- `POST /api/v1/rooms` — no room registration via HTTP
- `POST /api/v1/metrics` — no metric registration via HTTP
- `POST /api/v1/device-capabilities` — no capability linking via HTTP

**Result:** API availability near zero for operational tasks. User correctly identifies this as bad design, not security.

---

## 3. Backend — No Database Container (Critical)
**Symptom:** Windows deployment requires external SQL Server at `192.168.100.115:1433`  
**User complaint:** RPi5 is ARM (no mssql image), but Windows host is x86_64 — mssql container should be included

**Files affected:** `docker-compose.yml` — has `mqtt`, `backend`, `frontend`, `cv-headcounter`, `mqtt-bridge` but NO `mssql`

---

## 4. Backend — No CI/CD (High)
**Symptom:** Any change requires `docker compose up -d --build` (full rebuild)  
**Missing:**
- GitHub Actions / GitLab CI workflow
- Docker layer caching
- Volume mounts for hot reload in dev
- Automated testing

---

## 5. Frontend — Skeleton Widget System (High)
**Symptom:** Limited widgets, only temperature/humidity display properly  
**Missing:**
- Widget registry / engine (like Blynk)
- Custom metric display components
- Drag-drop or JSON dashboard layout
- Per-metric unit formatting (°C, %, dB, lux, boolean)

---

## 6. Firmware — Smoke Test Uses Fake Values (Medium)
**Symptom:** `telem_smoke` publishes simulated data, no real sensors  
**Not yet tested:** DHT22, LDR, PIR, INMP441, fan relay bidirectional MQTT

**Files affected:** `CampusX-Firmware/board3/src/tests/telem_smoke.cpp` — all values hardcoded/drifted

---

## 7. General — No Use Case Coverage (High)
**Missing user stories:**
- Occupancy detector / people counting (Board 2)
- Fan control from dashboard (set_state → relay)
- Alert rules (threshold-based)
- Device provisioning UI
- Metric registration UI

---

## 8. Encoding / Character Set (Systemic)
**Affects:** All text between ESP32 → MQTT → Node.js → SQL → Frontend  
**Risk:** Mojibake on any non-ASCII character, degree symbol (°), etc.

**Temperature shows `آ`** — this is likely a degree symbol `°` (U+00B0) misinterpreted through Windows-1252 → UTF-8 double-encoding or similar.
