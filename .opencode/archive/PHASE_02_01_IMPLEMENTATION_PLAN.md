# Implementation Plan: Phase 0.2 + Phase 1.1

**Status:** DRAFT — awaiting user green light before any file edits  
**Cross-agent:** Reproducible by Claude Code Sonnet, FreeLLMAPI router, antigravity/Gemini 4 Hydrogen  
**Paths:** All under `D:\school\GRAD_PROJECT\campusx_prototype\`

---

## Phase 0.2: Encoding Fix for Corrupted Readings

### Problem
Frontend shows `آ` for temperature, `â€” ` for other metrics (mojibake).  
Encoding chain: ESP32 JSON → MQTT → Node.js `tedious` → SQL Server → Frontend

### Root Cause Hypothesis
SQL Server (Windows) defaults to UTF-16 / SQL_Latin1_General_CP1_CI_AS collation.  
`tedious` driver may return strings in Windows-1252 or UTF-16, but frontend expects UTF-8.  
Degree symbol `°` (U+00B0) misinterpreted through Windows-1252 → `آ` (Arabic letter alef with madda) is classic CP1252→UTF-8 double-encode artifact.

### Files to Inspect (read-only, no changes yet)
1. `CampusX_Backend_v2/src/db/sqlserver.js` — tedious connection config
2. `CampusX_Backend_v2/src/app.js` — Express response headers
3. `CampusX_Backend_v2/src/routes/api.js` — telemetry route handlers
4. `frontend/` HTML files — `<meta charset>` tags
5. `frontend/` JS — `fetch()` calls, JSON.parse
6. SQL Server collation: run `SELECT SERVERPROPERTY('Collation')` and `SELECT collation_name FROM sys.columns WHERE object_id = OBJECT_ID('dbo.Telemetry')`

### Implementation Steps (Phase 0.2)
1. **Backend SQL connection** — `sqlserver.js`: add `options: { encrypt: true, trustServerCertificate: true, enableArithAbort: true }` and verify charset handling. If `tedious` doesn't expose charset directly, ensure `textsize` and data conversion are handled.
2. **Backend HTTP responses** — `app.js`: set `res.setHeader('Content-Type', 'application/json; charset=utf-8')` globally or per route.
3. **Frontend HTML** — Add `<meta charset="utf-8">` to all dashboard HTML files if missing.
4. **Frontend JS** — Ensure `fetch()` uses `headers: { 'Content-Type': 'application/json' }` and `response.json()` is called (not `response.text()`).
5. **MQTT payload** — Already UTF-8 JSON per contract (PubSubClient sends raw bytes). No change needed on ESP32 side.
6. **Verification** — After fix, temperature should show `22.1°C` not `آ`; other metrics should show numeric values not `â€” `.

### Edge Cases
- SQL Server collation may be non-UTF8 at server level; individual columns may need `COLLATE` or `NVARCHAR` vs `VARCHAR` check.
- Degree symbol `°` in JSON strings must survive the full chain.

---

## Phase 1.1: Add mssql Container to docker-compose

### Problem
Windows deployment depends on external SQL Server at `192.168.100.115:1433`.  
RPi5 is ARM64 (no mssql container), but Windows host is x86_64 — container should run there.

### Files to Edit
1. `docker-compose.yml` — add `mssql` service
2. `CampusX_Backend_v2/.env` or compose environment — change `SQL_SERVER` from `192.168.100.115,1433` to `mssql:1433`

### Implementation Steps (Phase 1.1)
1. **Add mssql service** to `docker-compose.yml`:
   ```yaml
   mssql:
     image: mcr.microsoft.com/mssql/server:2022-latest
     environment:
       - ACCEPT_EULA=Y
       - SA_PASSWORD=${SA_PASSWORD}
       - MSSQL_PID=Express
     ports:
       - "1433:1433"
     volumes:
       - mssql-data:/var/opt/mssql
     healthcheck:
       test: ["CMD", "/opt/mssql-tools/bin/sqlcmd", "-S", "localhost", "-U", "sa", "-P", "${SA_PASSWORD}", "-Q", "SELECT 1"]
       interval: 10s
       timeout: 5s
       retries: 5
   ```
2. **Add volume** `mssql-data:` to top-level `volumes:` section.
3. **Update backend environment** — change `SQL_SERVER` from `192.168.100.115,1433` to `mssql:1433`.
4. **Update backend depends_on** — add `mssql` to backend's `depends_on` with `condition: service_healthy`.
5. **Update sqlserver-init mount** — already mounts `./sqlserver-init` to `/docker-entrypoint-initdb.d`, which mssql image honors automatically on first startup.
6. **RPi5 note** — ARM64 cannot run this image. Compose should have conditional or comment noting Windows-only.

### Edge Cases
- `SA_PASSWORD` must be set in environment before `docker compose up`.
- First startup initializes databases from `/docker-entrypoint-initdb.d/*.sql` automatically.
- Existing external SQL Server at `192.168.100.115` can remain as fallback; compose should support env var toggle.

---

## Summary: Phase 0.2

| Item | Detail |
|------|--------|
| Goal | Fix mojibake (`آ`, `â€” `) in frontend readings |
| Root cause | Encoding mismatch: SQL Server UTF-16/CP1252 → frontend UTF-8 |
| Key files | `src/db/sqlserver.js`, `src/app.js`, `frontend/*.html`, `frontend/*.js` |
| Fix | Force UTF-8 at SQL connection, HTTP response headers, frontend meta/fetch |
| Verification | Temperature shows `22.1°C`, metrics show numbers not replacement chars |
| Risk | SQL Server collation may require column-level `COLLATE` or `NVARCHAR` changes |

---

## Summary: Phase 1.1

| Item | Detail |
|------|--------|
| Goal | Add `mssql` container to docker-compose for Windows deployment |
| Root cause | No DB container; depends on external `192.168.100.115:1433` |
| Key files | `docker-compose.yml`, `CampusX_Backend_v2/.env` |
| Fix | Add `mcr.microsoft.com/mssql/server:2022-latest` service, point `SQL_SERVER` to `mssql:1433`, add volume + healthcheck |
| Verification | `docker compose up -d` starts mssql, backend connects via service name, seed scripts run on init |
| Risk | RPi5 ARM64 cannot run mssql image — Windows-only; `SA_PASSWORD` env required |

---

## Green Light Required

No file edits will be made until you confirm: **proceed with Phase 0.2 and Phase 1.1 implementation.**
