$ErrorActionPreference = 'Stop'
$pinnedRoot = $env:VCPKG_ROOT
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
# VS Developer Shell sets VCPKG_ROOT to its bundled installation.
$env:VCPKG_ROOT = $pinnedRoot
if (Test-Path -LiteralPath $pinnedRoot) { throw "Expected an unused vcpkg checkout path" }
$PSNativeCommandUseErrorActionPreference = $true
New-Item -Type Directory -Force $env:VCPKG_DEFAULT_BINARY_CACHE | Out-Null
$baseline = (Get-Content vcpkg.json -Raw | ConvertFrom-Json).'builtin-baseline'
git init $env:VCPKG_ROOT
git -C $env:VCPKG_ROOT fetch --depth=1 https://github.com/microsoft/vcpkg.git $baseline
git -C $env:VCPKG_ROOT checkout --detach $baseline
& "$env:VCPKG_ROOT\bootstrap-vcpkg.bat" -disableMetrics
foreach ($item in (Get-Content scripts/qt-windows-x64.json -Raw | ConvertFrom-Json)) {
    $archive = Join-Path $env:RUNNER_TEMP $item.file
    curl.exe -fsSL --retry 3 -o $archive $item.url
    if ((Get-FileHash $archive).Hash -ne $item.sha256) { throw 'Qt checksum mismatch' }
    7z x -y -bso0 "-o$env:QT_MSVC_ROOT" $archive
}
$env:Path = "$env:QT_MSVC_ROOT\bin;$env:Path"
"$env:QT_MSVC_ROOT\bin" >> $env:GITHUB_PATH
cmake --preset windows-msvc-x64 -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel 2
