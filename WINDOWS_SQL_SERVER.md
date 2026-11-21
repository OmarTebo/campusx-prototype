# Windows SQL Server Setup for CampusX (Option C)

This document covers setting up SQL Server Express on your Windows PC so the
RPi5 (and Windows Docker) backend can connect to it remotely over TCP:1433.

## Why Option C?

- SQL Server Docker images are **x86_64 only** — they will NOT run on RPi5 ARM64.
- Running SQL Server on your Windows PC avoids porting the backend to PostgreSQL
  (which would require rewriting ~40–60% of the data access layer).
- The backend uses `tedious` driver with SQL Authentication — zero code changes
  needed, just point `SQL_SERVER` at the Windows PC's IP.

---

## Step 1: Enable TCP/IP in SQL Server Express

1. Open **SQL Server Configuration Manager** on Windows
2. Navigate to: **SQL Server Network Configuration** → **Protocols for SQLEXPRESS**
3. Right-click **TCP/IP** → **Enable**
4. Right-click **TCP/IP** → **Properties** → **IP Addresses** tab
5. Scroll to **IPAll** section:
   - Clear **TCP Dynamic Ports** (delete `0`, leave blank)
   - Set **TCP Port** = `1433`
6. Restart the SQL Server service (SQL Server (`SQLEXPRESS`))

---

## Step 2: Enable Mixed Mode Authentication

The backend uses `SQL_TRUSTED_CONNECTION=false` with `sa`/`SQL_PASSWORD`.

1. Open **SQL Server Management Studio (SSMS)**
2. Right-click server instance → **Properties** → **Security**
3. Select **SQL Server and Windows Authentication mode**
4. Click **OK**, restart the SQL Server service

---

## Step 3: Create the `sa` Login and Password

If `sa` is disabled or you don't know the password:

1. In SSMS, go to **Security** → **Logins**
2. Right-click `sa` → **Properties**
3. Set a strong password (this becomes `SA_PASSWORD` in your compose env)
4. Under **Status**, ensure **Login enabled** = checked
5. Under **Server Roles**, ensure `sa` has `sysadmin` (or at minimum: `dbcreator`, `public`)

---

## Step 4: Create the `CampusX` Database

Run `sqlserver-init/01-create-database.sql` in SSMS (or via `sqlcmd`):

```powershell
# Using sqlcmd
sqlcmd -S localhost\SQLEXPRESS -U sa -P "<your-password>" -i sqlserver-init\01-create-database.sql
```

Or open the file in SSMS and execute. The script:
- Creates the `CampusX` database
- Creates all tables (`Rooms`, `Nodes`, `Devices`, `Metrics`, `Telemetry`, etc.)
- Seeds `dbo.Metrics` with `people_count` and other metric codes

> **Important:** The `02-seed-people-counter.sql` script seeds the `people-counter-lab-01`
> device that the MQTT bridge expects. Run it after the base schema:
> ```powershell
> sqlcmd -S localhost\SQLEXPRESS -U sa -P "<your-password>" -d CampusX -i sqlserver-init\02-seed-people-counter.sql
> ```

---

## Step 5: Open Windows Firewall Port 1433

Already done on your machine:

```powershell
# Run as Administrator
New-NetFirewallRule -DisplayName "SQL Server TCP 1433" -Direction Inbound -Protocol TCP -LocalPort 1433 -Action Allow
```

Verify:
```powershell
Get-NetFirewallRule -DisplayName "SQL Server TCP 1433"
```

---

## Step 6: Get Your Windows PC's LAN IP

```powershell
ipconfig | findstr IPv4
```

Use the address on your LAN subnet (not Docker/Hyper-V virtual adapters). From your
output: **`192.168.100.115`** is the correct LAN address.

The RPi5 and Windows Docker backend will connect to `192.168.100.115:1433`.

---

## Step 7: Environment Variables

On **Windows Docker** (`docker-compose.yml`):
```yaml
- SQL_SERVER=192.168.100.115,1433
- SQL_USERNAME=sa
- SQL_PASSWORD=${SA_PASSWORD}   # set $env:SA_PASSWORD before running compose
```

On **RPi5** (`docker-compose.yml` on the Pi):
```yaml
- SQL_SERVER=192.168.100.115,1433
- SQL_USERNAME=sa
- SQL_PASSWORD=${SA_PASSWORD}
```

---

## Step 8: Verify Connectivity

From any machine on the same LAN, test TCP:1433 reachability:

```powershell
# From Windows PowerShell
Test-NetConnection -ComputerName 192.168.100.115 -Port 1433

# From Linux/RPi5
nc -zv 192.168.100.115 1433
```

If the connection fails:
- Confirm SQL Server is running
- Confirm TCP/IP is enabled and listening on 1433
- Confirm Windows Firewall allows inbound 1433
- Confirm `sa` login works with the password you set

---

## Network Topology

```
┌─────────────────┐      TCP:1433        ┌──────────────────┐
│   RPi5 (ARM64)  │─────────────────────▶│  Windows PC      │
│   Docker        │      SQL Server      │  192.168.100.115 │
│   (backend,     │◀─────────────────────│  SQL Server      │
│    mqtt, cv,    │     responses        │  Express         │
│    bridge,      │                      │  (DB host only)  │
│    frontend)    │                      │                  │
└─────────────────┘                      └──────────────────┘
```

The RPi5 backend container connects outbound to Windows:1433. No inbound ports
need to be opened on the RPi5 for SQL Server.

---

## Troubleshooting

| Symptom | Likely Cause | Fix |
|---------|-------------|-----|
| `Connection refused` on 1433 | SQL Server not listening on TCP | Enable TCP/IP in Config Manager, set static port 1433, restart service |
| `Login failed for user 'sa'` | Wrong password or `sa` disabled | Reset `sa` password, enable login, restart service |
| `TCP Provider: No connection could be made` | Firewall blocking | Add inbound rule for port 1433, verify PC IP is correct |
| `A network-related or instance-specific error` | Using named instance syntax wrong | Use `IP,1433` format (not `IP\SQLEXPRESS`) when using static port |
