# CampusX — Smart Campus IoT, CV Occupancy & Automation Prototype

CampusX is an x86_64 Dockerized smart-campus platform combining ESP32 sensor/actuator nodes, an ESP32-S3 camera eye, YOLOv8 + ByteTrack people counting, Mosquitto MQTT messaging, SQL Server persistence, and a Node.js/Express API with live SSE updates.

> **Target Platform:** Windows x86_64 Docker Desktop (or any modern x86_64 Docker host). ARM64 / RPi5 is **not** supported.

---

## Repository Map

```text
campusx-prototype/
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
├── .github/workflows/ci.yml          # CI syntax/compose checks + integration boot + GHCR build/publish
├── .opencode/                        # Active project truth: CONTEXT.MD, MASTER_PLAN.md, MASTER_TODO.md
│   └── FRESH_PULL_TODO.md            # Anti-hallucination ledger for fresh-clone/teammate onboarding
├── scripts/verify-stack.ps1          # Fresh-pull health/verification script (Windows)
├── CLAUDE.md                         # Short pointer for agents that do not auto-load AGENTS.md
├── REVIEW.md                         # Fresh-pull hardening change review dossier (evidence, risks, checklist)
├── AGENTS.md                         # Mandatory guardrails for AI coding agents
└── README.md                         # This guide
```

### Docker Services & Ports

| Service | Host port (env override) | Purpose |
|---|---|---|
| `frontend` | `:80` (`FRONTEND_PORT`) | `nginx:alpine` serving `frontend/` and proxying `/api/`, `/auth/` and `/docs` to `backend:3000` (SSE unbuffered) |
| `backend` | `:3000` (`BACKEND_PORT`, dev overlay only) | Node.js/Express API + MQTT subscriber + SSE |
| `mssql` | `:1433` (`MSSQL_PORT`) | Containerized SQL Server 2022 Express (`CampusX` database, persisted in `mssql-data` volume) |
| `mssql-init` | — | One-shot init runner reusing `mssql` image; creates schema if absent and runs `sqlserver-init/02..07*.sql` |
| `mqtt` | `:1883` (`MQTT_PORT`) | Eclipse Mosquitto 2 MQTT broker |
| `cv-headcounter` | `:5000` (`CV_PORT`) | Flask + YOLOv8n + ByteTrack service (`/ingest`, `/json`, `/frame`, `/health`) |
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

**Port conflicts:** defaults are `80`, `1433`, `1883`, and `5000`. If any are occupied, set `FRONTEND_PORT`, `MSSQL_PORT`, `MQTT_PORT`, or `CV_PORT` in `.env` before `up -d` (for example `FRONTEND_PORT=8080`). The rest of this guide assumes defaults; substitute your port if you change it. `BACKEND_PORT` only applies to the dev overlay (`3000` by default).

### Verify Mode A Is Running
1. Confirm `mssql-init` finished with exit code `0`:
   ```bash
   docker compose -f docker-compose.yml -f docker-compose.prod.yml ps -a
   ```
   Use `-a`: a one-shot container that exited is hidden from plain `ps`. If it failed, inspect `docker compose ... logs mssql-init`.
