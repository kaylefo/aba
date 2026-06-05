<#
.SYNOPSIS
    Download the YuNet face-detection model used by HPB (slice 4+).

.DESCRIPTION
    Fetches face_detection_yunet_2023mar.onnx from the official OpenCV Zoo into
    the models/ folder. CMake copies models/ next to the built exe, and
    FaceDetector loads it at runtime.
#>
param(
    [string]$Dest = (Join-Path (Split-Path $PSScriptRoot -Parent) "models")
)

$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force $Dest | Out-Null

$ProgressPreference = "SilentlyContinue"

$models = @(
    @{ Name = "face_detection_yunet_2023mar.onnx";
       Url  = "https://github.com/opencv/opencv_zoo/raw/main/models/face_detection_yunet/face_detection_yunet_2023mar.onnx" },
    @{ Name = "face_recognition_sface_2021dec.onnx";
       Url  = "https://github.com/opencv/opencv_zoo/raw/main/models/face_recognition_sface/face_recognition_sface_2021dec.onnx" }
)

foreach ($m in $models) {
    $out = Join-Path $Dest $m.Name
    if (Test-Path $out) {
        Write-Host "==> Already present: $($m.Name)" -ForegroundColor Green
        continue
    }
    Write-Host "==> Downloading $($m.Name) ..." -ForegroundColor Cyan
    Invoke-WebRequest -Uri $m.Url -OutFile $out
    Write-Host ("    {0:N0} KB" -f ((Get-Item $out).Length / 1KB)) -ForegroundColor Green
}
