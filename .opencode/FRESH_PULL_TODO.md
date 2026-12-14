# CampusX Fresh-Pull Hardening TODO (Anti-Hallucination Ledger)

**Created:** 2026-12-14
**Scope:** Make a fresh clone + fresh `mssql-data` volume work for teammates and fresh AI agents on `x86_64 Windows Docker Desktop`.
**Rule:** This file records only verified facts and exact file paths. If reality contradicts this ledger, stop, verify, then update this ledger and `.opencode/CONTEXT.MD`.

**Related truth:** `.opencode/CONTEXT.MD` (environment/contracts) · `.opencode/MASTER_TODO.md` (stage tracker) · `.opencode/MASTER_PLAN.md` (roadmap) · `.opencode/archive/` (obsolete — never follow).

**Review dossier:** root `REVIEW.md` — file-by-file change rationale, verification matrix, residual risks, rollback plan, and reviewer checklist. It is a review artifact and can be removed after merge.

---

## Status Legend

- `[ ]` not started
- `[~]` in progress
- `[x]` done **and verified** (evidence recorded below the task)
- `[!]` blocked (reason recorded)

---

## P0 — Blockers (fresh clone cannot run without these)

### [x] P0.1 Fix `mssql-init` QUOTED_IDENTIFIER failure
- **File:** `docker-compose.yml` → `services.mssql-init.command`
- **Change:** add `-I` to both `sqlcmd -b ... -i ...` invocations.
- **Why:** `sqlserver-init/03-dashboard-accounts.sql` creates the filtered unique index `UX_DashboardAccounts_Email` (`WHERE Email IS NOT NULL`). `sqlcmd` defaults to `QUOTED_IDENTIFIER OFF`; the index fails with `Msg 1934`.
- **Verify:** `docker compose -f docker-compose.yml -f docker-compose.prod.yml up -d`; then `docker inspect cicd_test-mssql-init-1` → `State.ExitCode == 0`; logs end with `[mssql-init] Database initialization complete.`
- **Evidence (2026-12-14):** exit `0`; seeds applied through `07-seed-board3-lab-03.sql`; `Rooms=2, Nodes=2, Devices=2, Metrics=10, AlertRules=2`.
- **Status:** fixed and published on `main` 2026-12-14 under annotated tag `fresh-pull-hardening-2026-12-14`.

### [x] P0.2 Fix `mssql` healthcheck IPv6 loopback timeout
- **File:** `docker-compose.yml` → `services.mssql.healthcheck.test`
- **Change:** `sqlcmd -S localhost` → `sqlcmd -S 127.0.0.1`.
- **Why:** inside the container `/etc/hosts` resolves `localhost` to `::1` first; on this Docker Desktop host the ODBC connection to `::1:1433` times out, so the container stays `unhealthy` and blocks `mssql-init` via `depends_on.condition: service_healthy`.
- **Verify:** `docker compose ... ps` shows `mssql ... (healthy)`; `docker exec cicd_test-mssql-1 /opt/mssql-tools18/bin/sqlcmd -S 127.0.0.1 -U sa -P "$SA_PASSWORD" -C -Q "SELECT 1"` returns `1`.
- **Evidence (2026-12-14):** `127.0.0.1` returns `1`; `localhost` still times out; health gate passed after the edit.
- **Status:** fixed and published on `main` 2026-12-14 under annotated tag `fresh-pull-hardening-2026-12-14`.

### [x] P0.3 Publish the P0 fixes to `main`
- **Files:** `docker-compose.yml`
- **Action:** committed directly on `main` (owner-authorized) instead of a PR branch; annotated tag added for identification.
- **Verify:** `git ls-remote origin refs/heads/main refs/tags/fresh-pull-hardening-2026-12-14`; a teammate's fresh clone contains both compose fixes.
- **Status (2026-12-14):** **published** on `main` as commit `0f4591a166f4422add92efe311721e26dd405b83` under annotated tag `fresh-pull-hardening-2026-12-14` (tag object `1897f4ea5f4dbcc1916216574021f23f6449fb65`, peeled to the commit). Remote refs verified; a fresh clone of the tag contains the fixes. See the Evidence Log.

