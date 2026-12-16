param(
 [Parameter(Mandatory=$true)][string]$VsRoot,
 [Parameter(Mandatory=$true)][string]$QtRoot,
 [Parameter(Mandatory=$true)][string]$VcpkgRoot,
 [Parameter(Mandatory=$true)][string]$BuildDir,
 [string]$Proxy = "socks5h://127.0.0.1:7897"
)
$ErrorActionPreference = "Stop"
$env:VCPKG_ROOT = $VcpkgRoot
$env:QT_MSVC_ROOT = $QtRoot
$env:VCPKG_VISUAL_STUDIO_PATH = $VsRoot
$env:VCPKG_MAX_CONCURRENCY = "2"
$env:VCPKG_DISABLE_METRICS = "1"
$env:VCPKG_DOWNLOADS = Join-Path (Split-Path $VcpkgRoot -Parent) "downloads/vcpkg"
$env:VCPKG_DEFAULT_BINARY_CACHE = Join-Path (Split-Path $VcpkgRoot -Parent) "binary-cache"
New-Item -ItemType Directory -Force $env:VCPKG_DOWNLOADS,$env:VCPKG_DEFAULT_BINARY_CACHE | Out-Null
& (Join-Path $VsRoot "Common7/Tools/Launch-VsDevShell.ps1") -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
$env:PATH = (Join-Path $VsRoot "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin") + ";" + (Join-Path $VsRoot "Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja") + ";" + (Join-Path $QtRoot "bin") + ";" + $env:PATH
# Proxy variables are for dependency downloads, and must not leak into local gRPC calls.
$ProxyNames = @("HTTP_PROXY","HTTPS_PROXY","ALL_PROXY","GIT_CONFIG_COUNT","GIT_CONFIG_KEY_0","GIT_CONFIG_VALUE_0","GIT_CONFIG_KEY_1","GIT_CONFIG_VALUE_1")
$SavedProxy = @{}
foreach ($Name in $ProxyNames) { $SavedProxy[$Name] = [Environment]::GetEnvironmentVariable($Name,"Process") }
try {
 if ($Proxy) {
  $env:HTTP_PROXY = $Proxy; $env:HTTPS_PROXY = $Proxy; $env:ALL_PROXY = $Proxy
  $env:GIT_CONFIG_COUNT = "2"
  $env:GIT_CONFIG_KEY_0 = "http.proxy"; $env:GIT_CONFIG_VALUE_0 = $Proxy
  $env:GIT_CONFIG_KEY_1 = "http.version"; $env:GIT_CONFIG_VALUE_1 = "HTTP/1.1"
 }
 if (-not (Test-Path (Join-Path $VcpkgRoot "vcpkg.exe"))) {
  & (Join-Path $VcpkgRoot "bootstrap-vcpkg.bat") -disableMetrics
  if ($LASTEXITCODE -ne 0) { throw "vcpkg bootstrap failed" }
 }
 & (Join-Path $PSScriptRoot "dev.ps1") -Action Configure -QtRoot $QtRoot -VcpkgRoot $VcpkgRoot -BuildDir $BuildDir
} finally {
 foreach ($Name in $ProxyNames) { [Environment]::SetEnvironmentVariable($Name,$SavedProxy[$Name],"Process") }
}
& (Join-Path $PSScriptRoot "dev.ps1") -Action Build -QtRoot $QtRoot -VcpkgRoot $VcpkgRoot -BuildDir $BuildDir
& (Join-Path $PSScriptRoot "dev.ps1") -Action Test -QtRoot $QtRoot -VcpkgRoot $VcpkgRoot -BuildDir $BuildDir
