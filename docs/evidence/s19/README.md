# S19真实验证证据

2026-12-21，基于S18提交7ce93da接续；该S18提交本轮已补推。源码摘要见validated-source-sha256.json，结果见validation-summary.json。

- wsl-build-full.log / wsl-test-full.log / wsl-ctest-full.log：完整17/17 CTest。逐项LastTest日志在随后单独复测之前保存，未将子集复测冒充全套。
- windows-prepare-build-test.log / windows-ctest-full.log：Windows原生配置/构建/完整17/17；项目源码无MSVC告警，第三方生成protobuf/gRPC告警保留。
- 两平台recipe-unit.txt：6项QtTest逐槽输出（4个业务测试槽加初始化/清理），涵盖参数上界、版本/快照、重放/竞争/回滚、权限/分页。
- 两平台recipes.json：独立C++真实RPC探针93项状态/消息断言，读取两份公开示例、12路重放、版本竞争、归档/历史与重启。Python独立检查SHA256规范摘要与SQL数据。
- wsl-server-only-*：新目录关闭客户端/测试干净构建设备服务端，ldd无Widgets/Charts/x-sdk，并通过同一93项配方RPC场景。
- wsl-first-auth-deadline-failure.log：首轮16项中一次错误密码登录耗尽原2秒deadline，真实返回DEADLINE_EXCEEDED，未被改写为通过或“已修复”。后续完整17项通过；wsl-authentication-repeat.log记录原预算连续3轮通过。没有降低KDF迭代、放宽deadline或接受错误码替代；该瞬时耗时事件根因仍未确定。

任务快照来自真实GetRecipe结果，经Python插入SQL合成QUEUED任务行，再核对编辑/归档后字节不变；单元测试另直接验证snapshotForTask/JSON编解码与归档拒绝。此证据不代表Task.Create或任务引擎已实现。

账号、密码、token、密钥和数据库均为临时数据，未替正式库创建账号或导入配方。证据仅保存公开参数/ID和测试结果，不保存凭据。客户端界面、审计查询、真实运动/生产、TLS/跨机/干净部署及长时间性能仍待后续。
