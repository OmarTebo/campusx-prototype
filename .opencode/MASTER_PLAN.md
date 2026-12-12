# CampusX Master Plan (Reconciled & Compressed)

**Supersedes:** `PROJECT_STATE.md`, `TODO.md`, `SHORTCOMINGS.md`  
**Target Platform:** x86_64 Windows Docker Desktop (and modern non-ARM Docker hosts) ONLY — RPi5 / ARM64 dropped permanently.  
**Database:** Containerized SQL Server (`mssql`) inside `docker-compose.yml`.  
**Encoding Fix (Phase 0.2):** Completed in parallel session (`res.json` UTF-8 header + frontend/SQL fixes).  
**Simulation Policy:** Physical sensors (`DHT22`, `LDR`, `PIR`, `INMP441`, relay) exist but are unwired; simulated telemetry (`telem_smoke`, mock HTTP/MQTT publishers) is sufficient for current work.

---

## 1. Verified Reality vs. Old Docs (Audit Findings)

Live inspection of the repo revealed critical mismatches between the old `.opencode/` markdowns and actual files on disk:

1. **Provisioning APIs ALREADY exist in `CampusX_Backend_v2/src/routes/api.js`:**
   - Already implemented: `GET/POST/PATCH` for `/rooms`, `/node-types`, `/nodes`, `/device-types`, `/devices`, `/metrics`, `/device-capabilities`, `/alert-rules`, `/alerts`, `/commands`, `/states`, plus `/api/v1/occupancy-automation`.
   - Real friction: `CampusX_Backend_v2/src/app.js` wraps **all** `/api/v1` routes in `requireDashboardApi` + `apiKeyGuard` (including `/health`, contradicting the inline comment), and no simple provisioning UI/script was exposed for operators.
