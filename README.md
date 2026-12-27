# 码垛机器人监控与远程任务管理

[Windows 11 虚拟机操作指南与 Codex 提示词](docs/S30_Windows演示脚本.md)

毕业设计：基于gRPC的码垛机器人监控与远程任务管理系统设计与实现。

当前为0.1.0开发版，已完成 S24 原子放箱计数与 S26 报警、遥测查询、订阅首帧、生产统计、仿真故障注入/清除和场景配置加载。仿真完成周期后实际写入侧进度、生产记录、事件和遥测采样，COMMIT 后才确认模型进度；报警与故障接口支持服务端鉴权、幂等回执和审计。订阅接口在鉴权后发送一个权威机器人快照并结束流。S23 预览可用 `--simulation-preview` 保留。当前 30/30 个 RPC 都有业务处理器。Qt 客户端仍只有能力清单和合成曲线，持续订阅、CSV、TLS 与完整断线恢复待后续。真实验证结果见进度记录。

原始资料：[Markdown方案](docs/毕业设计全流程实施方案.md)、[Word方案](docs/毕业设计全流程实施方案.docx)、[架构图](docs/figures/系统架构图.png)、[任务状态图](docs/figures/任务状态图.png)。
设计：[总体与详细设计](docs/02_总体与详细设计.md)、[数据库字典](docs/数据库设计与数据字典.md)、[接口基线](docs/03_gRPC接口说明.md)、[安全与一致性](docs/04_安全与一致性设计.md)。
基础设施与使用：[S16服务端基础设施](docs/S16_服务端基础设施.md)、[S17账号初始化与鉴权](docs/S17_账号会话与服务端鉴权.md)、[S18机器人注册与元数据](docs/S18_机器人注册与元数据管理.md)、[S19配方与任务快照](docs/S19_配方版本管理与任务快照.md)、[S20历史查询与审计分页](docs/S20_历史查询与审计分页.md)、[S21任务创建与快照](docs/S21_任务创建与不可变快照.md)、[S22命令与结果核对](docs/S22_任务命令与持久结果核对.md)、[S23确定性仿真](docs/S23_确定性多机器人仿真.md)、[S24原子计数与汇总](docs/S24_原子放箱计数与任务汇总.md)。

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
# 使用混合轴多设备示例（示例采用另一数据目录）
# bash scripts/dev.sh server --config config/examples/multi-robot-server.json
# 终端2；WSLg桌面显示
bash scripts/dev.sh client
# 终端3；独立命令行查询
bash scripts/dev.sh probe --robot-id robot-001
# 无 GUI 业务闭环演示，使用临时数据库并输出 evidence/production-rpc.json
bash scripts/dev.sh scenario
```

`scenario` 会在隔离的临时目录中完成管理员登录、配方和任务创建、启动/暂停/继续/取消、真实放箱计数、服务端强制重启恢复以及 SQLite 历史核对。成功时输出一行 JSON 摘要，不会修改 `runtime/` 下的开发数据库。

覆盖依赖目录：`GRADUATION_DEPS=/path/to/sysroot`；覆盖编译并行度：`GRADUATION_JOBS=2`。`dev.sh configure`、`build`、`test` 可分开执行。环境变量仅在脚本进程/当前shell生效，不修改全局配置。

服务端和客户端默认分别写入 `runtime/server.db` 与 `runtime/client.db`。服务端不依赖Widgets/Charts，客户端不链接服务端或仿真模块：

```bash
GRADUATION_BUILD_DIR=/tmp/graduation-server bash scripts/dev.sh configure -DBUILD_CLIENT=OFF -DBUILD_TESTING=OFF
GRADUATION_BUILD_DIR=/tmp/graduation-server bash scripts/dev.sh build
GRADUATION_BUILD_DIR=/tmp/graduation-client bash scripts/dev.sh configure -DBUILD_SERVER=OFF -DBUILD_TESTING=OFF
GRADUATION_BUILD_DIR=/tmp/graduation-client bash scripts/dev.sh build
```

也可 `source scripts/wsl-env.sh` 后运行 `cmake --preset wsl-debug`、`cmake --build --preset wsl-debug`、`ctest --preset wsl-debug`；默认产物在工作区 `build/`。测试使用 offscreen，证据在构建目录 `evidence/`，不要求桌面显示。本轮WSLg xcb原生图形窗口也已通过冒烟，截图保存于 `docs/evidence/client-wslg.png`。在限制回环监听的沙箱中运行集成测试会失败，需在允许本地监听的普通WSL终端执行。

## Windows 准备与入口

本机发现 VS2026、MSVC工具目录14.51.36231和附带CMake4.3.1。现有Qt5.11.1 MinGW32不可与MSVC x64混用。本轮已在D盘独立目录安装官方Qt6.8.3 MSVC2022 x64的base/charts包，并完成MSVC19.51原生编译、窗口曲线与SQLite3.49.1重开验证。Windows SDK与Python3.13.14可用；完整产品的gRPC依赖构建结果另见进度记录。`vcpkg.json` 已将官方远程HEAD固定为 baseline `5c8b3700af43c3ea5f3f8ddc864ad5dd5b9f372e`（本轮真实查询），声明grpc/protobuf；独立vcpkg已checkout此提交，完整产品依赖已安装，产品构建与测试实际状态见进度记录，不据Qt独立冒烟宣布产品通过。

```powershell
Set-Location 'C:\Users\HC2026071403\Desktop\graduationProject'
$env:QT_MSVC_ROOT = 'D:\graduationProject-deps\Qt' # 本机独立Qt6.8.3；其他机器替换实际路径
$env:VCPKG_ROOT = 'D:\graduationProject-deps\vcpkg' # 独立固定baseline checkout
# 在 x64 Visual Studio Developer PowerShell 中
.\scripts\dev.ps1 -Action Verify
.\scripts\dev.ps1 -Action Server
.\scripts\dev.ps1 -Action Client
```

本机可从普通PowerShell直接初始化VS环境并验证：

```powershell
.\scripts\prepare-windows.ps1 -VsRoot 'D:\vs\vs2026' -QtRoot $env:QT_MSVC_ROOT -VcpkgRoot $env:VCPKG_ROOT -BuildDir 'D:\graduationProject-deps\build\product-debug'
# 单独检查Qt/C++17/Charts/SQLite，不依赖gRPC：
.\scripts\check-qt-toolchain.ps1 -VsRoot 'D:\vs\vs2026' -QtRoot $env:QT_MSVC_ROOT -BuildDir 'D:\graduationProject-deps\build\qt-smoke'
```

WSL下可核验或重建相同Qt包：`python3 scripts/fetch-windows-qt.py --verify-only`；首次安装去掉`--verify-only`，默认写D盘独立目录，可用`--base`调整。包URL/大小/SHA-256固定于`config/dependencies/windows-qt-6.8.3.json`；不改旧Qt、全局代理或证书校验。新机器vcpkg需单独克隆官方仓库并checkout manifest中的baseline，示例代理仅对命令进程生效。

PowerShell脚本接受 `-QtRoot`、`-VcpkgRoot`、`-BuildDir`、`-ProgramArgs`，不包含机器固定路径。`windows-msvc-x64` preset使用相同环境变量。Windows缺少依赖时脚本应报错，不能将仅检查语法视为编译通过。发布时仍需后续windeployqt及运行库收集/干净环境验证。

## 测试与排错

CTest覆盖独立进程SQLite写入/重开/更新/中文路径、真实gRPC多设备身份与错误码/并发查询、服务端退出重启、客户端成功/离线提示、Charts像素渲染及截图。新增领域状态矩阵/配方边界、迁移失败回滚/校验漂移/并发及约束、协议兼容、权限策略与指纹黄金样例测试。它们不替代FT01—FT30完整业务验收或性能实验。历史S15结果为WSL干净构建9/9、两端分别构建/安装后互通，原有WSLg窗口验证保留。S16新增运行时单元与进程测试，两平台最终均11/11通过，Windows并发RPC烟测再连续3轮通过；S17进一步新增账号单元与真实RPC测试，S17两平台13/13通过。S18新增设备单元与真实RPC场景，两平台15/15通过，WSL单独构建服务端并兼容S17旧能力探针；S19配方后端新增单元与真实RPC验证，两平台17/17通过；首轮认证耗时失败及后续复测分别保留。S20新增历史单元与真实RPC测试，两平台最终19/19通过；首轮认证超时和故障注入失败分别保留，细节及未修复问题见进度记录。S21新增任务单元与真实RPC，扩充v1升级/触发器回归，最终两平台21/21通过；Windows首轮旧能力探针进程超时和后续原预算复测分别保留。S22命令、恢复基础和003迁移回归后，两平台完整23/23、命令RPC各343项断言通过；强制重启测试连接失败及修正分别留证，历史稳定性观测仍跟踪。S23新增仿真/运行时单元、定时场景与真实RPC，两平台最终27/27通过；Windows中间轮配方探针退出超时已留证并按原预算复测，根因仍跟踪。S24接入真实生产及汇总后，两平台完整30/30、各92项生产RPC语义断言通过，回滚/迁移和独立服务端验证已保存。实际运行报告见进度记录与 `docs/evidence/`。

| 错误 | 处理 |
| --- | --- |
| protoc或gRPC动态库缺失 | 检查依赖哈希；使用dev.sh或source wsl-env.sh，不混用系统/其他项目版本 |
| 找不到Qt6Charts | 确认独立包解压完成，指定Qt6Charts_DIR，核心Qt与Charts版本一致 |
| QSQLITE driver not loaded | 安装/提供同Qt ABI的SQLite驱动；检查QT_DEBUG_PLUGINS=1输出 |
| 无图形显示 | 交互运行需WSLg/DISPLAY；自动验证用QT_QPA_PLATFORM=offscreen |
| 端口占用 | server --listen 127.0.0.1:50052；client/probe --endpoint 127.0.0.1:50052 |
| 连接失败 | 确认独立服务端已启动，查询有2秒deadline；不会显示虚假在线 |
| Windows CMake/Ninja不在PATH | 使用VS x64开发命令环境并加入VS附带工具目录 |

当前服务端强制绑定127.0.0.1；能力发现可匿名调用，其余已定义方法使用Bearer会话与服务端权限校验。远程TLS后续实现。首次管理员不自动创建，初始化命令见S17文档。Charts数据是合成示例，不代表实时设备状态。

## 文档维护

原方案未被本轮重写。需要更新方案Word时运行 `python3 docs/tools/export_plan.py`；此工具仅用于文档，正式产品为C++/Qt。开发状态以进度记录和实际源码/测试证据为准。
