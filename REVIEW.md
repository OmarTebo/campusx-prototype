# Fresh-Pull Hardening — Change Review Dossier

**Review date:** 2026-12-14
**Base commit:** `3dca3ca` (`fix(backend): normalize provisioning constraint errors and verify Stage 3.2`)
**Branch:** `main` (published 2026-12-14; owner-authorized direct push)
**Identification tag:** `fresh-pull-hardening-2026-12-14` (annotated; pushed to `origin`)
**CI run:** [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304) — **success** (2026-12-14)
**Purpose:** Give a reviewer one place to understand every change, why it exists, what was verified, and what remains unproven.
**Companion ledger:** `.opencode/FRESH_PULL_TODO.md` (task IDs P0.x / P1.x / P2.x referenced below).

> This file is a review artifact. It can be removed after the PR is merged; runtime behavior does not depend on it.

---

## 1. Executive Summary

A fresh clone followed the documented **Mode A** path (public GHCR images, no local builds) but could not come up:

1. `mssql` healthcheck used `sqlcmd -S localhost`, which resolved to `::1` and timed out → the container never became `healthy`.
2. `mssql-init` ran `sqlcmd` without `-I` → `03-dashboard-accounts.sql` failed on its filtered unique index with `Msg 1934`.
3. CI only ran syntax checks and `docker compose config --quiet`, so both defects passed CI.
4. The README promised immediate first-account admin promotion, but `registerHandler` created a `user`; promotion only happened at backend restart.

This change set fixes all four, adds a local verifier and a CI boot job that would have caught them, and corrects the onboarding/auth documentation that a fresh agent or teammate would otherwise trust.

**No runtime feature was removed. No image is rebuilt locally. No secret is introduced or exposed.**

---

## 2. Change Inventory

### Tracked files (`git diff --numstat`)

| File | +/- | Category | Review priority |
|---|---|---|---|
| `docker-compose.yml` | +7 / −7 | P0 boot fixes + host-port parameters | **High** |
| `.github/workflows/ci.yml` | +64 / −1 | P0 CI integration gate | **High** |
| `CampusX_Backend_v2/src/middleware/dashboardAuth.js` | +4 / −0 | P1 first-account admin behavior | **High** |
| `CampusX_Backend_v2/src/docs/contract.js` | +2 / −2 | Auth contract wording | Medium |
| `docker-compose.dev.yml` | +1 / −1 | `BACKEND_PORT` parameter | Low |
| `.env.example` | +7 / −0 | Port variables | Low |
| `README.md` | +179 / −19 | Fresh-pull onboarding corrections | Medium |
| `.opencode/CONTEXT.MD` | +15 / −2 | Project truth sync | Low |
| `.opencode/MASTER_TODO.md` | +10 / −0 | Milestone/evidence tracker | Low |
| `AGENTS.md` | +1 / −1 | Portable PlatformIO path | Low |

Tracked total: **290 insertions, 33 deletions**.

### New files (untracked)

| File | Lines | Purpose |
|---|---:|---|
| `.opencode/FRESH_PULL_TODO.md` | 223 | Anti-hallucination ledger: P0/P1/P2 tasks, verified ground truth, evidence log |
| `scripts/verify-stack.ps1` | 190 | Local Mode A verifier with PASS/FAIL and diagnostics |
| `CLAUDE.md` | 36 | Boot-order pointer for agents that do not auto-load `AGENTS.md` |
| `REVIEW.md` | this file | Review dossier |

### Deliberately unchanged

- **No firmware files** (`espcam-firmware/`, `CampusX-Firmware/`).
- **No `headcount/Dockerfile` or CV source** — the CV image remains CI-built.
- **No `.env`** — it is gitignored (verified: `.gitignore:47:.env`).
- **No PR** — the owner authorized a direct push to `main` under tag `fresh-pull-hardening-2026-12-14`.

---

## 3. Detailed Changes

### P0-A — `mssql` healthcheck uses IPv4 loopback

**File:** `docker-compose.yml` → `services.mssql.healthcheck.test`