2. One-shot verification (recommended on Windows):
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts/verify-stack.ps1
   ```
   It checks `mssql-init`, backend/DB/MQTT health, CV `/json`, and the frontend, then prints PASS/FAIL plus diagnostic commands.
3. Manual checks:
   ```powershell
   curl.exe http://localhost:80/api/v1/health
   curl.exe http://localhost:5000/json
   ```
   Expected health: HTTP `200` with `"status":"ok"`, `"database":"connected"`, `"mqtt":"connected"`.
   Expected CV: HTTP `200` JSON (`{"candidates":0,"infer_ms":...,"raw":0,"status":...,"ts":...}`); `ts` stays empty until a frame is pushed (see **Inject Demo Data**).
   On Windows PowerShell 5.1, use `curl.exe`; the bare `curl` alias points at `Invoke-WebRequest` and does not accept these flags.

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

## Windows / PowerShell Notes

- **Use `curl.exe`, not bare `curl`.** In Windows PowerShell 5.1, `curl` is an alias for `Invoke-WebRequest` and rejects `-H`, `-X`, `--data-binary`, and similar curl flags. PowerShell 7 may have no `curl` alias at all.
- **`docker compose` writes progress to stderr.** PowerShell 5.1 can print a red `NativeCommandError` and set `$LASTEXITCODE=1` even when the operation succeeded (pull, start, stop). Confirm with `docker compose ... ps -a` and `docker images` rather than trusting the red text. In scripts, use `cmd /c "docker compose ..."` or inspect the resulting containers.
- **`Start-Process -ArgumentList` does not quote spaces.** `Start-Process curl.exe -ArgumentList @('-H','X-API-Key: value','http://...')` passes `-H X-API-Key:` plus a stray URL, producing misleading `401` responses. Use `curl.exe` directly with the header quoted, or pass one fully quoted argument string.
- **`docker compose ps` hides exited one-shot containers.** Use `docker compose ... ps -a`; otherwise a failed `mssql-init` disappears from the list.
- **Paths with spaces break naive uploads.** The repo contains a JPEG with spaces in its name; `curl.exe --data-binary "@frontend\WhatsApp Image ....jpeg"` may send an empty body. Copy it to a space-free path first (`Copy-Item -LiteralPath ... -Destination frame.jpg`).
- **Docker Desktop must be running with the Linux engine.** `docker info` must succeed before any compose command.

---

## Inject Demo Data (No Hardware Required)

The seeds create exactly two devices:

| Device code | Room | Seeded metrics |
|---|---|---|
| `people-counter-lab-01` | `lab-01` | `people_count` |
| `esp32-lab-03` | `lab-03` | `temperature`, `humidity`, `light_intensity`, `motion`, `noise_db_avg`, `noise_db_peak`, `fan_state` |

`esp32-lab-01` is **not** seeded. `fake-esp32.js` defaults to `DEVICE_ID=esp32-lab-01`; `fake-actuator.js` subscribes to **all** devices by default (`smart-campus/devices/+/commands`) and can be restricted with `ACTUATOR_DEVICE_CODE`. Always pass `DEVICE_ID=esp32-lab-03` to the telemetry simulator unless you first create `esp32-lab-01` through the API.

### Telemetry via the repository simulator

```powershell
docker compose -f docker-compose.yml -f docker-compose.prod.yml exec `
  -e MQTT_URL=mqtt://mqtt:1883 -e DEVICE_ID=esp32-lab-03 `
  backend node fake-esp32.js
```

This publishes four temperature/humidity scenarios (normal, warning, critical, recovered) and exits. The critical sample (42.5 °C) trips the seeded temperature alert. Add `-e SIMULATOR_INTERVAL_MS=1000` for a faster demo (default is 5000 ms between samples). Inside a container, `mqtt://localhost:1883` points at the backend container itself — always use the service name `mqtt`.

### Relay command round-trip

Start the simulated actuator in one terminal (it blocks):

```powershell
docker compose -f docker-compose.yml -f docker-compose.prod.yml exec `
  -e MQTT_URL=mqtt://mqtt:1883 backend node fake-actuator.js
```

In a second terminal, sign in and send a command:

```powershell
curl.exe -s -c cookies.txt -X POST http://localhost:80/auth/login `
  -H "Origin: http://localhost" -H "Content-Type: application/json" `
  --data-binary '{"username":"you@example.com","password":"your-password"}'

curl.exe -s -b cookies.txt -X POST http://localhost:80/api/v1/commands `
  -H "Content-Type: application/json" `
  --data-binary '{"deviceCode":"esp32-lab-03","commandType":"set_state","payload":{"state":"on"}}'
```

`GET /api/v1/commands?limit=1` should show `completed`, and `GET /api/v1/states/latest` should show `relay_state=on`. The actuator only simulates; no physical relay moves. Without a responder, commands remain `sent` and time out after `COMMAND_TIMEOUT_SECONDS` (default 120 s).

### Raw MQTT publish

```powershell
$payload = '{"device_id":"esp32-lab-03","message_id":"manual-001","readings":[{"metric":"temperature","value":41.0,"unit":"C"},{"metric":"humidity","value":58.0,"unit":"%"},{"metric":"motion","value":true,"unit":"bool"}]}'
$payload | docker compose -f docker-compose.yml -f docker-compose.prod.yml exec -T mqtt `
  mosquitto_pub -h 127.0.0.1 -t smart-campus/telemetry -q 1 -s
