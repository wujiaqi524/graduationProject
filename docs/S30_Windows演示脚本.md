# Windows 11 虚拟机操作指南

目标是在同一台 Windows 11 虚拟机上编译、测试并运行 Qt 客户端和仿真服务端。当前仅使用 127.0.0.1 明文回环。不要开放防火墙端口。本文是操作步骤，实际通过情况见[进度记录](进度与验收记录.md)。

## 1. 准备虚拟机

在“设置 → 系统 → 系统信息 → 系统类型”查看来宾系统的处理器架构。也可在 PowerShell 运行以下命令。

```powershell
[System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture
```

安装 Git、Python 3.11+、PowerShell 7、Visual Studio 2022 的“使用 C++ 的桌面开发”、Windows SDK、MSVC、CMake 3.24+、Ninja。Qt 建议沿用 6.8.3，选择对应架构的 MSVC 套件，包含 Charts、Sql、QSQLITE、Test 和 Concurrent。ARM64 需安装 ARM64 编译工具和原生 Qt，缺少时记录具体缺项。给 vcpkg 首次编译预留磁盘和网络。

在新目录获取项目。已有仓库时先检查工作区，再用 git pull --ff-only 更新 main。

```powershell
git clone https://github.com/wujiaqi524/graduationProject.git C:\src\graduationProject
Set-Location C:\src\graduationProject
git log -1 --oneline
```

**交给 Codex 时**，打开上述项目目录，复制本文末尾的提示词。手工执行时继续下一节。

## 2. 配置原生工具链

打开与目标架构一致的 VS Developer PowerShell，在其中启动 pwsh 7。以下命令从项目根目录执行，示例路径按实际安装位置修改。Ninja 使用当前终端的 cl.exe，切换预设不会切换编译器。

```powershell
Set-Location C:\src\graduationProject
$ErrorActionPreference = 'Stop'
$arch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
if ($arch -notin 'X64','Arm64') { throw "Unsupported OS: $arch" }
if ($env:VSCMD_ARG_TGT_ARCH -ne $arch) { throw "Open VS Developer shell for $arch" }
Get-Command cl.exe,cmake,ninja,git,python
cmake --version
python --version
if ($arch -eq 'Arm64') {
    $preset = 'windows-msvc-arm64'
    $env:QT_MSVC_ARM64_ROOT = 'C:\Qt\6.8.3\msvc2022_arm64'
    $qt = $env:QT_MSVC_ARM64_ROOT
} else {
    $preset = 'windows-msvc-x64'
    $env:QT_MSVC_ROOT = 'C:\Qt\6.8.3\msvc2022_64'
    $qt = $env:QT_MSVC_ROOT
}
$env:Path = "$qt\bin;$env:Path"
Get-Command windeployqt.exe
$env:VCPKG_ROOT = 'C:\src\vcpkg-graduation'
$baseline = (Get-Content .\vcpkg.json -Raw | ConvertFrom-Json).'builtin-baseline'
if (!(Test-Path $env:VCPKG_ROOT)) {
    git clone https://github.com/microsoft/vcpkg.git $env:VCPKG_ROOT
    if ($LASTEXITCODE) { throw 'vcpkg clone failed' }
    git -C $env:VCPKG_ROOT checkout --detach $baseline
    if ($LASTEXITCODE) { throw 'baseline checkout failed' }
}
if ((git -C $env:VCPKG_ROOT rev-parse HEAD) -ne $baseline) { throw 'Use a separate vcpkg checkout at the baseline' }
& "$env:VCPKG_ROOT\bootstrap-vcpkg.bat" -disableMetrics
if ($LASTEXITCODE) { throw 'vcpkg bootstrap failed' }
```

## 3. 编译、测试和发布

在同一终端继续。预设默认 Debug，下面使用单独的 Release 目录匹配打包脚本的 --release。首次配置将按 vcpkg.json 构建 gRPC、Protobuf 和 OpenSSL。

