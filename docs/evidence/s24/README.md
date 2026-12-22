# S24 验证证据（2026-12-22）

接续a2fbe4fa843e427b632dfd8f6e37227214314bd9；历史S23目录不改写。此目录.gitattributes保留Windows证据原始字节（CRLF及混合MSVC编码），artifact-sha256.json核对原始日志/逐槽/JSON，validated-source-sha256.json覆盖本轮135个源码/配置/脚本/迁移文件。001/002/003与S23摘要一致。

- `wsl-test-full.log` / `wsl-ctest-full.log`：完整30/30（107.22秒），先于显式逐槽导出保存。
- `windows-build-test-full.log` / `windows-ctest-full.log`：原生编译及完整30/30（228.33秒），先于显式逐槽导出保存。自主源码编译无告警，第三方告警不屏蔽。
- 两平台`*-production-unit.txt`各8/8、`*-production-rollback-unit.txt`各14/14、`*-migration-unit.txt`各12/12、`*-server-runtime-unit.txt`各7/7，均包含初始化/清理。
- 两平台`*-production-rpc.json`：新真实生产场景各92项语义断言（实际RPC调用数按调度不同单独记录）；API创建全部业务行。A实际左20+右30、两个满托盘；B部分取消、C强制重启暂停后显式继续并取消。两平台本轮均66条实际生产、三条终态汇总；B/C是本轮观察值，不承诺不同调度下中途取消箱数固定。
- `wsl-server-only-*`：新目录关闭客户端/测试的完整构建、ldd及同一真实生产RPC；66条生产、三条汇总、92语义断言。无Widgets/Charts/x-sdk或缺失库；configure中未使用Qt6Charts_DIR是既有通用脚本传参提示。
- `*-simulation-rpc.json` / `*-simulation-scenario.json`：S23预览与内存确认回归，显式preview不写生产。`*-commands.json`：原S22命令断言/预算保留，显式preview避免混入新生产时钟。它们不是S24默认true生产路径的替代验证。
- `wsl-initial-units.log`：新增生产/回滚与已有基础六组早期子集通过，未冒充最终全套；后续增加禁用侧与竞争，最终逐槽以上述8/14为准。
- `wsl-rpc-probe-integer-build-failure.log`：新探针混用Qt/Protobuf整数auto声明的编译失败，拆分后通过；原失败保存，没有放宽业务断言或超时。
- `wsl-dependencies-verified.log`：既有21个精确包及全部解压文件/符号链接核验，无新下载/安装。

回滚测试不是在成功结果里忽略错误：检查点/侧计数/事件/生产/终态/汇总/审计逐项失败，实际延迟外键COMMIT失败，以及第二台设备失败，都要求整批数据库效果回滚、模型未确认；原候选同序号恢复后只提交一次。提交后回调违规抛异常的专门测试明确数据库已经提交，不谎称回滚。

S24默认真实持久化，schema4/client1，新增BOX_PLACED/PALLET_COMPLETED和完成/失败系统事件、不可变生产凭据与终态汇总；普通箱数变化不增加任务状态version。内部FAILED入口仅单元验证，未新增对外FAIL或报警API。运行段周期1000ms增量阈值及每箱/状态结束强制检查点，不构成实时性能保证。

本轮未重现历史OBS-001/002/003，仍未关闭或确认根因。S25通用CLI、订阅/遥测持久化、报警/Simulator API、统计/CSV、GUI、TLS/跨机/干净部署、完整FT01—FT30和8小时性能尚未完成。真实加速50箱不是性能或完整毕业设计验收。

归档复核仅把旧预览报告中“未实现检查点/生产”的过时字段改为“本预览场景未启用”，不改控制流/断言/预算；完整LastTest已先保存，随后WSL与Windows各2/2定向复测通过，最终源码摘要覆盖此报告措辞修正。
