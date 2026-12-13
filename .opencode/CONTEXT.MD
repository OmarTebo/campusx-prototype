# CONTEXT.MD — Anti-Hallucination Reference (do not compact away)

**Updated:** 2026-12-13  
**Entry Docs:** Root `README.md` (human/teammate onboarding) | Root `AGENTS.md` (cross-agent guardrails)  
**Master Plan:** `.opencode/MASTER_PLAN.md` | **Progress Tracker:** `.opencode/MASTER_TODO.md` | **Archive:** `.opencode/archive/` (obsolete history only)

---

## USER ENVIRONMENT & CONSTRAINTS (CRITICAL)
- **Target OS / Arch:** x86_64 Windows Docker Desktop ONLY (and modern non-ARM Docker hosts). RPi5 / ARM64 is permanently dropped.
- **Database:** Containerized `mssql` (`mcr.microsoft.com/mssql/server:2022-latest`) in `docker-compose.yml`. Encoding fix (Phase 0.2) completed.
- **Bandwidth Rule:** Minimize internet downloads! Do NOT run full `docker compose up --build`, do NOT build/pull `cv-headcounter` locally, do NOT trigger unpinned `pip install`, and do NOT download PlatformIO in shell (`pio` is optional and preinstalled for firmware work only).
- **GitHub & Public Container Registry (verified 2026-12-13):**
  - Root repo (`D:\school\GRAD_PROJECT\campusx_prototype`) is on branch **`main`** with `origin = https://github.com/OmarTebo/campusx-prototype.git` (**PUBLIC** GitHub repository).
  - All 4 GHCR container packages are **PUBLIC** (pullable without login):
    - `ghcr.io/omartebo/campusx-frontend:latest`
    - `ghcr.io/omartebo/campusx-backend:latest`
    - `ghcr.io/omartebo/campusx-cv-headcounter:latest`
    - `ghcr.io/omartebo/campusx-mqtt-bridge:latest`
  - `gh` CLI is logged in as `OmarTebo`; Docker Desktop is also connected to Docker Hub (`omartebo`). Never document local secret/token file paths in this public repo.
  - **Monorepo Layout (verified 2026-12-13):** `CampusX_Backend_v2/`, `CampusX-Firmware/`, and `headcount/` are now regular tracked directories inside the root `campusx_prototype` monorepo (their old nested `.git` directories were backed up to `scratch/submodule-git-backups/`). One `git clone` gets all services.
  - Former upstream origins (for reference only):
    - `CampusX_Backend_v2` ← `https://github.com/yohana24/CampusX_Backend_v2.git`
    - `CampusX-Firmware` ← `https://github.com/CampusX-Alpha/CampusX-Firmware.git`
    - `headcount` ← `https://github.com/hanysalma311-ux/headcount.git`
- **Hardware Policy:** Sensors (`DHT22`, `LDR`, `PIR`, `INMP441`, relay) exist physically but are unwired; simulated telemetry (`telem_smoke`, mock publishers) is sufficient.

---

## ACTUAL FILE CONTENTS VERIFIED (do not assume — read before editing)

1. **Compose & Dev/Prod Workflows (`docker-compose.yml`, `docker-compose.dev.yml`, `docker-compose.prod.yml`):**
   - 7 services in `docker-compose.yml`: `mqtt` (`eclipse-mosquitto:2`), `mssql` (`mcr.microsoft.com/mssql/server:2022-latest`), `mssql-init` (reuses `mssql/server:2022-latest`, runs `sqlcmd -b` over `sqlserver-init/01..07`), `backend` (`./CampusX_Backend_v2`), `cv-headcounter` (`./headcount`), `mqtt-bridge` (`./CampusX_Backend_v2/computer-vision`), `frontend` (`./frontend`).
   - `docker-compose.dev.yml`: bind-mounts `backend/src`, `backend/scripts`, `frontend/`, `headcount/web_count1.py`, `mqtt_bridge.py`; backend uses `node scripts/dev-watch.js` (zero-dep polling watcher — `node --watch` failed over Windows Docker bind mounts) and publishes `3000:3000`.
   - `docker-compose.prod.yml`: overrides images with `${IMAGE_REGISTRY:-ghcr.io/omartebo}/campusx-<svc>:${IMAGE_TAG:-latest}` (public GHCR default; supports Docker Hub fallback via `.env`).
   - `.github/workflows/ci.yml`: runs `npm ci && npm run check:syntax`, validates both compose overlays, and pushes `linux/amd64` images to `ghcr.io` with GHA build cache (verified green on run `49033342064`: all 5 jobs passed, `cv-headcounter` 10m2s first build now cached).

