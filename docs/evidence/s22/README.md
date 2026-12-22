# S22真实验证证据

2026-12-21，接续e6f3fa0。汇总见validation-summary.json，25个构建/测试源文件摘要见validated-source-sha256.json；001/002冻结，server追加003升3，client保持1，协议字段与major不变。

- wsl-test-full.log / wsl-ctest-full.log：完整23/23，58.92秒。windows-build-test-full.log / windows-ctest-full.log：原生配置、构建及完整23/23，144.99秒；完整LastTest先保存，再-o导出逐槽结果，未用子集冒充全套。
- 两平台command-unit.txt：各8/8（6个业务槽+初始化/清理）。覆盖可控单调/UTC、暂停排除/UTC回退、启动/版本竞争、100次/12路重放、段/事件/审计/回执注入失败整笔回滚、用户作用域/撤权/坏回执及两任务恢复失败整体回滚。
- 两平台migration-unit.txt：各10/10，包含v2旧关闭段保留、003失败回滚、开放时钟必填及锚点不可变；v1修复与并发迁移等既有回归保留。
- 两平台commands.json：独立C++实际RPC各343项断言；两个隔离底层连接并发启动、100次顺序及12路并发重放、四命令、版本/ID冲突、模式/报警条件、用户作用域、强制结束恢复、回执不可变与撤权拒绝。Python独立核对规范SHA256字节、4条终态任务、5条关闭段、17条业务事件、外键/完整性及零实际生产。
- wsl-server-only-*：新build-server-s22关闭客户端/测试完整构建，ldd无Widgets/Charts/x-sdk或未解析库，同一343项RPC通过。
- wsl-final-build.log、wsl-probe-reconnect-build.log：最终库/探针构建。项目源码无最终编译告警，Windows第三方gRPC头文件弃用告警保留。

保留的修正过程：

- wsl-first-build-failure.log：Linux Qt qint64和protobuf int64_t底层类型不同导致std::max推导失败；显式qint64后重编译。wsl-initial-unit-build.log保留单元探针缩进告警，后续修正，未屏蔽告警。
- wsl-first-rpc-transport-failure.log / wsl-second-rpc-transport-failure.log：强制结束后旧共享连接返回Socket closed，新建通道对象仍可能复用全局底层池。探针采用local subchannel pool并显式重建/连接后，wsl-independent-channel-rpc.log及最终两平台/独立服务端通过；原2秒RPC预算不变。测试探针的手动重连不等于产品自动重连完成。
- wsl-id-regex-diagnostic.log：Qt旧$锚点接受末尾换行（1），严格起终锚点拒绝（0）；配置/查询及128/129长度回归两平台通过（BUG-008）。
- wsl-first-unit-tests.log为早期4项子集通过，包含迁移/规范/命令单元；最终全套另存。历史OBS-001/OBS-002本轮未出现，根因未确认，仍未关闭，不能据有限回归宣称长期稳定。

业务任务与命令由API产生。模式/报警/确认/恢复及17ms已提交checkpoint由受控SQL夹具提供，不是SimulatorService或周期checkpoint已经实现；单元时钟可控，时间与回滚断言不是长时性能结果。没有实际仿真运动、放箱计数或遥测，未关闭完整S28、FT01—FT30、TLS/跨机/干净部署及8小时性能。正式库未创建测试账号/任务；密码/token/私有键及数据库均未提交。