### [x] P0.4 Add a CI integration job that boots SQL + runs `mssql-init`
- **File:** `.github/workflows/ci.yml`
- **Action:** added `stack-integration` (needs `backend-check`, 20-minute timeout) that:
  1. checks out and copies `.env.example` to `.env`,
  2. runs `docker compose -f docker-compose.yml up -d --build backend` (builds the current backend source, starts `mqtt` + `mssql` + `mssql-init` as dependencies),
  3. asserts `mssql-init` state `exited` and exit code `0`,
  4. runs a Node HTTP probe inside the backend container (up to 30 attempts, 2 s apart) and asserts HTTP 200 with `status:ok`, `database:connected`, `mqtt:connected`,
  5. dumps compose state/logs on failure and always runs `docker compose ... down -v`.
- **Why:** current CI only ran `npm ci`, `npm run check:syntax`, and `docker compose config --quiet`; it never executed SQL init, so P0.1/P0.2 passed CI.
- **Status (2026-12-14):** workflow YAML parses (`python yaml.safe_load`); `docker compose -f docker-compose.yml config --quiet` exits 0; the exact Node health probe was executed inside the live backend container and passed. **GitHub Actions run [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304) passed:** `backend-check` 16 s, `stack-integration` 1 m 7 s (`mssql-init` exit 0 + health probe), then all four `docker-publish` matrix jobs succeeded. The only annotations were Node.js 20 action-deprecation warnings.

### [~] P0.5 Make the CI job assert failure, not just run commands
- **File:** `.github/workflows/ci.yml`
- **Action:** explicit `docker inspect` assertions for `mssql-init` (`State.Status == exited`, `State.ExitCode == 0`) and a Node health probe that exits nonzero on non-200 or any of `status/database/mqtt` not healthy. Failures dump `docker compose ps -a` and logs.
- **Status (2026-12-14):** assertions implemented and syntax-validated; the health probe was run inside the live container. **Positive path passed on GitHub** in run [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304): `mssql-init` exit assertion and health probe both succeeded. The negative GitHub path (remove `-I` → job fails) has **not** been executed on GitHub; local evidence that missing `-I` fails: `mssql-init` originally exited 1 on `Msg 1934`, and an ad-hoc `DELETE FROM dbo.DashboardAccounts` without `-I` failed the same way.

---

## P1 — Documentation Corrections (prevent fresh-agent hallucination)

### [x] P1.1 Promote first account immediately + document it
- **Files:** `CampusX_Backend_v2/src/middleware/dashboardAuth.js`, `README.md`, `CampusX_Backend_v2/src/docs/contract.js`.
- **Change:** `registerHandler` now calls the idempotent `ensureAdminAccount(pool)` after inserting the account, then reloads the cache before issuing the session. Startup promotion still runs. `DASHBOARD_ADMIN_USERNAME` / `DASHBOARD_ADMIN_EMAIL` still override the automatic first-account promotion when configured.
- **Evidence (2026-12-14):** isolated probe database `CampusX_AuthProbe` with **0** `DashboardAccounts` and a disposable backend container running the modified module: `POST /auth/register` → HTTP `201`, response `role:"admin"`; SQL `dbo.DashboardAccounts` showed `first.admin.probe@campusx.test | admin`. Probe container removed and probe database dropped; the live `CampusX` accounts were not modified (verified `servoskull.test@campusx.test | admin`, `omartebo@gmail.com | user`).

### [x] P1.2 Correct the auth matrix
- **File:** `README.md` → Key endpoints / auth paragraph; `CampusX_Backend_v2/src/docs/contract.js` if needed.
- **Verified facts (2026-12-14, live HTTP tests):**
  - Protected `/api/v1/*` routes accept a **session cookie** (`campusx_session`) **or** a valid `X-API-Key` header.
  - `GET /api/v1/stream` accepts a session cookie, an `X-API-Key` header, **or** `?apiKey=` / `?api_key=` (query key exists because browser `EventSource` cannot set headers). All three were verified to emit `event: ready`.
  - `POST /api/v1/commands` passes the API-key guard but the handler requires a **signed-in user** for `requestedBy`; API-key-only POST returns `401 AUTH_REQUIRED` with `"A signed-in CampusX user is required to send commands"`. `GET /api/v1/commands` works with `X-API-Key` (HTTP 200).
  - `/auth/account`, `/auth/admin/*` require a dashboard session; API-key principals carry **no dashboard role** (`requireRole` in `src/policy/accessPolicy.js`).
  - **Tooling trap (this caused an earlier false claim):** PowerShell `Start-Process -ArgumentList @('-H','X-API-Key: value',...)` does **not** quote the header value, so curl receives `-H X-API-Key:` plus a stray URL. Use `curl.exe` directly with a quoted header, or pass one fully quoted argument string.
