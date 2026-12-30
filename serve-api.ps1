$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    python -m uvicorn api:app --host 127.0.0.1 --port 8000 --workers 1 --no-access-log
} finally {
    Pop-Location
}
