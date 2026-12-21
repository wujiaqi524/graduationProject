# S20真实验证证据

2026-12-21，接续S19提交7394cd0。结果汇总见validation-summary.json，实际构建/测试源码SHA-256见validated-source-sha256.json；冻结001与基准提交一致。原方案未重写。

- wsl-final-build.log / wsl-test-full.log / wsl-ctest-full.log：最终完整19/19，40.59秒。完整LastTest在单独认证复测前保存。
- windows-first-build-test.log / windows-final-build-test.log / windows-ctest-full.log：原生配置与编译、首次失败、修正测试注入后的最终完整19/19，115.34秒。项目源码无MSVC告警，gRPC头文件弃用告警保留。
- 两平台history-unit.txt：各8项QtTest逐槽通过，含6个业务测试槽及初始化/清理。覆盖真实审计前后值、220条默认分页、三类查询水位、时间边界、身份与游标、60条15KiB载荷的字节分批和坏数据/SQL错误。Windows使用-o显式导出，未将CTest缺少stdout当作通过证据。
- 两平台history.json：独立C++真实gRPC探针各104项断言。Python独立检查SQLite完整性/外键、真实修改的审计单条写入及无口令记录。事件和5条生产明细来自SQL临时夹具，测试运行跨两个机器人、两个任务、翻页间追加与进程重启；TaskService/放箱事务尚未实现。
- wsl-server-only-*：在新build-server-s20目录关闭客户端和测试进行完整构建；实际ldd没有Widgets/Charts/x-sdk或未解析动态库，并通过同一104项RPC场景。
- wsl-dependency-verify.log：21个官方缓存包SHA-512/大小及全部已解压文件、符号链接核验通过；无重新下载或安装。
- wsl-authentication-repeat.log：原2秒RPC预算、原KDF和错误断言下，认证RPC连续3轮通过。两平台authentication.json为最终全套产生的认证结果。

保留的失败与限制：

- wsl-first-full-test-failure.log / wsl-first-ctest-full.log：首套18/19，CreateUser更换口令复用ID应返回ALREADY_EXISTS，实际DEADLINE_EXCEEDED。根因未确认，后续19/19和三轮复测不等于修复。认证探针失败输出现增加单调时钟耗时，未放宽deadline。
- windows-first-ctest-full.log / windows-first-history-unit.txt：首套18/19；新增故障注入ALTER TABLE触发SQLite schema校验，发现冻结001中的task_pallet_target_immutable引用不存在的NEW.source_task_id。fixture-schema-diagnostic.json以独立内存库、外键开启复现。测试改为DROP临时business_events表，验证真实SQL缺表返回UNAVAILABLE；最终完整通过。触发器本身仍未修复，列入S21追加002的前置项（BUG-007）。
- wsl-history-first-test.log：新增两项首轮通过；之后新增220条审计用例和缺表注入，再重编译/完整回归，不能把这份早期日志当作最终源码全覆盖。
- wsl-first-probe-build.log：首轮测试探针缩进告警原始记录；后续修正，最终及独立完整构建无该告警。

临时账号/口令/token/私有键与数据库均未提交；正式业务库未创建测试账号或导入夹具。当前16/30 RPC已实现；客户端业务界面、Task.Create/引擎、真实遥测与生产、报警、统计/CSV、TLS/跨机/干净部署及8小时性能仍待后续。三角色全局Read是当前权限模型，未宣称租户隔离或自由文本全面脱敏。
