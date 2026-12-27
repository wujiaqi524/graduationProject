[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$BuildDir,
    [string]$OutputDir = (Join-Path (Get-Location) 'dist\palletizing-monitor-windows'),
    [string]$QtBin = '',
    [ValidateSet('x64','ARM64')][string]$Architecture = 'x64'
)
$ErrorActionPreference = 'Stop'
$ProjectDir = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (Test-Path $OutputDir) { Remove-Item -Recurse -Force $OutputDir }
New-Item -ItemType Directory -Force -Path "$OutputDir\bin", "$OutputDir\config", "$OutputDir\migrations", "$OutputDir\docs" | Out-Null
foreach ($name in @('palletizing_client.exe','palletizing_server.exe')) {
    $source = Join-Path $BuildDir "bin\$name"
    if (-not (Test-Path $source)) { throw "Missing build output $source" }
    Copy-Item $source "$OutputDir\bin\"
}
Copy-Item (Join-Path $ProjectDir 'config\examples') "$OutputDir\config\" -Recurse
Copy-Item (Join-Path $ProjectDir 'migrations\server') "$OutputDir\migrations\" -Recurse
Copy-Item (Join-Path $ProjectDir 'README.md'), (Join-Path $ProjectDir 'docs\S27-S30剩余实施计划.md') "$OutputDir\docs\"
@{
    platform = 'Windows'
    architecture = $Architecture
    runtime_credentials_included = $false
    runtime_database_included = $false
    runtime_logs_included = $false
    executables = @('bin\palletizing_client.exe','bin\palletizing_server.exe')
} | ConvertTo-Json | Set-Content -Encoding UTF8 (Join-Path $OutputDir 'package-manifest.json')
if ($QtBin) {
    $windeploy = Join-Path $QtBin 'windeployqt.exe'
    if (-not (Test-Path $windeploy)) { throw "windeployqt.exe not found under $QtBin" }
    & $windeploy --release --no-translations (Join-Path $OutputDir 'bin\palletizing_client.exe')
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE" }
}
@"
Palletizing Monitor Windows release

bin contains the client and server executables.
Runtime databases, keys, logs and tokens must be created outside this folder.
Initialize an administrator before the first server start.
"@ | Set-Content -Encoding UTF8 (Join-Path $OutputDir 'README.txt')
Write-Output "PACKAGE_OK $OutputDir"
