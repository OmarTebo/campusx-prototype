# CampusX — Smart Campus IoT, CV Occupancy & Automation Prototype

CampusX is an x86_64 Dockerized smart-campus platform combining ESP32 sensor/actuator nodes, an ESP32-S3 camera eye, YOLOv8 + ByteTrack people counting, Mosquitto MQTT messaging, SQL Server persistence, and a Node.js/Express API with live SSE updates.

> **Target Platform:** Windows x86_64 Docker Desktop (or any modern x86_64 Docker host). ARM64 / RPi5 is **not** supported.

---

## Repository Map

```text
campusx_prototype/
├── CampusX_Backend_v2/               # Node.js 18 + Express + tedious SQL Server + MQTT/SSE backend
│   └── computer-vision/              # Slim Python MQTT bridge (reads cv-headcounter /json → MQTT)
├── frontend/                         # Current canonical Debug UI (served by nginx:alpine on :80)
├── headcount/                        # Flask + CPU PyTorch + YOLOv8n + ByteTrack people counter (:5000)
├── sqlserver-init/                   # Ordered SQL schema & seed scripts (01..07*.sql)
├── espcam-firmware/                  # ESP32-S3 Hiwonder camera firmware (PlatformIO, Option A /ingest push)
├── CampusX-Firmware/board3/          # ESP32 sensor/relay node firmware (PlatformIO)
├── docker-compose.yml                # Base 7-service stack (mqtt, mssql, mssql-init, backend, cv, bridge, frontend)
├── docker-compose.dev.yml            # Bind-mount hot-reload dev overlay (zero container rebuilds)
├── docker-compose.prod.yml           # Pre-built public GHCR image overlay (zero local builds)
├── .github/workflows/ci.yml          # CI syntax/compose checks + GHCR build/publish on push to main
├── .opencode/                        # Active project truth: CONTEXT.MD, MASTER_PLAN.md, MASTER_TODO.md
├── AGENTS.md                         # Mandatory guardrails for AI coding agents
└── README.md                         # This guide
```

### Docker Services & Ports

| Service | Port | Purpose |
|---|---|---|
| `frontend` | `:80` | `nginx:alpine` serving `frontend/` and proxying `/api/`, `/auth/` and `/docs` to `backend:3000` (SSE unbuffered) |
| `backend` | `:3000` | Node.js/Express API + MQTT subscriber + SSE (`3000` host-published in `docker-compose.dev.yml`) |
| `mssql` | `:1433` | Containerized SQL Server 2022 Express (`CampusX` database, persisted in `mssql-data` volume) |
| `mssql-init` | — | One-shot init runner reusing `mssql` image; creates schema if absent and runs `sqlserver-init/02..07*.sql` |
| `mqtt` | `:1883` | Eclipse Mosquitto 2 MQTT broker |
| `cv-headcounter` | `:5000` | Flask + YOLOv8n + ByteTrack service (`/ingest`, `/json`, `/frame`, `/health`) |
| `mqtt-bridge` | — | Polls `http://cv-headcounter:5000/json` and publishes `people_count` to `smart-campus/telemetry` |

---

## Prerequisites

- **For Teammates Running the Stack (Frontend / Unity / Demo / Backend Testing):**
  - Windows 10/11 (x86_64) with **Docker Desktop** and **Git**.
  - Node.js, Python, SQL Server, and PlatformIO are **NOT required** on your host machine—everything runs inside Docker.
- **Optional (Firmware Contributors Only):**
  - **PlatformIO** (only if compiling/flashing `espcam-firmware/` or `CampusX-Firmware/board3/`).

---

## Quick Start — Mode A: Run Pre-Built Stack (Recommended for Teammates)

This repository and all 4 container images on GitHub Container Registry (`ghcr.io/omartebo/campusx-{frontend,backend,cv-headcounter,mqtt-bridge}:latest`) are **PUBLIC** — **no `docker login`, no GitHub token, and no local builds required.**

```bash
git clone https://github.com/OmarTebo/campusx-prototype.git
cd campusx-prototype
cp .env.example .env
docker compose -f docker-compose.yml -f docker-compose.prod.yml pull
docker compose -f docker-compose.yml -f docker-compose.prod.yml up -d
```

*(On PowerShell, use `Copy-Item .env.example .env` instead of `cp`.)*

### Verify Mode A Is Running
1. Confirm `mssql-init` finished with exit code `0`:
   ```bash
   docker compose ps -a
   ```
2. Check backend + DB + MQTT health via nginx:
   ```bash
   curl http://localhost:80/api/v1/health
   ```
   Expected: HTTP `200` with `"status":"ok"`, `"database":"connected"`, `"mqtt":"connected"`.
3. Check CV service:
   ```bash
   curl http://localhost:5000/json
   ```
   Expected: HTTP `200` JSON (`{"candidates":0,"infer_ms":...,"raw":0,"status":...,"ts":...}`).

---

## Quick Start — Mode B: Active Development with Hot Reload