- **Verify:** `curl.exe -s -N --max-time 3 -H "X-API-Key: $API_KEY" http://localhost:80/api/v1/stream` → `event: ready`; `curl.exe -s -o NUL -w "%{http_code}" -H "X-API-Key: $API_KEY" http://localhost:80/api/v1/commands` → `200`; API-key-only `POST /api/v1/commands` → `401 AUTH_REQUIRED`.
- **Status (2026-12-14):** README auth matrix updated and `contract.js` `authentication.sse` + `/commands` auth note corrected. All three verifications ran and matched.

### [x] P1.3 Add PowerShell/Windows notes
- **File:** `README.md` → new “Windows/PowerShell Notes” section.
- **Facts to document:**
  - `curl` in Windows PowerShell 5.1 is an alias for `Invoke-WebRequest`; use `curl.exe` or `Invoke-RestMethod`.
  - `docker compose` writes progress to stderr; PowerShell may show red `NativeCommandError` / exit `1` even when the command succeeded. Verify with `docker compose ps -a` / `docker images`.
  - `cp` works as a PowerShell alias, but `cmd` users must use `copy`; prefer `Copy-Item`.
  - Paths with spaces (e.g., the JPEG in `frontend/`) break naive `curl --data-binary @path`; copy to a space-free path.
- **Verify:** run each documented command in Windows PowerShell 5.1 and PowerShell 7.
- **Status (2026-12-14):** README “Windows / PowerShell Notes” added, including the `Start-Process -ArgumentList` header-quoting trap that caused the earlier SSE/API-key false conclusion. `curl.exe`, `ps -a` hidden one-shot, space-containing JPEG failure, and PowerShell stderr noise were all observed live.

### [x] P1.4 Document demo/data-injection commands
- **File:** `README.md` → new “Inject Demo Data” section.
- **Facts to document:**
  - Seeded devices: `people-counter-lab-01` (room `lab-01`) and `esp32-lab-03` (room `lab-03`). `esp32-lab-01` is **not** seeded.
  - `fake-esp32.js` defaults to `DEVICE_ID=esp32-lab-01` and `MQTT_URL=mqtt://localhost:1883`; inside a container this is wrong. Use:
    ```powershell
    docker compose -f docker-compose.yml -f docker-compose.prod.yml exec -e MQTT_URL=mqtt://mqtt:1883 -e DEVICE_ID=esp32-lab-03 backend node fake-esp32.js
    ```
  - `fake-actuator.js` same MQTT URL fix:
    ```powershell
    docker compose -f docker-compose.yml -f docker-compose.prod.yml exec -e MQTT_URL=mqtt://mqtt:1883 backend node fake-actuator.js
    ```
  - CV is `CV_SOURCE=push` by default; `/json` stays empty until a frame is pushed:
    ```powershell
    curl.exe -X POST --data-binary "@frame.jpg" http://localhost:5000/ingest
    ```
  - `motion`/`fan_state` are boolean; send JSON `true`/`false`, not `0`/`1`. `temperature=-127` is intentionally skipped.
- **Verify:** run each command; confirm `GET /api/v1/telemetry/latest` and `GET /api/v1/states/latest` update.
- **Status (2026-12-14):** README “Inject Demo Data” added. Re-verified live: `docker compose ... exec -e MQTT_URL=mqtt://mqtt:1883 -e DEVICE_ID=esp32-lab-03 -e SIMULATOR_INTERVAL_MS=1000 backend node fake-esp32.js` published all 4 scenarios and exited 0; raw MQTT stdin pipe published `message_id: manual-readme-001` (`humidity=59.9`, telemetry id 26). CV `/ingest` and `fake-actuator.js` round-trip verified earlier.

### [x] P1.5 Add troubleshooting section
- **File:** `README.md` → new “Troubleshooting” section.
- **Cover:**
  - Docker daemon not running → start Docker Desktop, wait for Linux engine.
  - Port conflicts (`80`, `1433`, `1883`, `5000`, `3000`) → `Get-NetTCPConnection`, stop old CampusX stack or conflicting service; note Windows reserved ranges.
  - `mssql-init` failed → `docker compose ps -a`, `docker compose logs mssql-init`; verify `-I` and `127.0.0.1` fixes are present.
  - Resources → ~5.6 GB images, SQL needs ~2 GB RAM; recommend 8 GB host / 4 GB+ WSL, 15–20 GB free disk.
  - Existing volume → `down -v` only when a clean DB is intended.
  - `docker compose ps` hides exited one-shot → always use `-a` for `mssql-init`.
