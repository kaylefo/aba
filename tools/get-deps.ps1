<#
.SYNOPSIS
    Fetch the prebuilt Qt 6 SDK that HPB builds against.

.DESCRIPTION
    Installs aqtinstall (a scriptable downloader for the official prebuilt Qt
    binaries — no Qt account required) and pulls Qt for MSVC 2022 x64 into
    C:\Qt. OpenCV and ONNX Runtime are added by later slices.

    Why not vcpkg manifest mode (as the original spec mandates)? Building Qt 6
    from source via vcpkg takes 1-3 hours and 20-40 GB of disk. This prebuilt
    path completes in well under 20 minutes. See README.md.

.PARAMETER QtVersion
    Qt version to install (default 6.10.3).

.PARAMETER QtDir
    Install root (default C:\Qt). The usable prefix becomes
    <QtDir>\<QtVersion>\msvc2022_64.
#>
param(
    [string]$QtVersion = "6.10.3",
    [string]$QtDir     = "C:\Qt"
)

$ErrorActionPreference = "Stop"

Write-Host "==> Installing aqtinstall (Python package)" -ForegroundColor Cyan
python -m pip install --upgrade --quiet aqtinstall

$arch = "win64_msvc2022_64"
$prefix = Join-Path $QtDir "$QtVersion\msvc2022_64"

if (Test-Path (Join-Path $prefix "bin\qmake.exe")) {
    Write-Host "==> Qt already present at $prefix" -ForegroundColor Green
} else {
    Write-Host "==> Downloading Qt $QtVersion ($arch) + qtshadertools into $QtDir" -ForegroundColor Cyan
    python -m aqt install-qt windows desktop $QtVersion $arch -O $QtDir -m qtshadertools
}

if (-not (Test-Path (Join-Path $prefix "bin\qmake.exe"))) {
    throw "Qt install failed: qmake.exe not found under $prefix"
}

Write-Host ""
Write-Host "==> Qt ready." -ForegroundColor Green
Write-Host "    CMAKE_PREFIX_PATH = $prefix"
Write-Host ""
Write-Host "Next:"
Write-Host "    cmake --preset windows-msvc"
Write-Host "    cmake --build --preset windows-msvc"
Write-Host ""
Write-Host "(If you changed QtVersion/QtDir, update CMAKE_PREFIX_PATH in CMakePresets.json.)"