2. **Database initialization gap in `docker-compose.yml`:**
   - `mssql` service (`mcr.microsoft.com/mssql/server:2022-latest`) has **no** `./sqlserver-init` mount or init-runner container (SQL Server's official Linux image does **not** auto-execute `/docker-entrypoint-initdb.d` like Postgres/MySQL), hardcodes `SA_PASSWORD`, and still contains RPi5 comments.
3. **Massive Python/Docker bloat & unpinned `pip` installs:**
   - `headcount/requirements.txt` uses loose ranges (`Flask>=3.0,<4.0`, `opencv-python>=4.9,<5.0`, `ultralytics>=8.2,<9.0`) without pinning `torch` / `torchvision` or using CPU-only wheels—causing multi-GB downloads and slow rebuilds.
   - `CampusX_Backend_v2/computer-vision/Dockerfile` runs `mqtt_bridge.py` (which only imports `paho-mqtt`, `python-dotenv`, and stdlib `urllib`), yet its `requirements.txt` installs `Flask`, `opencv-python`, and `ultralytics` (`torch`) all over again.
4. **Dual frontend maintenance drift:**
   - Both `frontend/` and `CampusX_Backend_v2/public/` have active uncommitted edits (`control-panel.html`, `labs.html`, `labs.js`).
5. **`.gitignore` bugs:**
   - `.gitignore` blocks `wifi_secrets.example.h` and `.env*` (hiding `.env.example`), while `espcam-firmware/.pio/` build artifacts exist locally.
6. **Dirty working tree to reconcile & commit cleanly:**
   - Modified/untracked files exist across root (`docker-compose.yml`, `frontend/*`, `sqlserver-init/01-create-database.sql`, `07-seed-board3-lab-03.sql`) and submodules (`CampusX_Backend_v2`, `CampusX-Firmware`).

---

## 2. Full Sequential Execution Plan

### Stage 1: Dev Ergonomics, Bandwidth Optimization & Portability (Highest Priority)
**Goal:** Edit code with zero full rebuilds, eliminate multi-GB `pip` re-downloads, and make the stack portable across any x86_64 Docker machine.

1. **Clean `docker-compose.yml` + create `docker-compose.dev.yml`:**
   - Remove all RPi5/ARM comments; parameterize `SA_PASSWORD` and `API_KEY` via `.env` (with `.env.example` committed and un-ignored in `.gitignore`).
   - Add a one-shot `mssql-init` service (runs `sqlcmd` against `mssql:1433` once healthy to execute `sqlserver-init/01..07*.sql` idempotently).
   - In `docker-compose.dev.yml`:
     - `backend`: bind-mount `./CampusX_Backend_v2/src:/app/src`, override CMD to `npm run dev` (`nodemon`), expose `3000:3000`.
     - `frontend`: bind-mount `./frontend:/usr/share/nginx/html:ro` (edits show on browser refresh).
     - `cv-headcounter`: bind-mount `./headcount/web_count1.py:/app/web_count1.py`.
     - `mqtt-bridge`: bind-mount `./CampusX_Backend_v2/computer-vision/mqtt_bridge.py:/app/mqtt_bridge.py`.
2. **Pin ALL `pip` dependencies & cut CV image bloat:**
   - `CampusX_Backend_v2/computer-vision/requirements.txt`: strip `Flask`, `opencv-python`, `ultralytics` for the bridge image; keep **only** pinned `paho-mqtt==...` and `python-dotenv==...` (cuts `mqtt-bridge` image from GBs to ~150MB).
   - `headcount/requirements.txt` & `headcount/Dockerfile`:
     - Install CPU-only PyTorch (`--index-url https://download.pytorch.org/whl/cpu`) with **exact `==` pinned versions** for `torch`, `torchvision`, `ultralytics`, `opencv-python-headless` (or `opencv-python`), `Flask`, `python-dotenv`, `requests`, `numpy`.
     - Order `Dockerfile` strictly: OS deps -> `COPY requirements.txt` -> `pip install` -> `COPY model` -> `COPY code` so source edits never invalidate cached `pip` layers.
3. **GitHub Actions + Docker Registry (Teammate Portability):**
   - Add `.github/workflows/ci.yml` to run backend checks (`npm run check:syntax`), build & push version-tagged/cached images (`backend`, `frontend`, `cv-headcounter`, `mqtt-bridge`) to GHCR or Docker Hub on push to `main`.
   - Provide `docker-compose.prod.yml` (pulls pre-built images so teammates run `docker compose pull && docker compose up -d` with zero local builds).

---

### Stage 2: Deep Code Audit & Grounding ("Dig the Past")
**Goal:** Find and fix hidden bugs in existing code before changing architecture.

1. **Repo & Git Hygiene:**
   - Review and commit current encoding/UI fixes across `CampusX_Backend_v2`, `frontend/`, `sqlserver-init/`, and `CampusX-Firmware`.
   - Pick **one** canonical source for the current debug frontend (`frontend/`) so `CampusX_Backend_v2/public/` does not drift (either stop serving `public/` in Docker or sync/remove duplicate).
   - Fix `.gitignore` so `.env.example` and `wifi_secrets.example.h` are tracked while `.env` and `wifi_secrets.h` stay ignored.
2. **Backend Audit (`CampusX_Backend_v2/src/`):**
   - Inspect `routes/api.js`, `services/telemetryService.js`, `services/mqttService.js`, `services/commandResponseService.js`, `services/occupancyAutomationService.js`, `middleware/dashboardAuth.js`, `middleware/security.js`, and `db/sqlserver.js`.
   - Document actual bugs, missing validation, SQL schema mismatches (`01-create-database.sql` vs `07-seed-board3-lab-03.sql` vs backend queries), and error-handling gaps (e.g., SQL downtime behavior, NaN/-127 sensor values).
3. **CV & Firmware Audit (`headcount/`, `mqtt_bridge.py`, `espcam-firmware/`, `CampusX-Firmware/board3/`):**
   - Verify `espcam-firmware` HTTP `/jpg` endpoint, `headcount/web_count1.py` `/json` schema, and `mqtt_bridge.py` payload vs backend `telemetryService.js` expected JSON contract.
   - Verify `board3` MQTT topics/payloads (`telem_smoke` + `telem_fan_cmd`) against `src/utils/mqttTopics.js` and `src/docs/contract.js`.

---

### Stage 3: Backend Re-architecture (Clean Contracts & Isolated Auth)
**Goal:** Make backend provisioning, dynamic metrics, and auth clean, testable, and easy to evolve.

1. **Isolate Auth & Capability Policy Modules:**
   - Extract route authorization (`requireDashboardApi`, `apiKeyGuard`, role/device-capability checks) into a single isolated policy/auth module so auth rules can be changed later in one place without touching route handlers.
   - Ensure `/api/v1/health` behaves cleanly per `/docs/contract.json`.
2. **Verify & Harden Provisioning + Dynamic Metrics:**
   - Verify existing `POST/GET/PATCH` endpoints (`/rooms`, `/nodes`, `/devices`, `/metrics`, `/device-capabilities`) return consistent status codes (`201`, `400`, `409`) and require zero manual SQL.
   - Ensure telemetry ingestion accepts any valid metric registered in `dbo.Metrics` (with device-capability checks routed through the isolated policy module).
3. **Minimal Debug UI (Near-Term):**
   - Keep `frontend/` lightweight as a **backend debugging interface**: live raw/decoded telemetry viewer, device/room/metric quick-registration forms, MQTT command sender, and CV health/count inspector.

---

### Stage 4: Core Use Cases (In Priority Order)
**Goal:** End-to-end verified flows using simulated inputs (plus physical ESP-CAM when on LAN).

1. **Priority 1 — People Counting / Occupancy Flow:**
   - Flow: `ESP-CAM (/jpg)` or test video/webcam → `cv-headcounter (web_count1.py /json)` → `mqtt-bridge (mqtt_bridge.py)` → `MQTT (smart-campus/telemetry)` → `backend (telemetryService + occupancyAutomationService)` → `SQL Server` → `SSE (/api/v1/stream)` → `Debug UI`.
   - Fix `extra_hosts` / `CV_SOURCE` configuration and confirm `people-counter-lab-01` writes `people_count` into SQL and streams live over SSE.
2. **Priority 2 — Bidirectional Fan Control:**
   - Flow: `Debug UI / POST /api/v1/commands` → `MQTT command topic` → `board3 (or simulated MQTT responder)` → `MQTT response/state topic` → `commandResponseService` + `dbo.Device_States` (`relay_state`) → `SSE` → `Debug UI`.

---

### Stage 5: Frontend Grand Remake + Alert Rules (Final Stage)
**Goal:** Production dashboard replacing the temporary debug UI.

1. **New Frontend App (`React` / `Vite` / `Vue`):**
   - Replace static `frontend/` with a dedicated SPA built cleanly in Docker (multi-stage Node build -> `nginx:alpine`) with hot-reload dev server in `docker-compose.dev.yml`.
2. **JSON-Configured Blynk-Like Grid Widget Engine:**
   - Widget registry (`numericGauge`, `booleanSwitch`, `timeSeriesChart`, `textDisplay`, `occupancyWidget`), driven by `GET /api/v1/metrics` and JSON grid layout definitions.
3. **Alert Rules Engine & UI:**
   - Wire threshold alert rules (`dbo.AlertRules`), active alerts feed, and acknowledge/resolve workflows into the new frontend.

---

## 3. Packaging & Handoff (On Demand)
- When ready to share with colleagues without Docker registry access, generate a stripped source archive excluding `.pio/`, `node_modules/`, `__pycache__/`, `.git/`, `*.bin`, `*.elf`, `.env`, and `wifi_secrets.h`, paired with `.env.example` and a concise `README.md`.
