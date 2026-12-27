[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$BuildDir,
    [string]$OutputDir = (Join-Path (Get-Location) 'dist\windows-x64'),
    [Parameter(Mandatory=$true)][string]$QtBin
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$deploy = Join-Path $QtBin 'windeployqt.exe'
if (!(Test-Path -LiteralPath $deploy)) { throw "Missing $deploy" }
if (Test-Path -LiteralPath $OutputDir) { throw 'Choose an unused output directory' }
$bin = Join-Path $OutputDir 'bin'
$apps = @('palletizing_client.exe','palletizing_server.exe')
New-Item -ItemType Directory -Path $bin, "$OutputDir\config", "$OutputDir\docs", "$OutputDir\migrations" -Force | Out-Null
foreach ($app in $apps) { Copy-Item -LiteralPath "$BuildDir\bin\$app" -Destination $bin }
Get-ChildItem -LiteralPath "$BuildDir\bin" -Filter *.dll -File | Copy-Item -Destination $bin
Copy-Item "$root\config\examples\*.json" "$OutputDir\config"
Copy-Item "$root\migrations\server\*.sql" "$OutputDir\migrations"
Copy-Item "$root\docs\Windows-x64.md" "$OutputDir\docs"
& $deploy --release --no-translations "$bin\palletizing_client.exe"
if ($LASTEXITCODE) { throw 'windeployqt failed' }
foreach ($plugin in @('platforms\qwindows.dll','sqldrivers\qsqlite.dll')) {
    if (!(Test-Path -LiteralPath "$bin\$plugin" -PathType Leaf)) { throw "Missing $plugin" }
}
Get-ChildItem -LiteralPath $bin -Recurse -File |
    Where-Object { $_.Extension -in '.exe','.dll' } | ForEach-Object {
        $reader = [System.IO.BinaryReader]::new($_.OpenRead())
        try {
            if ($reader.ReadUInt16() -ne 0x5A4D) { throw "Invalid MZ: $_" }
            $reader.BaseStream.Position = 0x3C
            $reader.BaseStream.Position = $reader.ReadUInt32()
            if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
                throw "Expected Windows x64 PE: $_"
            }
        } finally { $reader.Dispose() }
    }
@{
    platform = 'Windows'
    architecture = 'x64'
    executables = @($apps | ForEach-Object { "bin/$_" })
} | ConvertTo-Json | Set-Content -Encoding UTF8 "$OutputDir\package-manifest.json"
Write-Output "PACKAGE_OK $OutputDir"
