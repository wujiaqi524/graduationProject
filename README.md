# 码垛机器人监控与远程任务管理

交付平台为 **Windows 11 x64** 和 **Ubuntu 24.04 ARM64**。[Linux 使用说明](docs/Linux-ARM64.md) · [构建、测试与发布指南](docs/S30_Windows演示脚本.md) · [使用说明](docs/Windows-x64.md) · [验收状态](docs/S30_最终收尾状态.md)

系统通过 Qt 6 桌面客户端和 C++17 gRPC 服务端管理仿真机器人。服务端负责会话权限、配方版本、任务控制、左右托盘计数和 SQLite 持久化。客户端可登录、查看快照、刷新遥测和报警、操作已有任务、导出 CSV。当前只支持本机回环演示。

## 下载和验证

进入 [Desktop delivery](https://github.com/wujiaqi524/graduationProject/actions/workflows/delivery.yml)，选择对应提交的运行记录。每次推送 main 或手动运行时，两端各自编译 Release、运行 CTest 和发布包连接测试。仅下载对应任务成功的产物。

| 产物 | 用法 |
| --- | --- |
| windows-x64 | 解压后保留 bin 下的 DLL 和插件，按 Windows 指南运行 |
| linux-arm64 | 先解开 GitHub 的 ZIP，再在 Ubuntu 解开内部 tar.gz 保留执行权限 |
| windows-test-report、linux-test-report | CTest 的 JUnit 测试报告 |

云端冒烟覆盖本机连接和客户端截图。真实桌面登录、导出以及干净环境验收另行记录。

## Linux ARM64 原生构建

    sudo apt update
    sudo apt install build-essential cmake ninja-build python3 qt6-base-dev qt6-charts-dev libqt6sql6-sqlite qt6-qpa-plugins libgrpc++-dev protobuf-compiler-grpc protobuf-compiler libprotobuf-dev libssl-dev libre2-dev
    cmake --preset linux-arm64
    cmake --build --preset linux-arm64
    ctest --preset linux-arm64 --no-tests=error
    bash packaging/linux-arm64.sh

产物为 out/palletizing-linux-arm64.tar.gz。内存有限时使用 cmake --build --preset linux-arm64 --parallel 1。

## Windows x64 开发入口

在 x64 Visual Studio Developer PowerShell 中设置 QT_MSVC_ROOT、VCPKG_ROOT，将 Qt 的 bin 目录加入 PATH。首次使用请按指南准备依赖。

    cmake --preset windows-msvc-x64
    cmake --build --preset windows-msvc-x64
    ctest --preset windows-msvc-x64 --no-tests=error

以上为 Debug 开发验证。正式发布使用指南里的独立 Release 目录和 packaging/package.ps1。

## 项目资料

- [需求说明](docs/01_需求说明书.md)与[需求追踪](docs/需求追踪矩阵.md)
- [总体设计](docs/02_总体与详细设计.md)、[接口](docs/03_gRPC接口说明.md)、[数据库](docs/数据库设计与数据字典.md)
- [毕业设计原始方案](docs/毕业设计全流程实施方案.md)、[历史进度](docs/进度与验收记录.md)

原始方案和阶段记录保留当时的实验环境。现行交付范围以本页和 Windows 指南为准。
