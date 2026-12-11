# =====================================================================
#  pixpill one-click flash script
#  Target  : PY32F030x8 (Cortex-M0+) via DAPLink (CMSIS-DAP v2, SWD)
#  OpenOCD : project-local Puya build, tools\openocd-0.12.0
#  Command source : verified successfully on 2026-10-07
#                   (Programming Finished / Verified OK / exit 0)
#
#  Usage:
#    powershell -NoProfile -ExecutionPolicy Bypass -File E:\pixpill\software\.vscode\flash.ps1
#    Optional: -Build  -> run "cmake --build build" before flashing
#                        (default off: flash the existing build\pixpill.hex)
# =====================================================================
param(
    [switch]$Build
)

$ErrorActionPreference = "Continue"

$projectRoot    = Split-Path -Parent $PSScriptRoot
$openocdExe     = Join-Path $projectRoot "tools\openocd-0.12.0\bin\openocd.exe"
$openocdScripts = Join-Path $projectRoot "tools\openocd-0.12.0\scripts"
$hexPath        = Join-Path $projectRoot "build\pixpill.hex"

if (-not (Test-Path $openocdExe)) {
    Write-Host "[flash] ERROR: OpenOCD not found: $openocdExe" -ForegroundColor Red
    exit 1
}

if ($Build) {
    Write-Host "[flash] building firmware (cmake --build build) ..." -ForegroundColor Cyan
    cmake --build (Join-Path $projectRoot "build")
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[flash] ERROR: build failed, flashing aborted" -ForegroundColor Red
        exit 1
    }
}

if (-not (Test-Path $hexPath)) {
    Write-Host "[flash] ERROR: firmware not found: $hexPath (build first, or use -Build)" -ForegroundColor Red
    exit 1
}

Write-Host "[flash] flashing $hexPath via DAPLink ..." -ForegroundColor Cyan
& $openocdExe `
    -s $openocdScripts `
    -f interface/cmsis-dap.cfg `
    -f target/py32f030.cfg `
    -c "adapter speed 1000" `
    -c "program $($hexPath.Replace('\', '/')) verify reset exit"

if ($LASTEXITCODE -eq 0) {
    Write-Host "[flash] OK: Verified, target reset" -ForegroundColor Green
} else {
    Write-Host "[flash] FAILED (exit $LASTEXITCODE): check DAPLink USB connection / target power" -ForegroundColor Red
}
exit $LASTEXITCODE