2. **`sqlserver-init/` (01..07):**
   - `01-create-database.sql` checks `IF DB_ID(N'CampusX') IS NULL` for `CREATE DATABASE`, then runs unconditional `CREATE TABLE` statements → **must ONLY run when `CampusX.dbo.Rooms` does not exist yet** (`mssql-init` enforces this).
   - `02`..`07` (`02-seed-people-counter.sql`, `03-dashboard-accounts.sql`, `04-occupancy-automation.sql`, `05-add-requested-by.sql` [now has `USE CampusX;`], `06-seed-alert-rules.sql`, `07-seed-board3-lab-03.sql`) are idempotent.

3. **`CampusX_Backend_v2/`:**
   - `package.json`: `express ^5.2.1`, `mqtt ^5.16.1`, `tedious ^11.6.0`, `mssql ^11.0.1`, `dotenv ^16.4.7`. Production image runs `npm ci --omit=dev` (no `nodemon`), Node `v18.20.8` (`node --watch` available natively).
   - `src/app.js` + `src/config/env.js`: `SERVE_STATIC_PUBLIC` gates legacy `CampusX_Backend_v2/public/` HTML/static serving (`true` default for standalone local dev, `false` in `docker-compose.yml` so `:80` `frontend/` is canonical and `:3000` is pure API/auth/docs).
   - `src/services/telemetryService.js`: per-reading fault isolation skips invalid/non-finite/`-127` temperature sentinel/unregistered/undeclared-capability readings individually without rolling back valid siblings; read authorization is delegated to `src/policy/capabilityPolicy.js`; `src/db/sqlserver.js` exposes `invalidatePool()` on connection errors.
   - `src/routes/api.js` **ALREADY has** `GET/POST/PATCH` for `/rooms`, `/node-types`, `/nodes`, `/device-types`, `/devices`, `/metrics`, `/device-capabilities`, `/alert-rules`, `/alerts`, `/commands`, `/states`.
   - `src/policy/` (Stage 3.1): `accessPolicy.js` is the single source of truth for public routes (`GET /api/v1/health`, `/docs`, `/docs/contract.json`, public `/auth` verbs) and exposes the unified `/api/v1` guard (`campusx_session` cookie OR `X-API-Key`, plus `requireRole`/`requireWriteAccess`). `app.js` mounts that one guard on `/api/v1` and `/api/v1/computer-vision`; the `/health` literals in `dashboardAuth.js`/`security.js` are gone. `capabilityPolicy.js` owns `dbo.Device_Capabilities` read/write decisions with sparse-table fallback-allow, a 30s cache (invalidated by capability writes), and the `CAPABILITY_ENFORCEMENT` kill-switch; undeclared telemetry is skipped per reading and commands can return `403 CAPABILITY_DENIED`.
   - `frontend/nginx.conf` proxies `location ^~ /docs` to `http://backend:3000`, so `:80/docs` and `:80/docs/contract.json` no longer fall back to `index.html` (file is bind-mounted in `docker-compose.dev.yml`; restart the `frontend` container to apply).
   - `src/middleware/errors.js` (Stage 3.2) normalizes SQL Server constraint failures: `2627`/`2601` → `409 DUPLICATE_RESOURCE`, `547` (FK/CHECK) → `400 VALIDATION_ERROR`, so provisioning routes never leak raw `500` unique-constraint errors. Live-verified `201`/`400`/`409` for `/rooms`, `/nodes`, `/devices`, `/metrics`, `/device-capabilities`; a brand-new `dbo.Metrics` row receives MQTT telemetry with **zero** backend restart and zero manual SQL (dynamic metric lookup). Capability enforcement was proven with a temporary `read` restriction on `esp32-lab-03`'s device type: one allowed reading persisted while an undeclared `humidity` reading was skipped individually (`CAPABILITY_NOT_DECLARED`), `set_fan` returned `403 CAPABILITY_DENIED`, cache invalidation was immediate, and all probe rows were deleted afterward (7-metric ingestion restored once the 30s SQL-edit TTL expired).
   - `CampusX-Firmware/board3/`: `unit_common.cpp` NUL-bounds fixed, `telem_smoke.cpp` `1024B` buffer + `set_state` validation, `mod_fan_cmd.cpp` `"readings"` key added, `telem_fan_cmd.cpp` MQTT loop + header/filter fixed (`telem_smoke` & `telem_fan_cmd` compile-verified). Remaining Stage 4.2 note: `mqtt_v2.cpp` still parses command JSON with `strstr`.