For editing backend JS, debug UI HTML/JS, or Python CV/bridge scripts **without rebuilding containers or re-downloading packages**:

```bash
docker compose -f docker-compose.yml -f docker-compose.prod.yml -f docker-compose.dev.yml up -d --no-build
```

*(Teammates pulling the public GHCR images use the **three-file chain** above: `prod` supplies the pre-built images and `dev` supplies the bind mounts. Only hosts that built images locally use the two-file `docker compose -f docker-compose.yml -f docker-compose.dev.yml up -d --no-build` form.)*

How dev bind mounts work:
- **Backend (`CampusX_Backend_v2/src/`):** Mounted into `/app/src`; `scripts/dev-watch.js` polls for edits and restarts Node in `< 2s`. Port `3000` is also published directly (`http://localhost:3000`).
- **Debug UI (`frontend/`):** Mounted into nginx; browser refresh picks up edits immediately.
- **CV & Bridge (`headcount/web_count1.py`, `CampusX_Backend_v2/computer-vision/mqtt_bridge.py`):** Bind-mounted directly; restart only the single container if needed (`docker compose restart mqtt-bridge`).
- **Strict Bandwidth Rule:** **Never** run full `docker compose up --build` and **never** rebuild `cv-headcounter` locally (`headcount/Dockerfile` is built and cached by GitHub Actions).

---

## Frontend Team Handoff Contract

- The current `frontend/` directory is a temporary static **Debug UI** served by `nginx:alpine` on `:80`.
- `CampusX_Backend_v2/public/` is deprecated in Docker (`SERVE_STATIC_PUBLIC=false`), so `:3000` serves pure API/auth/docs while `:80` is the single UI entry point.
- **Frontend / Unity integration targets:**
  - **Base URL:** `http://localhost:80` (nginx reverse-proxies `/api/v1/*` and `/auth/*` to `backend:3000` with buffering disabled for SSE).
  - **Machine-readable API & MQTT contract:** `CampusX_Backend_v2/src/docs/contract.js` (also served live at `GET http://localhost:80/docs/contract.json` or `http://localhost:3000/docs/contract.json`, and human-readable `/docs`).
  - **Key endpoints:**
    - `GET /api/v1/health` (public)
    - `POST /auth/register`, `POST /auth/login`, `GET /auth/session`, `POST /auth/logout`
    - `GET /api/v1/metrics`, `GET|POST|PATCH /api/v1/rooms`, `/api/v1/nodes`, `/api/v1/devices`
    - `GET /api/v1/telemetry`, `GET /api/v1/telemetry/latest`
    - `GET|POST /api/v1/commands`, `GET|POST /api/v1/states`, `GET /api/v1/states/latest`
    - `GET|POST|PATCH /api/v1/alert-rules`, `GET /api/v1/alerts`
    - `GET /api/v1/stream` (Server-Sent Events: live `telemetry`, `alert`, `command`, `device.state` events)
  - **Dashboard auth & initial admin:** `sqlserver-init/03-dashboard-accounts.sql` creates `dbo.DashboardAccounts` with **no hardcoded seed password**. With `DASHBOARD_REGISTRATION_ENABLED=true`, register your first account via `http://localhost:80/register.html` (or `POST /auth/register`); per `contract.js`, the first registered account automatically receives the `admin` role unless `DASHBOARD_ADMIN_USERNAME`/`DASHBOARD_ADMIN_EMAIL` are set. Non-health `/api/v1/*` calls require either a signed `campusx_session` cookie or `X-API-Key` (see `.env.example`) alongside auth rules documented in `contract.js`.

---

## Git Collaboration & CI/CD Workflow

1. Create a branch off `main` (`feat/<name>-<area>` or `fix/<name>-<area>`) and open a Pull Request into `main`.
2. **Public Repo Secret Guard:** Never commit `.env`, `wifi_secrets.h`, `secrets.h`, personal Wi-Fi passwords, API keys, or token paths.
3. On every PR and push to `main`, [`.github/workflows/ci.yml`](.github/workflows/ci.yml) runs `npm run check:syntax` and validates both compose overlays. On push to `main`, it builds `linux/amd64` images with GHA layer caching and publishes them to public `ghcr.io/omartebo/campusx-*`.

---

## Firmware (Optional — Preinstalled PlatformIO Only)

- **`espcam-firmware/`:** Hiwonder ESP32-S3-CAM (`GC2145`, 8 MB OPI PSRAM unlocked via `dio_opi`, STA-only DRAM optimization). Serves `/jpg` and `/health` on `:80`, exposes `/wifi-config` NVS portal, and supports **Option A outbound push** (`POST http://<server_ip>:5000/ingest` at 2 Hz when `CV_SOURCE=push`).
- **`CampusX-Firmware/board3/`:** ESP32 sensor/relay environments (`telem_smoke`, `telem_fan_cmd`, `telem_all`, etc.).
- Firmware builds/flashing are only for contributors who already have PlatformIO installed—do not install PlatformIO inside automated Docker/backend tasks.
