<#
.SYNOPSIS
    Fetch the prebuilt OpenCV Windows SDK that HPB builds against (slice 2+).

.DESCRIPTION
    Downloads the official OpenCV self-extracting release and unpacks it to
    C:\opencv. The package ships opencv_world (capture via CAP_MSMF, plus the
    dnn module used for YuNet in later slices) as prebuilt MSVC binaries, so
    nothing is compiled from source.

.PARAMETER Version
    OpenCV version (default 4.13.0).

.PARAMETER Dest
    Extraction root (default C:\opencv). OpenCV_DIR becomes <Dest>\opencv\build.
#>
param(
    [string]$Version = "4.13.0",
    [string]$Dest    = "C:\opencv"
)

$ErrorActionPreference = "Stop"

$opencvDir = Join-Path $Dest "opencv\build"
if (Test-Path (Join-Path $opencvDir "OpenCVConfig.cmake")) {
    Write-Host "==> OpenCV already present at $opencvDir" -ForegroundColor Green
    return
}

$url = "https://github.com/opencv/opencv/releases/download/$Version/opencv-$Version-windows.exe"
$exe = Join-Path $env:TEMP "opencv-$Version-windows.exe"

if (-not (Test-Path $exe)) {
    Write-Host "==> Downloading OpenCV $Version ..." -ForegroundColor Cyan
    $ProgressPreference = "SilentlyContinue"
    Invoke-WebRequest -Uri $url -OutFile $exe
}

Write-Host "==> Extracting to $Dest ..." -ForegroundColor Cyan
& $exe -o"$Dest" -y | Out-Null

if (-not (Test-Path (Join-Path $opencvDir "OpenCVConfig.cmake"))) {
    throw "OpenCV extraction failed: OpenCVConfig.cmake not found under $opencvDir"
}

Write-Host ""
Write-Host "==> OpenCV ready." -ForegroundColor Green
Write-Host "    OpenCV_DIR = $opencvDir"
Write-Host "(If you changed Version/Dest, update OpenCV_DIR in CMakePresets.json.)"