- **Verify:** each item matches an observed failure in this ledger.
- **Status (2026-12-14):** README “Troubleshooting” added; every item maps to an observed failure or verified code/config fact (daemon stopped, port conflicts, `Msg 1934`, `AUTH_NOT_CONFIGURED` 503, `INVALID_ORIGIN`, boolean/sentinel skips, CV push mode, volume persistence).

### [x] P1.6 Document host-port overrides
- **Files:** `README.md`, `.env.example`, `docker-compose.yml`, `docker-compose.dev.yml`.
- **Action:** parameterize ports with defaults that preserve current behavior:
  - `FRONTEND_PORT` (default `80`)
  - `MSSQL_PORT` (default `1433`)
  - `MQTT_PORT` (default `1883`)
  - `CV_PORT` (default `5000`)
  - `BACKEND_PORT` (default `3000`, dev overlay)
- **Verify:** `docker compose -f ... config` shows defaults; `FRONTEND_PORT=8080 ... up -d` publishes `8080:80`; health works at `http://localhost:8080/api/v1/health`.
- **Status (2026-12-14):** implemented in `docker-compose.yml` (`MQTT_PORT`, `MSSQL_PORT`, `CV_PORT`, `FRONTEND_PORT`), `docker-compose.dev.yml` (`BACKEND_PORT`), `.env.example`, and README. Live test with `FRONTEND_PORT=8080`: `docker port` showed `80/tcp -> 0.0.0.0:8080`, `GET http://localhost:8080/api/v1/health` returned HTTP 200 `ok/connected/connected`; restored to `:80` afterward and re-checked HTTP 200. All compose configs (`base`, `dev`, `prod`) exit 0.

### [x] P1.7 Add `CLAUDE.md` pointer for non-OpenCode agents
- **File:** new root `CLAUDE.md`.
- **Action:** one-screen pointer: read `AGENTS.md`, `.opencode/CONTEXT.MD`, `.opencode/MASTER_TODO.md`, `.opencode/FRESH_PULL_TODO.md`; never build `cv-headcounter`; use the three-file Mode B chain.
- **Why:** OpenCode/Codex auto-load `AGENTS.md`; other agent setups may not.
- **Verify:** file exists; content matches AGENTS rules.
- **Status (2026-12-14):** `CLAUDE.md` created with boot order, no-build rules, three-file dev chain, secret guard, typing rules, and verification commands.

### [x] P1.8 Make `.opencode` paths portable
- **Files:** `.opencode/CONTEXT.MD`, `.opencode/MASTER_TODO.md`, `AGENTS.md`.
- **Action:** mark author-machine absolute paths (`D:\school\GRAD_PROJECT\campusx_prototype`, `C:\Users\Om4ri\...`) as historical/example values, or replace with repo-relative paths. Do not delete verified environment facts.
- **Verify:** grep for `D:\school` and `C:\Users`; remaining occurrences are clearly marked as examples.
- **Status (2026-12-14):** `CONTEXT.MD` now says the absolute root is machine-specific and marks the author's checkout as an example; `AGENTS.md` uses `$env:USERPROFILE` for PlatformIO; the ground-truth clone path is labelled machine-specific. Remaining `D:\school`/`C:\Users` matches are only in `.opencode/archive/` (explicitly obsolete, never instructions) and this ledger's own task text.

---

## P2 — Hardening / Nice-to-Have

### [x] P2.1 Add `scripts/verify-stack.ps1`
- **File:** new `scripts/verify-stack.ps1`.
- **Action:** check `mssql-init` exit `0`, health JSON (`status/database/mqtt`), CV `/json` 200, frontend `/` 200, and print PASS/FAIL + diagnostic commands on failure.
- **Verify:** run against the live stack → all PASS; stop a container → relevant FAIL.
- **Status (2026-12-14):** `scripts/verify-stack.ps1` created and tested. Against the live stack: 7 PASS (daemon, mssql healthy, mssql-init exit 0, health, contract, frontend, CV), exit 0. With `cv-headcounter` stopped: CV check FAIL, exit 1; after restart all PASS again. Reads `FRONTEND_PORT`/`CV_PORT` from `.env`.

