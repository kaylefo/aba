<#
.SYNOPSIS
    Build the HPB Windows installer (dist\HPB-Setup.exe) with Inno Setup.

.DESCRIPTION
    Assumes the app is already built in Release (cmake --build --preset windows-msvc),
    which leaves build\bin\Release populated with HPB.exe + the windeployqt Qt payload +
    OpenCV / ONNX Runtime / DirectML DLLs + the models\ folder. This script:
      1. ensures windeployqt has run (re-runs it to be safe),
      2. locates ISCC.exe (Inno Setup), and
      3. compiles packaging\HPB.iss into dist\HPB-Setup.exe.

    Install Inno Setup once with:  winget install -e --id JRSoftware.InnoSetup
#>
param(
    [string]$Iscc,
    [string]$QtBin = "C:\Qt\6.10.3\msvc2022_64\bin"
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$exe  = Join-Path $root "build\bin\Release\HPB.exe"

if (-not (Test-Path $exe)) {
    throw "HPB.exe not found. Build first: cmake --build --preset windows-msvc"
}

# Re-run windeployqt (idempotent) so the Qt runtime is fully staged next to the exe.
$windeploy = Join-Path $QtBin "windeployqt.exe"
if (Test-Path $windeploy) {
    Write-Host "==> windeployqt staging Qt runtime (best-effort)..." -ForegroundColor Cyan
    $prev = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    & $windeploy --release --no-translations --no-system-d3d-compiler --no-opengl-sw $exe 2>&1 | Out-Null
    $ErrorActionPreference = $prev
}

# Locate Inno Setup's compiler.
if (-not $Iscc) {
    $Iscc = @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
              "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
              "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") |
            Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $Iscc) {
    throw "Inno Setup (ISCC.exe) not found. Install it: winget install -e --id JRSoftware.InnoSetup"
}

New-Item -ItemType Directory -Force (Join-Path $root "dist") | Out-Null
Write-Host "==> Compiling installer with $Iscc" -ForegroundColor Cyan
& $Iscc (Join-Path $root "packaging\HPB.iss")

$out = Join-Path $root "dist\HPB-Setup.exe"
if (Test-Path $out) {
    Write-Host ("==> Installer built: {0} ({1:N1} MB)" -f $out, ((Get-Item $out).Length/1MB)) -ForegroundColor Green
} else {
    throw "Installer build failed (no dist\HPB-Setup.exe)."
}
