# S18验证证据

日期2026-12-16，基于已同步84830e6接续。结果汇总见validation-summary.json；源码摘要见validated-source-sha256.json。

- wsl-build-full.log / wsl-test-full.log：WSL产品编译及完整15/15 CTest，通过设备、鉴权和既有回归。后续只追加协议字段号断言，wsl-protocol-*记录该项单独通过；生产代码没有在全套之后修改。
- windows-prepare-build-test.log / windows-ctest-full.log：Windows原生配置/编译和15/15，协议补充断言在其编译前已加入并一并通过。保留生成protobuf/gRPC头的第三方告警，项目源码无MSVC告警。
- 两平台robot-catalog-unit.txt：显式-o导出的6项QtTest结果（4个业务测试槽加初始化/清理）。覆盖100次重放、数据隔离、分组清空、审计失败回滚、并发版本冲突和确定性预检后撤权。
- 两平台robots.json：3个稳定ID、轴种类/模式、真实权限/分页/修改、12路并发重放和2方竞争、重启后标签/版本保留；94项状态/消息断言，不等于94个业务验收用例。Python独立验证SHA256规范摘要与数据库结果。
- wsl-server-only-* / wsl-server-legacy-probe.log：新目录BUILD_CLIENT=OFF/BUILD_TESTING=OFF干净构建设备端，ldd无Widgets/Charts/x-sdk，与新设备RPC探针及S17保留的旧能力探针实际通信通过。旧二进制未重编译，摘要记录于汇总。
- 两平台authentication.json：S17鉴权回归，部分原UNIMPLEMENTED预期随设备接口实现调整为成功/输入错误，实际断言数以报告为准；未删除角色/匿名拒绝覆盖。

非法配置、硬件冲突、缺失设备身份、移出活动任务设备均按预期拒绝。活动任务通过临时SQL合成数据制造，仅验证启动守卫，不声称任务引擎已实现。所有账号、口令、token、密钥和数据库均为临时数据，未替用户创建正式管理员；证据不包含这些秘密。

当前没有运动/托盘/状态流、配方、客户端编辑页、TLS、跨机部署、干净Windows部署或长时间性能结论。S17原始证据保持不覆盖。
