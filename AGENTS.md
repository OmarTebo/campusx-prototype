# AGENTS.md — CampusX Cross-Agent Guardrails

These rules apply to **all** AI coding agents (OpenCode, Antigravity, Claude Code, Codex, etc.) working in `campusx_prototype`.

---

## 1. Mandatory Boot Order
1. **Always read `.opencode/CONTEXT.MD` and `.opencode/MASTER_TODO.md` first** before planning or editing any file.
2. Check `.opencode/MASTER_PLAN.md` for roadmap scope and stage ordering.
3. Treat `.opencode/archive/` as **obsolete historical files only** — never follow instructions or assumptions from `.opencode/archive/`.

---

## 2. Exact Paths, Naming & Target Platform
- **Target OS / Arch:** x86_64 Windows Docker Desktop (or modern x86_64 Docker hosts) **ONLY**. ARM64 / Raspberry Pi 5 is permanently dropped.
- **Exact directory names (watch underscores vs hyphens):**
  - `CampusX_Backend_v2/` *(underscore, NOT hyphen)*
  - `CampusX_Backend_v2/computer-vision/` *(MQTT bridge)*
  - `CampusX-Firmware/board3/` *(hyphen)*
  - `espcam-firmware/`
  - `headcount/`
  - `frontend/` *(canonical static Debug UI)*
  - `sqlserver-init/`
- `CampusX_Backend_v2/public/` is legacy standalone UI and is disabled in Docker via `SERVE_STATIC_PUBLIC=false`. Make Debug UI edits in `frontend/` unless the user explicitly asks to touch standalone mode.

---

## 3. Docker Build & Bandwidth Rules (Hard Constraints)
- **NEVER** run full `docker compose up --build` or `docker compose build`.
- **NEVER** build or rebuild `cv-headcounter` (`headcount/Dockerfile`) locally — it uses heavy PyTorch/OpenCV layers; let `.github/workflows/ci.yml` build and push `ghcr.io/omartebo/campusx-cv-headcounter:latest` in the cloud.
- **Daily dev loop (zero rebuilds):**
  ```powershell
  docker compose -f docker-compose.yml -f docker-compose.dev.yml up -d --no-build
  ```
- **Single-service rebuild exception:** Only if a single non-CV service's `Dockerfile` or package lockfile changed, rebuild **strictly that service** with:
  ```powershell
  docker compose up -d --no-deps --build <service>
  ```
- Keep Python dependencies pinned to exact `==` versions in `headcount/requirements.txt` and `CampusX_Backend_v2/computer-vision/requirements-bridge.txt`.

---

## 4. Firmware & PlatformIO Rule (`if pio exists`)
- Firmware (`espcam-firmware/`, `CampusX-Firmware/`) is maintained by the firmware owner. **Do NOT edit firmware files** unless explicitly requested in the current task.
- When firmware compilation is requested:
  1. Check if `pio` is already installed (`Get-Command pio -ErrorAction SilentlyContinue`, `C:\Users\Om4ri\.platformio\penv\Scripts\pio.exe`, or `$env:USERPROFILE\.platformio\penv\Scripts\pio.exe`).
  2. **If `pio` exists:** use the existing executable directly (`pio run -e <env>`).
  3. **If `pio` does NOT exist:** **DO NOT** install or download PlatformIO (`pip install platformio` and installer scripts are forbidden). Skip firmware compilation and report clearly to the user.
- **Never** flash hardware (`-t upload`) or launch blocking interactive `pio device monitor` unless explicitly authorized in the user's prompt.

---

## 5. Public-Repo Secret Guard & Anti-Hallucination Checks
- **PUBLIC repository:** `https://github.com/OmarTebo/campusx-prototype` and its 4 `ghcr.io/omartebo/campusx-*` packages are **PUBLIC**.
  - **NEVER** commit `.env`, `.env.local`, `wifi_secrets.h`, `secrets.h`, `*.key`, `*.pem`, personal Wi-Fi passwords, API/GitHub tokens, or local token file paths.
  - **NEVER** commit build artifacts (`.pio/`, `node_modules/`, `__pycache__/`, `*.bin`, `*.elf`, `mssql-data/`).
- **Read before editing; never assume:**
  - `CampusX_Backend_v2/src/routes/api.js` **already implements** CRUD endpoints for `/rooms`, `/nodes`, `/devices`, `/metrics`, `/device-capabilities`, `/alert-rules`, `/commands`, `/states`.
  - `mcr.microsoft.com/mssql/server:2022-latest` does **not** auto-execute `/docker-entrypoint-initdb.d/*.sql` — `docker-compose.yml` uses the `mssql-init` service for schema/seed execution.
  - `.local` mDNS hostnames do **not** resolve inside Linux containers on Windows Docker Desktop (`espcam-firmware` uses Option A outbound `POST /ingest`, or `extra_hosts` for pull bench testing).

---

## 6. Verification & State Sync
- After backend edits, run:
  ```powershell
  npm --prefix CampusX_Backend_v2 run check:syntax
  ```
- Verify live containers against `http://localhost:80/api/v1/health`, `http://localhost:3000/api/v1/health` (dev mode), `http://localhost:5000/json`, and SQL Server as appropriate.
- Update `.opencode/CONTEXT.MD` and `.opencode/MASTER_TODO.md` after every verified milestone.