```diff
- /opt/mssql-tools18/bin/sqlcmd -S localhost ...
+ /opt/mssql-tools18/bin/sqlcmd -S 127.0.0.1 ...
```

**Observed failure:** On this Docker Desktop host, `localhost` inside the SQL Server container resolved to `::1` first; the ODBC connection timed out. The healthcheck never passed, so `mssql-init` never started because of `depends_on.condition: service_healthy`.

**Evidence:**

- `sqlcmd -S localhost` inside the container: timeout.
- `sqlcmd -S 127.0.0.1`: returns `1`.
- After the edit: `docker compose ps` shows `mssql ... (healthy)` and the stack proceeds.

**Risk:** Low. `127.0.0.1` is the same listener, just an explicit IPv4 address.

---

### P0-B — `mssql-init` enables `QUOTED_IDENTIFIER`

**File:** `docker-compose.yml` → `services.mssql-init.command`

```diff
- $$SQLCMD -b    -S mssql ...
+ $$SQLCMD -b -I -S mssql ...
```

Applied to both the `01-create-database.sql` call and the `02..07` loop.

**Observed failure:** `sqlserver-init/03-dashboard-accounts.sql` creates:

```sql
CREATE UNIQUE INDEX UX_DashboardAccounts_Email
  ON dbo.DashboardAccounts (Email)
  WHERE Email IS NOT NULL;
```

`sqlcmd` defaults to `QUOTED_IDENTIFIER OFF`; SQL Server rejects a filtered index with `Msg 1934`, `mssql-init` exits `1`, and the backend has no schema.

**Evidence:**

- Before: `mssql-init` exited `1` on `Msg 1934`.
- After: `mssql-init` exited `0`; logs end with `[mssql-init] Database initialization complete.`
- Seeds applied: `Rooms=2`, `Nodes=2`, `Devices=2`, `Metrics=10`, `AlertRules=2`.
- Ad-hoc DML on `dbo.DashboardAccounts` also needs `-I` (observed on `DELETE`), documented in the README.

**Risk:** Low. `-I` only turns on standard quoting; all init scripts were re-run successfully.

---

### P0-C — CI now boots SQL and asserts `mssql-init`

**File:** `.github/workflows/ci.yml` → new `stack-integration` job

The job:

1. checks out the repository and copies `.env.example` to `.env`;
2. runs `docker compose -f docker-compose.yml up -d --build backend`;
3. asserts `mssql-init` state is `exited` with exit code `0`;
4. probes `/api/v1/health` from inside the backend container, retrying up to 30 times at 2 s intervals, and requires `status=ok`, `database=connected`, `mqtt=connected`;
5. dumps `ps -a` and the last 200 log lines on failure;
6. always tears down with `down -v`.

`docker-publish` now needs `[backend-check, stack-integration]`, so a broken SQL init blocks publishing. PRs still never publish.

**Why this shape:** It builds only the lightweight Node backend. It does **not** pull or build `cv-headcounter`, preserving the bandwidth rule.

**Evidence:**

- `python yaml.safe_load` parses the workflow; jobs are `backend-check`, `stack-integration`, `docker-publish`.
- `docker-publish` needs both jobs.
- The exact Node health probe was executed inside the live backend container and passed.
- Base/dev/prod compose configs all exit `0`.

**Run status:** the push to `main` triggers the workflow; check the Actions run and the Evidence Log in `.opencode/FRESH_PULL_TODO.md` for the latest observed result. See §6.

---

### P1-A — First registered account becomes `admin` immediately

**File:** `CampusX_Backend_v2/src/middleware/dashboardAuth.js` → `registerHandler`

```js
// Promote the first account immediately. ensureAdminAccount() is idempotent:
// it returns early when an admin already exists, and honours explicit
// DASHBOARD_ADMIN_USERNAME / DASHBOARD_ADMIN_EMAIL when configured.
await ensureAdminAccount(pool);
await loadAccounts(pool);
```

**Problem:** The README and `contract.js` said the first account automatically receives `admin`. In reality `registerHandler` inserted `user`; `ensureAdminAccount()` ran only at backend startup. A teammate registering on a fresh stack saw a non-admin session until a restart.