```

Telemetry typing rules:
- `motion` and `fan_state` are **boolean** metrics — send JSON `true`/`false`, not `0`/`1`; invalid readings are skipped.
- `temperature = -127` is a disconnected-sensor sentinel and is skipped.
- Unregistered devices/metrics are skipped per reading; valid siblings in the same payload still persist.
- `recorded_at` is optional. A future timestamp can make `/api/v1/telemetry/latest` keep showing an older value; use the current time for demos.

### CV frame ingress

`CV_SOURCE=push` is the default, so `/json` stays at `ts:""` until a frame arrives:

```powershell
curl.exe -s -X POST -H "Content-Type: image/jpeg" --data-binary "@frame.jpg" http://localhost:5000/ingest
curl.exe -s http://localhost:5000/json
```

The `mqtt-bridge` polls `/json` every 2 s and publishes `people_count` for `people-counter-lab-01`. A photo with no people yields a valid `people_count=0`; that still proves the pipeline. Webcam mode (`CV_SOURCE=0`) needs Linux/WSL device passthrough and does not work on plain Windows Docker Desktop.

### Verify injected data

```powershell
curl.exe -s -H "X-API-Key: campusx-dev-key" http://localhost:80/api/v1/telemetry/latest
curl.exe -s -H "X-API-Key: campusx-dev-key" "http://localhost:80/api/v1/alerts?limit=5"
```

Use the `API_KEY` value from your `.env`; the default above is for local development only.

---

## Troubleshooting

### Docker daemon / engine

`failed to connect to the docker API at npipe://...` means Docker Desktop is not running. Start it and wait for the Linux engine; `docker info` must succeed. Windows containers mode cannot run these Linux images.

### Port already allocated

Defaults are `80`, `1433`, `1883`, and `5000` (`3000` for the dev backend). Set `FRONTEND_PORT`, `MSSQL_PORT`, `MQTT_PORT`, or `CV_PORT` (`BACKEND_PORT` for dev) in `.env`, then `up -d` again. A previous CampusX clone may still be running: stop it (`docker compose stop` in that directory) or use distinct ports. Windows/Hyper-V can also reserve a port with nothing visibly listening; check `netsh interface ipv4 show excludedportrange protocol=tcp`.

### `mssql-init` failed / backend never starts

Run `docker compose ... ps -a` (the `-a` is required) and `docker compose ... logs mssql-init`. The current `docker-compose.yml` already carries two fresh-clone fixes:

- `mssql` healthcheck uses `sqlcmd -S 127.0.0.1`; `localhost` resolved to `::1` first on the audited host and timed out.
- `mssql-init` passes `-I` to `sqlcmd`; `03-dashboard-accounts.sql` creates a filtered unique index, which fails with `Msg 1934` when `QUOTED_IDENTIFIER` is off.

If you run ad-hoc `sqlcmd` DML against `dbo.DashboardAccounts`, pass `-I` too.

SQL Server needs roughly 2 GB of RAM. The images total about 5.6 GB unpacked; give Docker Desktop at least 4 GB of memory and 15–20 GB of free disk.

### `503 AUTH_NOT_CONFIGURED`

No dashboard account exists yet. Register at `http://localhost:80/register.html` (or `POST /auth/register`), then retry. Before the first account, protected `/api/v1/*` routes return `503` **when no credential is supplied** (a valid `X-API-Key` still works) even though health is `ok`.

### `403 INVALID_ORIGIN` on register/login

The `Origin` header must match `PUBLIC_ORIGIN` or `${req.protocol}://${Host}`. Through nginx, `Host` loses the default `:80`, so curl/Postman must send `Origin: http://localhost` (not `http://localhost:80`). Browsers do this automatically.

### First account is not admin

Current code promotes the first account immediately after registration when no admin exists. If you are running an older image, restart the backend once (`docker compose ... restart backend`) or pull the current image. If `DASHBOARD_ADMIN_USERNAME` / `DASHBOARD_ADMIN_EMAIL` are set, that account is promoted instead (both must match the same account when both are set).

### Commands stay `sent`

Start `fake-actuator.js` with `MQTT_URL=mqtt://mqtt:1883` (see **Inject Demo Data**). A command needs a device subscribed to `smart-campus/devices/<deviceCode>/commands`; otherwise it times out.

### Telemetry missing or stale

Check the backend log for `[Telemetry] Skipped ...`. Common causes: boolean metric sent as `0`/`1`, `-127` disconnected sentinel, unregistered device/metric, or a future `recorded_at`. See **Inject Demo Data** for the typing rules.

### CV `/json` has an empty `ts`

Expected until a frame arrives. With `CV_SOURCE=push`, POST a JPEG to `/ingest` or connect the ESP-CAM. With `CV_SOURCE=0`, webcam access needs Linux/WSL passthrough and is unsupported on plain Windows Docker Desktop.

### Stale data or schema after a pull

