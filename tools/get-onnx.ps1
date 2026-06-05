<#
.SYNOPSIS
    Fetch the prebuilt ONNX Runtime (DirectML) SDK used by HPB (slice 7+).

.DESCRIPTION
    Downloads two NuGet packages (a .nupkg is just a .zip) and assembles a clean
    SDK layout under C:\onnxruntime-directml\{include,lib,bin}:
      - Microsoft.ML.OnnxRuntime.DirectML : onnxruntime.dll/.lib + C/C++ headers
      - Microsoft.AI.DirectML             : DirectML.dll redistributable
    GitHub releases don't ship a DirectML build, so NuGet is the source.
#>
param(
    [string]$OrtVersion = "1.24.4",
    [string]$DmlVersion = "1.15.4",
    [string]$Dest       = "C:\onnxruntime-directml"
)

$ErrorActionPreference = "Stop"
$ProgressPreference    = "SilentlyContinue"

$inc = Join-Path $Dest "include"
$lib = Join-Path $Dest "lib"
$bin = Join-Path $Dest "bin"
foreach ($d in @($Dest, $inc, $lib, $bin)) { New-Item -ItemType Directory -Force $d | Out-Null }

if ((Test-Path (Join-Path $bin "onnxruntime.dll")) -and
    (Test-Path (Join-Path $bin "DirectML.dll"))) {
    Write-Host "==> ONNX Runtime DirectML already present at $Dest" -ForegroundColor Green
    return
}

$tmp = Join-Path $env:TEMP "hpb-ort"
New-Item -ItemType Directory -Force $tmp | Out-Null

function Get-Nupkg($id, $ver) {
    $lid = $id.ToLower()
    $url = "https://api.nuget.org/v3-flatcontainer/$lid/$ver/$lid.$ver.nupkg"
    $zip = Join-Path $tmp "$id.$ver.zip"
    $out = Join-Path $tmp "$id"
    Write-Host "==> Downloading $id $ver ..." -ForegroundColor Cyan
    Invoke-WebRequest -Uri $url -OutFile $zip
    if (Test-Path $out) { Remove-Item -Recurse -Force $out }
    Expand-Archive -Path $zip -DestinationPath $out -Force
    return $out
}

# --- ONNX Runtime (DirectML) ---
$ort = Get-Nupkg "Microsoft.ML.OnnxRuntime.DirectML" $OrtVersion
Copy-Item (Join-Path $ort "build\native\include\*") $inc -Recurse -Force
$ortNative = Join-Path $ort "runtimes\win-x64\native"
Copy-Item (Join-Path $ortNative "onnxruntime.dll") $bin -Force
Copy-Item (Join-Path $ortNative "onnxruntime.lib") $lib -Force

# --- DirectML redistributable ---
$dml = Get-Nupkg "Microsoft.AI.DirectML" $DmlVersion
$dmlDll = Get-ChildItem -Path $dml -Recurse -Filter "DirectML.dll" |
          Where-Object { $_.FullName -match "x64" } | Select-Object -First 1
Copy-Item $dmlDll.FullName $bin -Force

Write-Host ""
if ((Test-Path (Join-Path $bin "onnxruntime.dll")) -and (Test-Path (Join-Path $bin "DirectML.dll"))) {
    Write-Host "==> ONNX Runtime DirectML ready at $Dest" -ForegroundColor Green
    Get-ChildItem $bin | Select-Object Name, Length
} else {
    throw "Assembly failed: missing onnxruntime.dll or DirectML.dll under $bin"
}