4. **CV Services:**
   - `headcount/requirements.txt` & `headcount/Dockerfile`: CPU-only `torch==2.14.1+cpu`, `torchvision==0.29.1+cpu`, `opencv-python-headless==4.14.0.94`, `lap==0.5.14`, `Flask==3.1.3`, `numpy==2.4.6`, `python-dotenv==1.2.4`, `requests==2.34.2`, `ultralytics==8.4.216`, `ultralytics-platform==0.1.120`, `ultralytics-thop==2.2.5`, plus Docker build-time sanity check (`Sanity OK: 2.14.1+cpu 0.29.1+cpu 4.14.0 8.4.216 0.5.14` verified in CI run `49037512998` / job `150835909978`, 2m38s, digest `sha256:13e676996b183408ae75a6d119c8491d9410836bd2b88ea1ae57c45850bc9cb4`); `web_count1.py` uses `CV_IMGSZ` env var (default `320`) and accepts `POST /ingest` frames (Option A push) with fallback to `CV_SOURCE` pull.
   - `espcam-firmware/` (`platformio.ini` + `src/main.cpp`):
     - `platformio.ini`: `board_build.psram_type = opi`, `board_build.flash_mode = dio`, `board_build.arduino.memory_type = dio_opi`, `-DBOARD_HAS_PSRAM`.
     - `src/main.cpp`: PSRAM-first (`64KB` `ps_malloc`, `q=60`, `fb=PSRAMx2`, `CAMERA_GRAB_LATEST`, `10MHz` XCLK) with safe `psram=0` DRAM fallback (`32KB` `malloc`, `q=50`, `fb=DRAMx1`), STA-only mode unless fallback AP needed (`ap_active=false`), Wi-Fi setup before `initCamera()`, `esp_log_level_set("cam_hal"|"camera", ESP_LOG_NONE)` (prevents 2 KB `cam_task` stack canary panic in prebuilt IDF), 2 Hz capture + Option A 2 Hz `POST /ingest` push.
     - Verified live on `COM19` (MAC `d8:3b:da:a9:9c:d8`, `192.168.100.29`): `psram=8386279`, `free_heap=227972..242516`, `sensor PID=0x2145`, `fb=PSRAMx2`, zero `EV-VSYNC-OVF` / panics, `POST /ingest` HTTP 200 live to `192.168.100.115:5000`.
   - `CampusX_Backend_v2/computer-vision/Dockerfile`: uses `requirements-bridge.txt` (`paho-mqtt==2.2.0`, `python-dotenv==1.2.4`) and copies `mqtt_bridge.py` → **205MB** (down from 9.76GB).

5. **`.gitignore` & `.env.example`:**
   - `.gitignore` now allows `!.env.example` and `!wifi_secrets.example.h` while ignoring `.env` and `wifi_secrets.h`.

---

## DO NOT ASSUME
- Do NOT assume `mcr.microsoft.com/mssql/server:2022-latest` auto-runs `/docker-entrypoint-initdb.d/*.sql` — it does not. Use an init container (`mssql-init`) reusing the same `mssql/server:2022-latest` image.
- Do NOT assume mDNS (`.local`) resolves inside Docker containers on Windows — use `extra_hosts` or direct LAN IP for `espcam`.
- Do NOT assume `CampusX_Backend_v2/src/routes/api.js` lacks provisioning routes — read before editing.
