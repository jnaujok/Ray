# Builds RayCore (the core as a shared library) on Windows and stages it into
# the Unreal plugin, where RayRenderer.Build.cs looks for it (1.0.0-rc4; the
# Windows counterpart of stage_raycore.sh):
#
#     integrations\unreal\stage_raycore.ps1 [-Build <dir>] [-Stage <dir>] [-Cuda] [-CudaRoot <dir>]
#
# RayRenderer\Source\ThirdParty\RayCore\include\RayCoreApi.h and
# lib\Win64\RayCore.dll and RayCore.lib, with Intel Open Image Denoise's DLLs
# (its core, its CPU device and TBB) beside them. -Cuda builds the GPU
# backend too (nvcc and Visual C++ on the PATH, as in a Developer
# PowerShell; -CudaRoot names the toolkit if CMake can't find it), with the
# CUDA runtime linked in, so only NVIDIA's driver is needed where it runs.
# -Stage stages somewhere else (the release workflow's bundle does). Nothing
# staged is committed (see .gitignore).
param(
    [string]$Build = "",
    [string]$Stage = "",
    [switch]$Cuda,
    [string]$CudaRoot = ""
)
$ErrorActionPreference = "Stop"
$Here = $PSScriptRoot
$Root = (Resolve-Path (Join-Path $Here "..\..")).Path
if (-not $Build) { $Build = Join-Path $Root "build-raycore" }
if (-not $Stage) { $Stage = Join-Path $Here "RayRenderer\Source\ThirdParty\RayCore" }

$CMakeArgs = @("-S", $Root, "-B", $Build, "-DRAY_BUILD_TESTS=OFF", "-DRAY_BUILD_LIBRARY=ON", "-DRAY_OIDN=ON")
if ($Cuda) {
    $CMakeArgs += @("-DRAY_CUDA=ON", "-DRAY_CUDA_STATIC_RUNTIME=ON")
    if ($CudaRoot) { $CMakeArgs += "-DCUDAToolkit_ROOT=$CudaRoot" }
} else {
    $CMakeArgs += "-DRAY_CUDA=OFF"
}
& cmake @CMakeArgs
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
& cmake --build $Build --config Release --target RayCore --parallel
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

$Lib = Join-Path $Stage "lib\Win64"
New-Item -ItemType Directory -Force -Path (Join-Path $Stage "include"), $Lib | Out-Null
Copy-Item (Join-Path $Root "core\include\RayCoreApi.h") (Join-Path $Stage "include") -Force
Remove-Item (Join-Path $Lib "*") -Force -ErrorAction SilentlyContinue
foreach ($Name in @("RayCore.dll", "RayCore.lib")) {
    $File = Get-ChildItem -Path $Build -Recurse -Filter $Name | Where-Object { $_.FullName -notmatch "\\_deps\\" } | Select-Object -First 1
    if (-not $File) { throw "$Name was not built" }
    Copy-Item $File.FullName $Lib -Force
}
# Open Image Denoise: its core, its CPU device and TBB; the GPU devices
# (CUDA, HIP, SYCL) are large and left out.
$OidnBin = Join-Path $Build "_deps\oidn-src\bin"
if (Test-Path $OidnBin) {
    foreach ($Pattern in @("OpenImageDenoise.dll", "OpenImageDenoise_core.dll", "OpenImageDenoise_device_cpu.dll", "tbb12.dll")) {
        Get-ChildItem -Path $OidnBin -Filter $Pattern | ForEach-Object { Copy-Item $_.FullName $Lib -Force }
    }
}
# The licenses of what is staged (for Fab's third-party rule): Ray's own, and
# Open Image Denoise's and TBB's.
$Licenses = Join-Path $Stage "licenses"
New-Item -ItemType Directory -Force -Path $Licenses | Out-Null
Copy-Item (Join-Path $Root "LICENSE") (Join-Path $Licenses "Ray_LICENSE.txt") -Force
Copy-Item (Join-Path $Root "NOTICE") (Join-Path $Licenses "Ray_NOTICE.txt") -Force
$OidnDoc = Join-Path $Build "_deps\oidn-src\doc"
if (Test-Path $OidnDoc) {
    Copy-Item (Join-Path $OidnDoc "LICENSE.txt") (Join-Path $Licenses "OpenImageDenoise_LICENSE.txt") -Force
    Copy-Item (Join-Path $OidnDoc "third-party-programs.txt") (Join-Path $Licenses "OpenImageDenoise_third_party_programs.txt") -Force
    Copy-Item (Join-Path $OidnDoc "third-party-programs-oneTBB.txt") (Join-Path $Licenses "oneTBB_third_party_programs.txt") -Force
}
Write-Host "staged RayCore.dll, RayCore.lib and RayCoreApi.h into $Stage"
Get-ChildItem $Lib | Format-Table Name, Length
