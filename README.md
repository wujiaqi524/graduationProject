# 码垛机器人监控与远程任务管理

毕业设计：基于gRPC的码垛机器人监控与远程任务管理系统设计与实现。

当前版本 0.1.0 接续原方案 S01—S10：独立 C++17 / Qt6 / gRPC 工程；两台仿真设备的只读 GetCapabilities；Qt Widgets 显示设备编号、名称和服务端版本；Qt Charts 合成曲线；SQLite 持久化冒烟。本轮尚未实现任务执行、遥测、账号权限、报警、统计CSV、TLS或恢复业务。

原始资料：[Markdown方案](docs/毕业设计全流程实施方案.md)、[Word方案](docs/毕业设计全流程实施方案.docx)、[架构图](docs/figures/系统架构图.png)、[任务状态图](docs/figures/任务状态图.png)。
开发记录：[需求说明](docs/01_需求说明书.md)、[追踪矩阵](docs/需求追踪矩阵.md)、[进度与验收](docs/进度与验收记录.md)、[环境](docs/环境与构建记录.md)、[问题与决策](docs/问题与决策记录.md)。

## WSL 构建与运行

本轮使用 Ubuntu24.04 x86_64、GCC13.3、CMake3.28.3、Qt6.4.2。系统应具备 Qt6 Core/Widgets/Sql/Test/Concurrent/OpenGL 开发模块、QSQLITE、Python3、curl、dpkg-deb 以及基础开发库。额外21个官方依赖包安装到独立用户目录，精确版本/大小/SHA-512见 `docs/evidence/dependency-audit.json`；不依赖 x-sdk。

```bash
cd /mnt/c/Users/HC2026071403/Desktop/graduationProject
# 已有缓存：仅核验，不下载/不重解压
python3 scripts/fetch-wsl-deps.py --verify-only
# 新环境补齐独立依赖（默认SOCKS代理，可用 --proxy '' 直连）
python3 scripts/fetch-wsl-deps.py --proxy socks5h://127.0.0.1:7897
# 推荐构建在Linux磁盘；目录可含中文和空格
export GRADUATION_BUILD_DIR="$HOME/.cache/graduationProject/build-wsl-debug"
bash scripts/dev.sh verify
# 终端1；默认回环端口50051，Ctrl+C退出
bash scripts/dev.sh server
# 终端2；WSLg桌面显示
bash scripts/dev.sh client
# 终端3；独立命令行查询
bash scripts/dev.sh probe --robot-id robot-001
```

覆盖依赖目录：`GRADUATION_DEPS=/path/to/sysroot`；覆盖编译并行度：`GRADUATION_JOBS=2`。`dev.sh configure`、`build`、`test` 可分开执行。环境变量仅在脚本进程/当前shell生效，不修改全局配置。

服务端和客户端默认分别写入 `runtime/server.db` 与 `runtime/client.db`。服务端不依赖Widgets/Charts，客户端不链接服务端或仿真模块：

```bash
GRADUATION_BUILD_DIR=/tmp/graduation-server bash scripts/dev.sh configure -DBUILD_CLIENT=OFF -DBUILD_TESTING=OFF
GRADUATION_BUILD_DIR=/tmp/graduation-server bash scripts/dev.sh build
GRADUATION_BUILD_DIR=/tmp/graduation-client bash scripts/dev.sh configure -DBUILD_SERVER=OFF -DBUILD_TESTING=OFF
GRADUATION_BUILD_DIR=/tmp/graduation-client bash scripts/dev.sh build
```

也可 `source scripts/wsl-env.sh` 后运行 `cmake --preset wsl-debug`、`cmake --build --preset wsl-debug`、`ctest --preset wsl-debug`；默认产物在工作区 `build/`。测试使用 offscreen，证据在构建目录 `evidence/`，不要求桌面显示。本轮WSLg xcb原生图形窗口也已通过冒烟，截图保存于 `docs/evidence/client-wslg.png`。在限制回环监听的沙箱中运行集成测试会失败，需在允许本地监听的普通WSL终端执行。

## Windows 准备与入口（尚未完成产品构建验证）

本机发现 VS2026、MSVC工具目录14.51.36231和附带CMake4.3.1。现有Qt5.11.1 MinGW32不可与MSVC x64混用。需先安装兼容的Qt6 MSVC x64（Core/Widgets/Charts/Sql/Concurrent/Test）、Windows SDK、独立vcpkg和Python3；在x64开发命令环境中使用CMake/Ninja。`vcpkg.json` 已将官方远程HEAD固定为 baseline `5c8b3700af43c3ea5f3f8ddc864ad5dd5b9f372e`（本轮真实查询），声明grpc/protobuf；尚未安装验证，禁止据此称Windows构建已通过。

```powershell
Set-Location 'C:\Users\HC2026071403\Desktop\graduationProject'
$env:QT_MSVC_ROOT = 'D:\Qt\6.x.x\msvc2022_64' # 替换为实际已安装且验证的兼容套件
$env:VCPKG_ROOT = 'D:\deps\vcpkg-graduation'   # 独立checkout，建议checkout清单中的固定baseline
# 在 x64 Visual Studio Developer PowerShell 中
.\scripts\dev.ps1 -Action Verify
.\scripts\dev.ps1 -Action Server
.\scripts\dev.ps1 -Action Client
```

PowerShell脚本接受 `-QtRoot`、`-VcpkgRoot`、`-BuildDir`、`-ProgramArgs`，不包含机器固定路径。`windows-msvc-debug` preset使用相同环境变量。Windows缺少依赖时脚本应报错，不能将仅检查语法视为编译通过。发布时仍需后续windeployqt及运行库收集/干净环境验证。

## 测试与排错

CTest覆盖独立进程SQLite写入/重开/更新/中文路径、真实gRPC多设备身份与错误码/并发查询、服务端退出重启、客户端成功/离线提示、Charts像素渲染及截图。它们是G1技术测试，不替代FT01—FT30完整业务验收或性能实验。本轮实际结果：WSL干净构建成功，CTest 4/4通过，两端分别构建/安装后互通，WSLg原生窗口通过。实际运行报告见进度记录与 `docs/evidence/`。

| 错误 | 处理 |
| --- | --- |
| protoc或gRPC动态库缺失 | 检查依赖哈希；使用dev.sh或source wsl-env.sh，不混用系统/其他项目版本 |
| 找不到Qt6Charts | 确认独立包解压完成，指定Qt6Charts_DIR，核心Qt与Charts版本一致 |
| QSQLITE driver not loaded | 安装/提供同Qt ABI的SQLite驱动；检查QT_DEBUG_PLUGINS=1输出 |
| 无图形显示 | 交互运行需WSLg/DISPLAY；自动验证用QT_QPA_PLATFORM=offscreen |
| 端口占用 | server --listen 127.0.0.1:50052；client/probe --endpoint 127.0.0.1:50052 |
| 连接失败 | 确认独立服务端已启动，查询有2秒deadline；不会显示虚假在线 |
| Windows CMake/Ninja不在PATH | 使用VS x64开发命令环境并加入VS附带工具目录 |

当前服务端强制绑定127.0.0.1，只提供无认证的只读开发查询；远程TLS与鉴权按照原方案后续实现。Charts数据是合成示例，不代表实时设备状态。

## 文档维护

原方案未被本轮重写。需要更新方案Word时运行 `python3 docs/tools/export_plan.py`；此工具仅用于文档，正式产品为C++/Qt。开发状态以进度记录和实际源码/测试证据为准。