**Why this is safe:**

- `ensureAdminAccount()` first checks for an existing admin and returns early if one exists.
- When `DASHBOARD_ADMIN_USERNAME` / `DASHBOARD_ADMIN_EMAIL` are configured, it promotes only the matching account (both must match the same account when both are set) and never falls back to “first account”.
- The function is idempotent; calling it during registration and at startup is harmless.
- The session is issued after `loadAccounts(pool)`, so the returned `role` is the promoted value.

**Evidence:**

- Isolated probe database `CampusX_AuthProbe` with **0** accounts and a disposable backend container running the modified module.
- `POST /auth/register` → HTTP `201`, response `role:"admin"`.
- SQL: `first.admin.probe@campusx.test | admin`.
- Probe container removed, probe database dropped.
- Live accounts untouched: `servoskull.test@campusx.test | admin`, `omartebo@gmail.com | user`.

**Behavioral change to note in review:** a fresh deployment with `DASHBOARD_REGISTRATION_ENABLED=true` now gives the first registrant admin immediately instead of after a restart. This matches the documented intent, but it also means the first person to reach a fresh public deployment claims admin. That is the pre-existing security model; see §8.

**Residual risk:** concurrent first registrations could both observe “no admin” and promote different rows (the check and update are not in one transaction). The window is small and registration is normally a single onboarding action. A stricter fix would use an application lock or a single conditional `UPDATE`; not done here to keep the change minimal.

---

### P1-B — Auth contract corrected

**File:** `CampusX_Backend_v2/src/docs/contract.js`

- `authentication.sse`: now states that SSE accepts the session cookie **or** `X-API-Key`, and that `EventSource` may use `?apiKey=` / `?api_key=` on that route only.
- `/api/v1/commands`: now declares `session for POST (requestedBy); session or X-API-Key for GET`.

**Why:** The previous SSE string implied API-key access was limited/ambiguous, and the commands entry said `session` for both verbs. Both were verified live:

| Request | Result |
|---|---|
| `curl.exe -s -N --max-time 3 -H "X-API-Key: $API_KEY" /api/v1/stream` | `event: ready` |
| `curl.exe -s -N --max-time 3 "/api/v1/stream?apiKey=$API_KEY"` | `event: ready` |
| `curl.exe -H "X-API-Key: $API_KEY" /api/v1/commands` | HTTP `200` |
| `POST /api/v1/commands` with API key only | HTTP `401 AUTH_REQUIRED` — “A signed-in CampusX user is required to send commands” |
| `/auth/admin/*` with API key only | rejected (API-key principal has no dashboard role) |

**Correction of an earlier audit error:** an initial claim that SSE rejected `X-API-Key` was caused by PowerShell `Start-Process -ArgumentList` not quoting the header value. Direct `curl.exe` and a fully quoted argument string both work. The ledger records the trap so it is not repeated.

---

### P1-C — Host ports are overridable

**Files:** `docker-compose.yml`, `docker-compose.dev.yml`, `.env.example`

| Variable | Default | Service |
|---|---:|---|
| `FRONTEND_PORT` | `80` | frontend/nginx |
| `MSSQL_PORT` | `1433` | mssql |
| `MQTT_PORT` | `1883` | mqtt |
| `CV_PORT` | `5000` | cv-headcounter |
| `BACKEND_PORT` | `3000` | backend (dev overlay only) |

Defaults preserve existing behavior. Compose reads `.env` automatically.

**Evidence:** with `FRONTEND_PORT=8080`, `docker port` showed `80/tcp -> 0.0.0.0:8080`; `GET http://localhost:8080/api/v1/health` returned HTTP `200` with `ok / connected / connected`. Restored to `:80` and rechecked HTTP `200`.

**Risk:** Low. Only the host side changes; container ports stay fixed.

---

### P1-D — README onboarding corrections

**File:** `README.md` (+179 / −19)

Added/corrected:

- Repository map name `campusx-prototype/` (matches the actual repo name), new files listed.
- Service table with host-port env overrides.
- “Verify Mode A” now uses `ps -a` (one-shot containers are hidden otherwise), `scripts/verify-stack.ps1`, `curl.exe`, and explains `ts:""` before the first CV frame.
- **Windows / PowerShell Notes:** `curl` alias trap, compose stderr noise, `Start-Process` header-quoting trap, `ps -a`, spaces in JPEG paths, Docker Desktop Linux engine.
- **Inject Demo Data:** seeded-device table, `fake-esp32.js`, relay round-trip, raw MQTT publish, typing rules, CV `/ingest`, verification calls.
- **Troubleshooting:** daemon, ports, `mssql-init`/`Msg 1934`, `503 AUTH_NOT_CONFIGURED`, `403 INVALID_ORIGIN`, first-admin, stuck commands, telemetry skips, CV push mode, volume persistence.
- **Auth matrix:** cookie vs `X-API-Key`; SSE query-key exception; `POST /commands` requires a signed-in user; admin routes require an admin session.
- **CI/CD:** `stack-integration`, `:latest` + `:${github.sha}` tags, `IMAGE_TAG` pinning, fork GHCR packages default private, `IMAGE_REGISTRY` override, floating base-image warning.

**Facts worth reviewing carefully:** `esp32-lab-01` is not seeded; `fake-esp32.js` defaults to it. `fake-actuator.js` subscribes to `smart-campus/devices/+/commands` by default and can be narrowed with `ACTUATOR_DEVICE_CODE`. The README now states both.

---

### P1-E — `scripts/verify-stack.ps1`

**New file, 190 lines.**

Checks, in order:

1. Docker daemon reachable.
2. `docker-compose.yml` present.
3. `mssql` container exists and is `healthy`.
4. `mssql-init` is `exited` with code `0`.
5. `/api/v1/health` returns `status=ok`, `database=connected`, `mqtt=connected`.
6. `/docs/contract.json` returns HTTP 200.
7. Frontend `/` returns HTTP 200.
8. CV `/json` responds; warns if `ts` is empty under push mode.

It reads `FRONTEND_PORT` and `CV_PORT` from `.env`, prints PASS/FAIL/WARN, and exits `1` on any failure. It is diagnostic, not a replacement for the CI job.

**Evidence:** live stack → 7 PASS, exit `0`. With `cv-headcounter` stopped → CV FAIL, exit `1`. After restart → all PASS.

---

### P1-F/P1-G — Agent documentation and path portability

- **`CLAUDE.md`:** boot order (`AGENTS.md` → `CONTEXT.MD` → `MASTER_TODO.md` → `FRESH_PULL_TODO.md`), no-build rules, three-file dev chain, secret guard, telemetry typing, verification commands.
- **`.opencode/FRESH_PULL_TODO.md`:** P0/P1/P2 ledger with per-task evidence and an evidence log. This is the anti-hallucination record; it explicitly preserves the SSE API-key correction.
- **`.opencode/CONTEXT.MD` / `MASTER_TODO.md`:** synchronized with the fixes, evidence, and the source-vs-live-image caveat.
- **`AGENTS.md`:** removed the hard-coded `C:\Users\Om4ri\...` PlatformIO path; `$env:USERPROFILE` is portable.
- **`.opencode` absolute paths:** marked machine-specific/example; archive remains explicitly obsolete.

---

## 4. Verification Matrix

Run on 2026-12-14 against the live Mode A stack, base commit `3dca3ca` plus these changes. Publication checks were added after the push.