### [x] P2.2 Document `IMAGE_TAG` pinning and fork/GHCR visibility
- **File:** `README.md` → CI/CD section.
- **Facts:** `docker-compose.prod.yml` defaults to `:latest`; CI also pushes `:${github.sha}`; forks publish packages under their owner, and GHCR packages default to **private** even for public repos → set `IMAGE_REGISTRY` and make packages public, or `docker login`.
- **Verify:** `IMAGE_TAG=<sha> docker compose ... pull` pulls the pinned tag; docs match.
- **Status (2026-12-14):** README CI/CD section documents `IMAGE_TAG=latest` default, CI's `:${github.sha}` tags, fork GHCR private-by-default behavior, `IMAGE_REGISTRY` override, and `docker login` alternative. `IMAGE_TAG=abc123def456 IMAGE_REGISTRY=ghcr.io/example-owner docker compose ... config` rendered all four images with the pinned tag and owner. No actual pinned pull was run (no verified published SHA recorded).

### [x] P2.3 Consider pinning floating base images
- **Files:** `docker-compose.yml`, image tags.
- **Why:** `mcr.microsoft.com/mssql/server:2022-latest`, `eclipse-mosquitto:2`, and app `:latest` can move under the team. A future SQL image update can break the healthcheck path or `sqlcmd` behavior.
- **Action:** document current working tags; pin digests for demo/handoff if practical. Do not guess digests — record verified ones only.
- **Status (2026-12-14):** README CI/CD section documents the floating `mssql:2022-latest`, `eclipse-mosquitto:2`, and app `:latest` tags and recommends pinning verified digests for handoff. No digests were invented or recorded.

### [ ] P2.4 Add bootstrap script (optional)
- **File:** new `scripts/bootstrap.ps1`.
- **Action:** start Docker Desktop check → copy `.env` → pull → up → wait for health → print URLs and next steps (register, restart for admin). Do not hardcode secrets.
- **Verify:** run on a clean clone with an empty volume.

### [ ] P2.5 Add `TEAMMATE_TROUBLESHOOTING.md` (optional)
- **File:** new root doc (or keep all in README).
- **Action:** collect P1.3/P1.5 content if README grows too long.

---

## Verified Ground Truth (do not re-litigate without new evidence)

