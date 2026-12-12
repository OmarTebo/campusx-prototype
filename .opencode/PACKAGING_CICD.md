# CampusX Packaging & CI/CD Plan

**Date:** 2026-12-12

---

## 1. Small Shareable Package (No Build Files)

### 1.1 What to exclude
```
.pio/              # PlatformIO build artifacts
build/             # Generic build output
*.bin, *.elf, *.hex  # Compiled firmware binaries
node_modules/      # npm dependencies
.git/              # Git history (optional — keep if colleagues need history)
__pycache__/       # Python cache
.env               # Local secrets (provide .env.example instead)
*.pid, *.log       # Runtime artifacts
```

### 1.2 What to include
```
docker-compose.yml
README.md
.env.example
CampusX-Backend-v2/src/     # source only
CampusX-Backend-v2/package.json
CampusX-Backend-v2/package-lock.json
CampusX-Firmware/board3/    # source only (platformio.ini + include/ + src/)
CampusX-Firmware/board3/platformio.ini
sqlserver-init/             # seed scripts
frontend/                   # source only
```

### 1.3 Packaging command (PowerShell)
```powershell
# Create minimal zip without build artifacts
Compress-Archive -Path "docker-compose.yml", "README.md", ".env.example", "CampusX-Backend-v2", "CampusX-Firmware/board3", "sqlserver-init", "frontend" -DestinationPath "campusx_project_minimal.zip"
```

### 1.4 README.md minimum contents
- Prerequisites (Docker, Node.js, PlatformIO, SQL Server)
- Build order: DB → Backend → Frontend → Firmware
- How to register device (API endpoint once implemented, or SQL seed for now)
- How to flash firmware (`pio run -e telem_smoke -t upload`)
- How to verify telemetry (`GET /api/v1/telemetry/latest`)

---

## 2. CI/CD Pipeline

### 2.1 GitHub Actions workflow (`.github/workflows/ci.yml`)

```yaml
name: CI
on: [push, pull_request]

jobs:
  backend:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - uses: actions/setup-node@v4
        with: { node-version: '20' }
      - run: cd CampusX-Backend-v2 && npm ci && npm test
      - run: cd CampusX-Backend-v2 && docker build -t campusx-backend .

  frontend:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - run: cd frontend && docker build -t campusx-frontend .

  firmware:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - uses: actions/setup-python@v4
      - run: pip install platformio
      - run: cd CampusX-Firmware/board3 && pio run -e telem_smoke && pio run -e telem_dht22 && pio run -e telem_ldr && pio run -e telem_pir && pio run -e telem_inmp441 && pio run -e telem_fan_cmd && pio run -e telem_all
```

### 2.2 Docker layer caching
- Use `COPY package.json package-lock.json ./` before `COPY . .` in backend Dockerfile
- Use `pip install` cache for PlatformIO
- Multi-stage builds for frontend (build in node, serve in nginx)

### 2.3 Dev mode (no full rebuild)
- Backend: volume mount `CampusX-Backend-v2/src/` → container, `nodemon` or `node --watch`
- Frontend: volume mount + dev server
- Firmware: cannot hot-reload on ESP32, but `pio run` + `pio device monitor` is fast iteration

---

## 3. Database Container Decision

| Platform | mssql container? | Connection |
|---|---|---|
| Windows (x86_64) | ✅ Yes | `mssql:1433` (docker service) |
| RPi5 (ARM64) | ❌ No | External Windows SQL Server `192.168.100.115:1433` |

`docker-compose.yml` should conditionally include mssql service, or use environment variable `USE_MSSQL_CONTAINER=true/false`.