| Check | Command | Result |
|---|---|---|
| Diff hygiene | `git diff --check` | exit `0` |
| Workflow parse | `python -c "yaml.safe_load(...)"` | OK; 3 jobs |
| Compose base | `docker compose -f docker-compose.yml config --quiet` | exit `0` |
| Compose dev | `... -f docker-compose.dev.yml config --quiet` | exit `0` |
| Compose prod | `... -f docker-compose.prod.yml config --quiet` | exit `0` |
| Backend syntax (host) | `node --check dashboardAuth.js` / `contract.js` | exit `0` |
| Backend syntax (image) | `docker exec ... node scripts/syntax-check.js` | OK |
| SQL init | `docker inspect ... mssql-init` | `exited`, code `0` |
| Health | `GET /api/v1/health` | `ok`, DB connected, MQTT connected |
| Contract | `GET /docs/contract.json` | 41 endpoints; corrected auth text |
| Smoke suite | `node scripts/smoke.js` in backend | **11/11 PASS** |
| Local verifier | `scripts/verify-stack.ps1` | all PASS, exit `0`; fail path tested |
| First-admin probe | isolated `CampusX_AuthProbe` DB, 0 accounts | register → `role:"admin"`; SQL `admin`; cleaned up |
| Auth matrix | SSE header/query, `GET`/`POST /commands` | matches table in P1-B |
| Port override | `FRONTEND_PORT=8080` | mapped and healthy; restored `:80` |
| Demo injection | compose-exec `fake-esp32.js`; raw MQTT publish | 4 scenarios; row persisted (`manual-readme-001`, id 26) |
| CV pipeline | `POST /ingest` JPEG | YOLO 2.25 s → bridge `people_count=0` → SQL row #17 |
| Command round-trip | `set_state=on` + `fake-actuator.js` | `completed`; `relay_state=on` |
| Secret guard | `git check-ignore -v .env` | `.gitignore:47` |
| Publication refs | `git ls-remote origin refs/heads/main refs/tags/fresh-pull-hardening-2026-12-14` | `main` `0f4591a`; peeled tag `0f4591a` |
| Fresh clone of tag | `git clone --depth 1 --branch <tag>` + compose config | files present; base/dev/prod exit `0`; `.env` untracked |
| GitHub Actions | run [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304) | **success**; backend-check 16 s; stack-integration 1 m 7 s; publish 4/4 |
| GHCR image tags | `docker buildx imagetools inspect` for `:<sha>` and `:latest` | manifests exist; each `:latest` digest equals `:<sha>` digest |

---

## 5. Source vs Running Containers (Important)

The live stack was started from the published GHCR `latest` images, **before** this change set. For verification only:

- `dashboardAuth.js` and `contract.js` were copied into the running backend and the backend was restarted.
- Source remains authoritative.
- CI run 49383119304 then rebuilt and published all four images. `ghcr.io/omartebo/campusx-{backend,frontend,cv-headcounter,mqtt-bridge}:latest` and `:<full-sha>` now have matching digests, so a fresh `pull`/`up` receives the fixed images.
- Existing containers keep the old image until recreated; the audit stack itself still uses the pre-fix image plus the hot-copied files.
- Compose changes take effect immediately for new `up`/recreate operations.
- The CV image was never rebuilt locally.

---

## 6. Not Verified / Open Items

| Item | Status | Why it matters |
|---|---|---|
| GitHub Actions run of `stack-integration` | **Passed** — run [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304), 2026-12-14 | `mssql-init` exit-0 assertion and health probe both succeeded. |
| Negative CI test (remove `-I` → job fails) | Not run on GitHub | Local evidence exists (`Msg 1934`); the red-path assertion is unproven in Actions. |
| Pinned `IMAGE_TAG=<sha>` pull | Manifest-verified, full layer pull not run | CI published `:<full-sha>` tags; `docker buildx imagetools inspect` confirms they exist and match `:latest`. |
| P2.4 `scripts/bootstrap.ps1` | Not created | Optional convenience, not required for a working fresh pull. |
| P2.5 separate troubleshooting doc | Not created | Content lives in README; splitting is optional. |
| Windows PowerShell 7 matrix | Not rerun for every command | Commands were validated on Windows PowerShell 5.1; `curl.exe` behavior is the same. |
| Concurrent first-registration race | Not tested | Small window, documented in P1-A. |

---

## 7. Risk, Rollback, and Review Order

**Overall risk:** Low for docs/CI; medium-low for compose; medium for auth behavior.

Suggested review order:

