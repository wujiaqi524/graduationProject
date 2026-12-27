# 码垛机器人监控与远程任务管理

唯一交付平台为 **Windows 11 x64**。[构建、测试与发布指南](docs/S30_Windows演示脚本.md) · [使用说明](docs/Windows-x64.md) · [验收状态](docs/S30_最终收尾状态.md)

系统通过 Qt 6 桌面客户端和 C++17 gRPC 服务端管理仿真机器人。服务端负责会话权限、配方版本、任务控制、左右托盘计数和 SQLite 持久化。客户端可登录、查看快照、刷新遥测和报警、操作已有任务、导出 CSV。当前只支持本机回环演示。

## 开发入口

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
