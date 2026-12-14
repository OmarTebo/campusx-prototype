# CampusX fresh-pull verification (Windows PowerShell 5.1+ / PowerShell 7+).
#
# Checks the running Mode A stack end-to-end:
#   1. Docker daemon reachable
#   2. mssql container healthy
#   3. mssql-init one-shot exited 0
#   4. backend health: status/database/mqtt
#   5. backend docs contract served
#   6. frontend served by nginx
#   7. cv-headcounter /json reachable
#
# Usage (from anywhere):
#   powershell -ExecutionPolicy Bypass -File scripts/verify-stack.ps1
#
# Exit code: 0 = all checks passed, 1 = at least one check failed.

$ErrorActionPreference = 'Continue'
$RepoRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $RepoRoot

$script:Failures = 0
function Write-Pass([string]$Message) {
  Write-Host "PASS  $Message" -ForegroundColor Green
}
function Write-Fail([string]$Message, [string]$Detail) {
  Write-Host "FAIL  $Message" -ForegroundColor Red
  if ($Detail) { Write-Host "      $Detail" -ForegroundColor DarkGray }
  $script:Failures++
}
function Write-Warn([string]$Message) {
  Write-Host "WARN  $Message" -ForegroundColor Yellow
}

function Read-DotEnv([string]$Path) {
  $map = @{}
  if (-not (Test-Path -LiteralPath $Path)) { return $map }
  foreach ($line in Get-Content -LiteralPath $Path) {
    $trimmed = $line.Trim()
    if ($trimmed.Length -eq 0 -or $trimmed.StartsWith('#')) { continue }
    $separator = $trimmed.IndexOf('=')
    if ($separator -lt 1) { continue }
    $key = $trimmed.Substring(0, $separator).Trim()
    $value = $trimmed.Substring($separator + 1).Trim()
    if ($value.Length -ge 2) {
      $first = $value.Substring(0, 1)
      $last = $value.Substring($value.Length - 1, 1)
      if (($first -eq '"' -and $last -eq '"') -or ($first -eq "'" -and $last -eq "'")) {
        $value = $value.Substring(1, $value.Length - 2)
      }
    }
    $map[$key] = $value
  }
  return $map
}

function Get-PortValue([hashtable]$Config, [string]$Name, [int]$Default) {
  if ($Config.ContainsKey($Name)) {
    $parsed = 0
    if ([int]::TryParse([string]$Config[$Name], [ref]$parsed) -and $parsed -gt 0) { return $parsed }
  }
  return $Default
}

$envPath = Join-Path $RepoRoot '.env'
if (-not (Test-Path -LiteralPath $envPath)) {
  Write-Fail '.env exists' "Create it first: Copy-Item .env.example .env"
  Write-Host ''
  Write-Host "Verification aborted: $($script:Failures) failure(s)." -ForegroundColor Red
  exit 1
}

$config = Read-DotEnv $envPath
$frontendPort = Get-PortValue $config 'FRONTEND_PORT' 80
$cvPort = Get-PortValue $config 'CV_PORT' 5000

$compose = @('compose', '-f', 'docker-compose.yml', '-f', 'docker-compose.prod.yml')

# 1. Docker daemon -----------------------------------------------------------
& docker info 2>$null | Out-Null
if ($LASTEXITCODE -ne 0) {
  Write-Fail 'Docker daemon reachable' 'Start Docker Desktop and wait for the Linux engine, then retry.'
  Write-Host ''
  Write-Host "Verification aborted: $($script:Failures) failure(s)." -ForegroundColor Red
  exit 1
}
Write-Pass 'Docker daemon reachable'

# 2. Compose files -----------------------------------------------------------
if (-not (Test-Path -LiteralPath (Join-Path $RepoRoot 'docker-compose.yml'))) {
  Write-Fail 'docker-compose.yml present' "Run this script from a CampusX clone (resolved root: $RepoRoot)."
  Write-Host ''
  Write-Host "Verification aborted: $($script:Failures) failure(s)." -ForegroundColor Red
  exit 1
}

# 3. mssql healthy -----------------------------------------------------------
$mssqlId = (& docker @compose ps -aq mssql 2>$null | Select-Object -First 1)
if (-not $mssqlId) {
  Write-Fail 'mssql container exists' 'Start the stack: docker compose -f docker-compose.yml -f docker-compose.prod.yml up -d'
} else {
  $mssqlState = (& docker inspect $mssqlId | ConvertFrom-Json)[0].State
  if ($mssqlState.Health -and $mssqlState.Health.Status -eq 'healthy') {
    Write-Pass 'mssql container healthy'
  } else {
    $status = if ($mssqlState.Health) { $mssqlState.Health.Status } else { 'no healthcheck' }
    Write-Fail 'mssql container healthy' "state=$($mssqlState.Status), health=$status. Inspect: docker logs $mssqlId"
  }
}