1. `docker-compose.yml` — verify both fixes and that defaults are unchanged.
2. `.github/workflows/ci.yml` — verify the job cannot silently pass, and that `docker-publish` depends on it.
3. `dashboardAuth.js` — verify `ensureAdminAccount` idempotency and explicit-admin precedence.
4. `contract.js` + README auth matrix — verify against `src/policy/accessPolicy.js` and `src/middleware/security.js`.
5. Ports + `.env.example` + README ops sections.
6. `.opencode` ledger/context/todo and `CLAUDE.md`.

**Rollback:** every change is independent.

- Compose: revert `docker-compose.yml` / `docker-compose.dev.yml`; no data migration is involved.
- CI: revert `ci.yml`; publishing returns to the previous behavior.
- Auth: revert the four-line `dashboardAuth.js` block; the startup promotion remains.
- Docs/scripts: delete or revert; no runtime impact.

**No database migration** is introduced. `03-dashboard-accounts.sql` already existed; only the client flag changed.

---

## 8. Security Review

- **No secret added to the repository.** `.env` remains untracked and ignored.
- Default development credentials in `.env.example` (`SA_PASSWORD`, `API_KEY`, `DASHBOARD_SESSION_SECRET`) are pre-existing and explicitly labelled development defaults.
- The first-account promotion is the documented behavior. On a fresh deployment with registration enabled, the first registrant becomes admin; deployers should register immediately, then set `DASHBOARD_REGISTRATION_ENABLED=false`, or preconfigure `DASHBOARD_ADMIN_USERNAME` / `DASHBOARD_ADMIN_EMAIL`.
- API keys remain a machine credential; they still cannot perform `POST /commands` or reach dashboard-role routes. This change documents that boundary; it does not broaden it.
- `contract.js` is descriptive metadata only; authorization is enforced in `src/policy/accessPolicy.js` and `src/middleware/security.js`.
- CI builds the backend from the current commit and tears down volumes; no registry credentials are used by `stack-integration`.

---

## 9. Reviewer Checklist

- [ ] `docker-compose.yml` healthcheck uses `127.0.0.1` and `mssql-init` passes `-I` in **both** invocations.
- [ ] Host-port defaults are still `80 / 1433 / 1883 / 5000 / 3000`.
- [ ] `stack-integration` fails if `mssql-init` exits non-zero or health is not fully connected.
- [ ] `docker-publish` requires `stack-integration`.
- [ ] `registerHandler` calls `ensureAdminAccount` **after** insert and **before** issuing the session.
- [ ] Explicit `DASHBOARD_ADMIN_USERNAME` / `DASHBOARD_ADMIN_EMAIL` precedence is preserved.
- [ ] README auth matrix matches `accessPolicy.js` and live behavior.
- [ ] No `.env`, keys, tokens, firmware, build artifacts, or local paths are added.
- [ ] `git diff --check` is clean.
- [ ] CI has actually run green after push (still pending).

---

## 10. Publication Record

Owner authorization received 2026-12-14: tag, push, docs included.

- **Branch:** `main`
- **Commit:** `0f4591a166f4422add92efe311721e26dd405b83` — single hardening commit containing all code, CI, documentation, ledger, verifier, and this dossier
- **Tag:** `fresh-pull-hardening-2026-12-14` (annotated; object `1897f4ea5f4dbcc1916216574021f23f6449fb65`, peeled to the commit)
- **Remote:** `https://github.com/OmarTebo/campusx-prototype.git`
- **CI run:** [49383119304](https://github.com/OmarTebo/campusx-prototype/actions/runs/49383119304) — **success**; `backend-check` 16 s, `stack-integration` 1 m 7 s, `docker-publish` 4/4.
- **Published images:** `:latest` digests equal the `:0f4591a...` digests for `campusx-backend`, `campusx-frontend`, `campusx-cv-headcounter`, and `campusx-mqtt-bridge`.
- **CI effect:** pushing `main` runs `backend-check`, `stack-integration`, and (because both pass) `docker-publish`, which rebuilds the four GHCR `:latest` images and adds `:${github.sha}` tags.

The tag identifies the reviewed change set. A later documentation follow-up commit may move `main`, but it does not move the tag.