The `mssql-data` named volume persists across `up`/`down`. `mssql-init` skips `01` when the `CampusX` schema exists and re-applies idempotent `02..07`, so schema changes in `01` are not applied to an existing volume. For a clean demo database only: `docker compose ... down -v` — this deletes telemetry and dashboard accounts. Cloning into a different folder name creates a different Compose project/volume; renaming a folder orphans the old volume.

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
  - **Dashboard auth & initial admin:** `sqlserver-init/03-dashboard-accounts.sql` creates `dbo.DashboardAccounts` with **no hardcoded seed password**. With `DASHBOARD_REGISTRATION_ENABLED=true`, register your first account via `http://localhost:80/register.html` (or `POST /auth/register`). The current source promotes the first account to `admin` immediately when no admin exists; the check also runs at backend startup. (Images published before this fix require one backend restart after the first signup; see **Troubleshooting**.) If `DASHBOARD_ADMIN_USERNAME`/`DASHBOARD_ADMIN_EMAIL` are set, they select the admin account instead (both must match the same account when both are set).
  - **API auth matrix (verified against the running stack):**
    - Protected `/api/v1/*` calls accept either the signed `campusx_session` cookie or a valid `X-API-Key` header.
    - `GET /api/v1/stream` accepts the cookie, the `X-API-Key` header, or — for browser `EventSource`, which cannot set headers — `?apiKey=` / `?api_key=` on that route only.
    - `POST /api/v1/commands` requires a signed-in user because it records `requestedBy`; `X-API-Key` alone returns `401 AUTH_REQUIRED` (`"A signed-in CampusX user is required to send commands"`). `GET /api/v1/commands` accepts either credential.
    - `/auth/account` and `/auth/admin/*` require a dashboard session; an API-key principal carries no dashboard role.

---

## Git Collaboration & CI/CD Workflow

1. Create a branch off `main` (`feat/<name>-<area>` or `fix/<name>-<area>`) and open a Pull Request into `main`.
2. **Public Repo Secret Guard:** Never commit `.env`, `wifi_secrets.h`, `secrets.h`, personal Wi-Fi passwords, API keys, or token paths.
3. On every PR and push to `main`, `backend-check` runs `npm ci`, `npm run check:syntax`, and validates both compose overlays. The `stack-integration` job then boots `mqtt` + `mssql` + `mssql-init` + a source-built `backend`, asserts `mssql-init` exited `0`, and calls `/api/v1/health` expecting `ok / database connected / mqtt connected`. This is the job that catches SQL-init and healthcheck breakage that a `config --quiet` check cannot see.
4. On push to `main` only, after both jobs pass, `docker-publish` builds `linux/amd64` images with GHA layer caching and publishes `:latest` and `:${github.sha}` tags to public `ghcr.io/omartebo/campusx-*`. Pull requests do not publish.
5. **Pin images for demos:** `docker-compose.prod.yml` defaults to `IMAGE_TAG=latest`. For a repeatable demo, set `IMAGE_TAG=<full-sha>` in `.env` before `pull`/`up` (CI publishes that tag on every `main` push). **Verified release (2026-12-14):** tag `fresh-pull-hardening-2026-12-14` → commit `0f4591a166f4422add92efe311721e26dd405b83`; GitHub Actions run [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304) passed `stack-integration` and published matching `:latest` digests for all four images. Use `IMAGE_TAG=0f4591a166f4422add92efe311721e26dd405b83` for that exact revision.
6. **Forks:** GHCR packages default to **private** even when the repository is public. A fork's CI publishes under the fork owner; set `IMAGE_REGISTRY=ghcr.io/<owner>` and make the four packages public, or `docker login ghcr.io` with a token. Pulling Omar's public images requires no login.
7. **Floating bases:** `mcr.microsoft.com/mssql/server:2022-latest` and `eclipse-mosquitto:2` are not pinned. A future base-image update can change `sqlcmd` or healthcheck behavior; pin verified digests/tags for a handoff.

---

## Firmware (Optional — Preinstalled PlatformIO Only)

- **`espcam-firmware/`:** Hiwonder ESP32-S3-CAM (`GC2145`, 8 MB OPI PSRAM unlocked via `dio_opi`, STA-only DRAM optimization). Serves `/jpg` and `/health` on `:80`, exposes `/wifi-config` NVS portal, and supports **Option A outbound push** (`POST http://<server_ip>:5000/ingest` at 2 Hz when `CV_SOURCE=push`).
- **`CampusX-Firmware/board3/`:** ESP32 sensor/relay environments (`telem_smoke`, `telem_fan_cmd`, `telem_all`, etc.).
- Firmware builds/flashing are only for contributors who already have PlatformIO installed—do not install PlatformIO inside automated Docker/backend tasks.
