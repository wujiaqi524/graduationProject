param(
    [ValidateSet("Configure", "Build", "Test", "Verify", "Server", "Client", "Probe")]
    [string]$Action = "Verify",
    [string]$QtRoot = $env:QT_MSVC_ROOT,
    [string]$VcpkgRoot = $env:VCPKG_ROOT,
    [string]$BuildDir = "",
    [string[]]$ProgramArgs = @()
)
$ErrorActionPreference = "Stop"
$ProjectDir = Split-Path $PSScriptRoot -Parent
if ($QtRoot) { $env:PATH = (Join-Path $QtRoot "bin") + ";" + $env:PATH }
if (-not $BuildDir) { $BuildDir = Join-Path $ProjectDir "build/windows-msvc-debug" }
function Invoke-Checked([string]$Executable, [string[]]$Arguments) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Executable failed (exit $LASTEXITCODE)" }
}
function Configure-Project {
    if ([string]::IsNullOrWhiteSpace($QtRoot) -or -not (Test-Path (Join-Path $QtRoot "lib/cmake/Qt6/Qt6Config.cmake"))) { throw "Set QtRoot / QT_MSVC_ROOT to an MSVC x64 Qt 6 installation" }
    if ([string]::IsNullOrWhiteSpace($VcpkgRoot) -or -not (Test-Path (Join-Path $VcpkgRoot "scripts/buildsystems/vcpkg.cmake"))) { throw "Set VcpkgRoot / VCPKG_ROOT to the independent, pinned vcpkg checkout" }
    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) { throw "Run from an x64 Visual Studio Developer PowerShell" }
    if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) { throw "Ninja must be available in this shell" }
    Invoke-Checked cmake @("-S", $ProjectDir, "-B", $BuildDir, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug", "-DCMAKE_PREFIX_PATH=$QtRoot", "-DCMAKE_TOOLCHAIN_FILE=$VcpkgRoot/scripts/buildsystems/vcpkg.cmake", "-DVCPKG_TARGET_TRIPLET=x64-windows")
}
switch ($Action) {
    "Configure" { Configure-Project }
    "Build" { Invoke-Checked cmake @("--build", $BuildDir, "--parallel", "2") }
    "Test" { Invoke-Checked ctest @("--test-dir", $BuildDir, "--output-on-failure") }
    "Verify" { Configure-Project; Invoke-Checked cmake @("--build", $BuildDir, "--parallel", "2"); Invoke-Checked ctest @("--test-dir", $BuildDir, "--output-on-failure") }
    "Server" { Push-Location $ProjectDir; try { Invoke-Checked (Join-Path $BuildDir "bin/palletizing_server.exe") $ProgramArgs } finally { Pop-Location } }
    "Client" { Push-Location $ProjectDir; try { Invoke-Checked (Join-Path $BuildDir "bin/palletizing_client.exe") $ProgramArgs } finally { Pop-Location } }
    "Probe" { Invoke-Checked (Join-Path $BuildDir "bin/capabilities_probe.exe") $ProgramArgs }
}