# 4. mssql-init exited 0 -----------------------------------------------------
$initId = (& docker @compose ps -aq mssql-init 2>$null | Select-Object -First 1)
if (-not $initId) {
  Write-Fail 'mssql-init completed' 'No mssql-init container found. Start the stack, then inspect: docker compose -f docker-compose.yml -f docker-compose.prod.yml logs mssql-init'
} else {
  $initState = (& docker inspect $initId | ConvertFrom-Json)[0].State
  if ($initState.Status -eq 'exited' -and [int]$initState.ExitCode -eq 0) {
    Write-Pass 'mssql-init exited 0 (schema + seeds applied)'
  } else {
    Write-Fail 'mssql-init exited 0' "status=$($initState.Status), exitCode=$($initState.ExitCode). Inspect: docker compose -f docker-compose.yml -f docker-compose.prod.yml logs mssql-init"
  }
}

# 5. Backend health ----------------------------------------------------------
$healthUrl = "http://localhost:$frontendPort/api/v1/health"
try {
  $health = Invoke-RestMethod -Uri $healthUrl -TimeoutSec 15
  if ($health.status -eq 'ok' -and $health.database -eq 'connected' -and $health.mqtt -eq 'connected') {
    Write-Pass "backend health ($healthUrl): status/database/mqtt all healthy"
  } else {
    Write-Fail 'backend health reports ok/connected' ($health | ConvertTo-Json -Compress -Depth 6)
  }
  if ($health.checks -and $health.checks.auth -and $health.checks.auth.configured -ne $true) {
    Write-Warn "Dashboard auth is not configured yet; open http://localhost:$frontendPort/register.html and create the first account."
  }
} catch {
  Write-Fail "backend health ($healthUrl)" $_.Exception.Message
}

# 6. Docs contract -----------------------------------------------------------
$contractUrl = "http://localhost:$frontendPort/docs/contract.json"
try {
  $contractResponse = Invoke-WebRequest -UseBasicParsing -Uri $contractUrl -TimeoutSec 15
  if ($contractResponse.StatusCode -eq 200) {
    Write-Pass "docs contract served ($contractUrl, HTTP 200)"
  } else {
    Write-Fail "docs contract ($contractUrl)" "HTTP $($contractResponse.StatusCode)"
  }
} catch {
  Write-Fail "docs contract ($contractUrl)" $_.Exception.Message
}

# 7. Frontend ----------------------------------------------------------------
$frontendUrl = "http://localhost:$frontendPort/"
try {
  $frontendResponse = Invoke-WebRequest -UseBasicParsing -Uri $frontendUrl -TimeoutSec 15
  if ($frontendResponse.StatusCode -eq 200) {
    Write-Pass "frontend served ($frontendUrl, HTTP 200)"
  } else {
    Write-Fail "frontend ($frontendUrl)" "HTTP $($frontendResponse.StatusCode)"
  }
} catch {
  Write-Fail "frontend ($frontendUrl)" $_.Exception.Message
}

# 8. CV service --------------------------------------------------------------
$cvUrl = "http://localhost:$cvPort/json"
try {
  $cv = Invoke-RestMethod -Uri $cvUrl -TimeoutSec 20
  if ($null -ne $cv) {
    Write-Pass "cv-headcounter responding ($cvUrl)"
    if ($cv.ts -eq '' -or $null -eq $cv.ts) {
      Write-Warn 'cv-headcounter has no frame yet (CV_SOURCE=push). POST a JPEG to /ingest or connect the ESP-CAM.'
    }
  } else {
    Write-Fail "cv-headcounter ($cvUrl)" 'Empty JSON response.'
  }
} catch {
  Write-Fail "cv-headcounter ($cvUrl)" $_.Exception.Message
}

Write-Host ''
if ($script:Failures -eq 0) {
  Write-Host 'All CampusX stack checks passed.' -ForegroundColor Green
  Write-Host "UI: http://localhost:$frontendPort   API docs: http://localhost:$frontendPort/docs" -ForegroundColor DarkGray
  exit 0
}
Write-Host "Verification failed: $($script:Failures) check(s) failed." -ForegroundColor Red
Write-Host 'Diagnostics: docker compose -f docker-compose.yml -f docker-compose.prod.yml ps -a' -ForegroundColor DarkGray
Write-Host '             docker compose -f docker-compose.yml -f docker-compose.prod.yml logs mssql-init' -ForegroundColor DarkGray
exit 1
