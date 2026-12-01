param(
 [Parameter(Mandatory=$true)][string]$VsRoot,
 [Parameter(Mandatory=$true)][string]$QtRoot,
 [Parameter(Mandatory=$true)][string]$BuildDir
)
$ErrorActionPreference = "Stop"
& (Join-Path $VsRoot "Common7/Tools/Launch-VsDevShell.ps1") -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
$env:PATH = (Join-Path $VsRoot "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin") + ";" + (Join-Path $VsRoot "Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja") + ";" + (Join-Path $QtRoot "bin") + ";" + $env:PATH
$Source = Join-Path (Split-Path $PSScriptRoot -Parent) "tools/qt_toolchain_probe"
& cmake -S $Source -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=$QtRoot"
if ($LASTEXITCODE -ne 0) { throw "Qt probe configure failed" }
& cmake --build $BuildDir --parallel 2
if ($LASTEXITCODE -ne 0) { throw "Qt probe build failed" }
& (Join-Path $BuildDir "qt_toolchain_probe.exe") (Join-Path $BuildDir "qt-smoke.png")
if ($LASTEXITCODE -ne 0) { throw "Qt probe run failed" }