```powershell
$build = "$PWD\build\$preset-release"
cmake --preset $preset -B $build -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE) { throw 'Configure failed' }
cmake --build $build --parallel 2
if ($LASTEXITCODE) { throw 'Build failed' }
ctest --test-dir $build --output-on-failure --no-tests=error --output-log "$build\ctest.log"
if ($LASTEXITCODE) { throw 'CTest failed' }
$release = "$PWD\out\$preset-$(Get-Date -Format yyyyMMdd-HHmmss)"
if (Test-Path $release) { throw 'Choose an unused release directory' }
.\packaging\package.ps1 -BuildDir $build -OutputDir $release -QtBin "$qt\bin" -Architecture $arch
Get-ChildItem "$build\bin" -Filter *.dll | Copy-Item -Destination "$release\bin"
Get-Content "$release\package-manifest.json"
dumpbin /headers "$release\bin\palletizing_server.exe" | Select-String 'machine'
dumpbin /headers "$release\bin\palletizing_client.exe" | Select-String 'machine'
$release
```

核对两端 PE 架构和清单。检查 bin 下的 platforms/qwindows.dll、sqldrivers/qsqlite.dll 和 vcpkg 运行库。打包脚本会清空指定输出目录，只使用新目录。检查包内没有数据库、密钥、令牌和运行日志。开发机通过后，还需在无 Qt、VS 和 vcpkg 开发路径的干净 Windows 环境复测，记录 VC++ 运行库版本和缺失 DLL。

## 4. 首次登录与演示

继续使用上一节终端。记录打印出的发布目录和运行目录。仅首次空库初始化，按提示输入至少 12 个字符的临时口令。不要把密码写进命令或聊天。

```powershell
$runtime = "$env:LOCALAPPDATA\PalletizingDemo\$preset"
New-Item -ItemType Directory -Force -Path $runtime | Out-Null
$runtime
$server = "$release\bin\palletizing_server.exe"
$db = "$runtime\server.db"
$key = "$runtime\private\auth-keys.json"
if (!(Test-Path $db)) {
    python .\scripts\initialize-admin.py --server $server --database $db --auth-key-file $key --username demo-admin
    if ($LASTEXITCODE) { throw 'Initialization failed' }
}
& $server --config "$release\config\examples\multi-robot-server.json" --data-dir $runtime --database $db --auth-key-file $key --log-file "$runtime\server.jsonl" --listen 127.0.0.1:50051
```

确认 server_ready 中 auth_initialized 为 true、pointer_bits 为 64，核对 platform_arch。已有库未初始化时先检查数据库和密钥路径，保留原文件。另开普通 PowerShell 7 窗口，按提示粘贴刚才打印的两个目录。

```powershell
$release = Read-Host 'Release directory'
$runtime = Read-Host 'Runtime directory'
$client = "$release\bin\palletizing_client.exe"
$opts = @('--endpoint','127.0.0.1:50051','--database',"$runtime\client.db")
& $client @opts --smoke --screenshot "$runtime\01-connection.png"
if ($LASTEXITCODE) { throw 'Client smoke failed' }
& $client @opts
```

确认 CLIENT_SMOKE_PASS 和截图，再登录 demo-admin，刷新报警、遥测统计和任务历史。空库没有任务，当前界面只能操作已有任务。有排队任务时选择对应行，依次启动、暂停、继续、取消，刷新后重新选行。导出生产、任务、报警 CSV，核对内容和行数。空表只证明空结果处理。自动化 production_rpc_process 使用独立临时库，不会填充演示库。

关闭客户端后在服务端窗口按 Ctrl+C。归档 Git 提交号、系统架构、工具版本、CTest 日志、发布清单、脱敏截图和 CSV。区分本机与干净机结果，不提交数据库、口令、令牌或密钥。

## 可直接复制给 Windows Codex 的提示词

```text
请接手当前仓库的 Windows 11 原生验收，先读 docs/S30_Windows演示脚本.md、docs/跨平台构建方案.md 和 docs/进度与验收记录.md。检查 Git 状态和来宾系统架构，选择匹配的原生 MSVC、Qt 和 vcpkg 预设。先盘点已有依赖，缺少时协助安装，遇到需要我操作的管理员授权、许可或口令输入时告诉我具体步骤。按指南实际完成 Release 配置、编译、全量 CTest、打包、PE 架构与 DLL 核对、回环启动、客户端冒烟和截图。修复可复现的问题并复测，保留失败证据，不降低测试要求。保护已有文件和凭据。把实测结果、未完成项和原因写入进度记录，脱敏证据放到 docs/evidence/s30/，只提交本次修改。最后用中文汇报提交号、通过数、发布目录和还剩几项。区分 x64、ARM64 和干净机结果，未执行的项目不要记为通过。
```