- **Repo:** `https://github.com/OmarTebo/campusx-prototype`, branch `main`, public.
- **Images (public GHCR, no login):** `ghcr.io/omartebo/campusx-{frontend,backend,cv-headcounter,mqtt-bridge}:latest`.
- **Local test clone:** `D:\school\GRAD_PROJECT\cicd_test` (this audit's machine-specific clone; Compose project `cicd_test`).
- **Services/ports:** frontend `80`, backend `3000` (dev only), mssql `1433`, mqtt `1883`, cv-headcounter `5000`; mssql-init one-shot; mqtt-bridge internal.
- **Seeds after init:** `Rooms=2` (`lab-01`, `lab-03`), `Nodes=2` (`node-lab-01`, `node-lab-03`), `Devices=2` (`people-counter-lab-01`, `esp32-lab-03`), `Metrics=10`, `AlertRules=2`.
- **`esp32-lab-01` does NOT exist** — do not use the `fake-esp32.js` default `DEVICE_ID` without provisioning or overriding.
- **`03-dashboard-accounts.sql`** creates a filtered unique index; `sqlcmd` needs `-I`.
- **`mssql` healthcheck** must use `127.0.0.1`, not `localhost` (on this host `localhost` → `::1` → timeout).
- **First account role:** promoted to `admin` **immediately** at registration when no admin exists (`registerHandler` calls idempotent `ensureAdminAccount`); startup also promotes. Verified in an isolated empty probe DB.
- **Auth:** protected `/api/v1/*` accept session cookie or `X-API-Key`; `/api/v1/stream` also accepts `?apiKey=`/`?api_key=` (EventSource); `GET /commands` works with API key but `POST /commands` requires a signed-in user (`requestedBy`); `/auth/admin/*` requires an admin session. **Never** claim API keys are rejected on SSE — that earlier claim was a PowerShell `Start-Process` quoting artifact.
- **Telemetry types:** `motion`/`fan_state` are boolean; `-127` temperature is skipped; unregistered metrics are skipped per-reading.
- **CV:** `CV_SOURCE=push` → `/json` empty until `POST /ingest` or ESP-CAM; webcam `CV_SOURCE=0` is unsupported on Windows Docker Desktop without WSL passthrough.
- **SSE events observed:** `ready`, `telemetry`, `device.status`, `command`, `device.state`.
- **Command flow verified:** `fake-actuator.js` + `POST /commands set_state=on` → `completed`, `Device_States.relay_state=on`.
- **CI gap (fixed, pushed, and verified 2026-12-14):** original `ci.yml` ran only `npm ci`, `npm run check:syntax`, and compose `config --quiet`, so P0.1/P0.2 passed CI. `stack-integration` now boots SQL/`mssql-init`/backend, asserts `mssql-init` exit `0`, and probes `/api/v1/health`. GitHub Actions run [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304) passed all jobs, including the four-image publish.
- **PowerShell trap:** `docker compose` stderr can produce a red `NativeCommandError` / exit `1` even when the operation succeeded.
- **Official smoke (verified 2026-12-14):** `node scripts/smoke.js` inside backend → 11/11 PASS.

---

## Evidence Log

| Date | Check | Result |
|---|---|---|
| 2026-12-14 | Mode A pull + up | 4 GHCR images pulled; stack up |
| 2026-12-14 | `mssql-init` after P0.1/P0.2 | exit `0`; `01..07` applied |
| 2026-12-14 | `GET /api/v1/health` | `ok`, DB connected, MQTT connected |
| 2026-12-14 | MQTT injection | 7 board3 metrics + `people_count`; 14 SQL rows |
| 2026-12-14 | Fault isolation | valid humidity saved; `-127` + unknown metric skipped |
| 2026-12-14 | Alert engine | critical temperature alert fired |
| 2026-12-14 | SSE | `telemetry`, `command`, `device.state` observed |
| 2026-12-14 | CV `/ingest` | 159 KB frame → 2.25 s inference → bridge published `people_count=0` → SQL row #17 |
| 2026-12-14 | Command round-trip | `set_state=on` → `completed`; `relay_state=on` |
| 2026-12-14 | `scripts/smoke.js` | 11/11 PASS |
| 2026-12-14 | Compose validation | base + dev + prod `config --quiet` exit `0` |
| 2026-12-14 | First-account promotion | isolated `CampusX_AuthProbe` DB (0 accounts): register → HTTP 201 `role:"admin"`; SQL `admin`; probe cleaned up |
| 2026-12-14 | Auth matrix | SSE API-key header and `?apiKey=` → `event: ready`; `GET /commands` API key → 200; API-key `POST /commands` → 401 `AUTH_REQUIRED` |
| 2026-12-14 | `verify-stack.ps1` | live: 7 PASS exit 0; CV stopped: CV FAIL exit 1; restored: all PASS |
| 2026-12-14 | Port override | `FRONTEND_PORT=8080` → `docker port` `8080`, health HTTP 200; restored `:80` health 200 |
| 2026-12-14 | Demo injection recheck | compose-exec `fake-esp32.js` 4 scenarios exit 0; raw MQTT stdin publish persisted (`manual-readme-001`, id 26) |
| 2026-12-14 | Publication | `main` → `0f4591a166f4422add92efe311721e26dd405b83`; annotated tag object `1897f4ea5f4dbcc1916216574021f23f6449fb65` peels to the commit; pushed atomically |
| 2026-12-14 | Post-push fresh clone | clone of tag: `REVIEW.md`/`CLAUDE.md`/verifier/ledger present; `127.0.0.1` + both `-I` present; base/dev/prod `config --quiet` exit `0`; `.env` not tracked |
| 2026-12-14 | GitHub Actions [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304) | **success**; `backend-check` 16 s; `stack-integration` 1 m 7 s; `docker-publish` 4/4; only Node 20 action-deprecation annotations |
| 2026-12-14 | GHCR publish verification | `:0f4591a...` manifests exist for backend/frontend/cv-headcounter/mqtt-bridge; each `:latest` digest equals its `:<sha>` digest |
| 2026-12-14 | Final checks after edits | host `node --check` OK; container `syntax-check.js` OK; `smoke.js` 11/11 PASS; `verify-stack.ps1` all PASS |
