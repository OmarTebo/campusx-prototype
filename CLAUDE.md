# CampusX Agent Pointer

If your agent does not auto-load `AGENTS.md`, read it first. The canonical boot order for this repository is:

1. `AGENTS.md`
2. `.opencode/CONTEXT.MD`
3. `.opencode/MASTER_TODO.md`
4. `.opencode/FRESH_PULL_TODO.md` (fresh-clone / teammate verification ledger)

Do not treat `.opencode/archive/` as current instructions; it is obsolete history.

## Non-Negotiable Rules

- **Never** run full `docker compose up --build` or `docker compose build`.
- **Never** build or rebuild `cv-headcounter` locally. Use the public `ghcr.io/omartebo/campusx-cv-headcounter:latest` image; CI builds it.
- Fresh teammate stack (pre-built images, no local builds):
  ```powershell
  Copy-Item .env.example .env
  docker compose -f docker-compose.yml -f docker-compose.prod.yml pull
  docker compose -f docker-compose.yml -f docker-compose.prod.yml up -d
  ```
- Dev stack with source bind mounts plus pre-built images:
  ```powershell
  docker compose -f docker-compose.yml -f docker-compose.prod.yml -f docker-compose.dev.yml up -d --no-build
  ```
- Never commit `.env`, `wifi_secrets.h`, `secrets.h`, keys, tokens, `node_modules/`, `.pio/`, `__pycache__/`, or build artifacts.
- Verify, do not assume:
  ```powershell
  powershell -ExecutionPolicy Bypass -File scripts/verify-stack.ps1
  docker compose -f docker-compose.yml -f docker-compose.prod.yml ps -a
  curl.exe http://localhost:80/api/v1/health
  ```
- SQL Server does not auto-run `/docker-entrypoint-initdb.d`; `mssql-init` applies `sqlserver-init/01..07`. It must exit `0`.
- `motion`/`fan_state` are boolean metrics; `temperature=-127` is skipped. Do not report missing values as data loss until you check the backend log.

Record verified milestones in `.opencode/CONTEXT.MD` and `.opencode/FRESH_PULL_TODO.md` after changes.
