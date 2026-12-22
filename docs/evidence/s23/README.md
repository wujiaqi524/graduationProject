# S23 验证证据（2026-12-22）

接续c0aec71498512df946e3bac2df43e6626a519e4b，保存本次真实输出，历史S22目录保持原状。目录内.gitattributes保留Windows证据原始字节（含CRLF及混合编译编码），artifact-sha256.json记录日志/逐槽/JSON的摘要。最终状态见validation-summary.json和进度记录。

- `wsl-test-full.log` / `wsl-ctest-full.log`：最终C++源码的27/27完整回归及LastTest原始内容，先于定向复测保存。
- `wsl-simulator-unit.txt`：8/8；`wsl-simulation-runtime-unit.txt`：7/7；`wsl-server-runtime-unit.txt`：7/7，均含初始化/清理。
- `wsl-simulation-rpc.json`：347项真实RPC断言；`wsl-simulation-scenario.json`：三个定时内存场景、两次完全相同重放和变种子检查。
- `wsl-server-only-*`：全新目录关闭客户端/测试构建、实际ldd及同一347项RPC验证；configure中传入的Qt6Charts_DIR未使用提示不代表链接Charts。
- `wsl-dependencies-verified.log`：21个精确包及解压文件/符号链接核验，无重复下载或重解压。
- `windows-final-build.log`：从修正版原始日志逐字节截取测试开始前的构建部分，完整原日志另存失败文件；自主源码编译告警0。
- `windows-test-full.log` / `windows-ctest-full.log`：相同最终二进制的最后完整27/27及LastTest，先于单元显式导出保存；对应windows-simulator-unit 8/8、simulation-runtime-unit 7/7、server-runtime-unit 7/7。
- `windows-build-test-recipe-exit-failure.log` / `windows-ctest-recipe-exit-failure.log`：中间完整26/27，配方probe完成标记后5秒未退出，后续SQL核对未执行；OBS-003未关闭。
- `windows-recipe-original-budget-repeat.log`：相同最终二进制、原断言/2秒RPC/5秒退出预算连续3轮通过；不当作根因已修复证据。
- `windows-simulation-rpc.json` / `windows-simulation-scenario.json`及`cross-platform-scenario-comparison.json`：347项RPC和与WSL完全一致的内存场景结果。
- `windows-first-build-test-full.log` / `windows-first-ctest-full.log`：首次原生构建与完整27/27，含本阶段的局部变量遮蔽及Qt旧异常宏弃用告警；最终修正版另存，不覆盖初次记录。
- `wsl-initial-build.log`：首次编译成功但有AutoMoc宏识别及循环复制告警；后续修正，不屏蔽第三方告警。
- `wsl-premature-ctest-interrupted.log`：编译/链接尚在进行时提前启动全套，auth_test因permission denied显示Not Run；该轮已中止，不作为验收通过或业务失败。
- `wsl-pre-fetch-guard-*`：后续完整27/27，随后复核补逐行读取错误检查；最终C++源码完整结果为上述wsl-test-full。
- `wsl-command-report-recheck.log`：完整LastTest保存后，仅将S22命令报告旧“没有运动实现”措辞改成“本场景不验证运动”，以原断言/预算重跑通过；新仿真测试负责运动断言。
- `validated-source-sha256.json`：本次已验证源码/配置/迁移摘要（含上述报告措辞修正后的定向复测），冻结001/002/003与S22摘要一致。没有把当前提交号写入自身形成自引用。

定时场景输出明确为`in_memory_dry_run`、`database_writes=false`；其A=20左+30右、B=10右、C取消留1左+1右不等于真实SQL生产。真实RPC服务端待提交位置速度0，权威完成箱数、production_records、telemetry_samples均0。模式/已确认报警及恢复来自SQL夹具，不能据此宣称Alarm/Simulator API已实现。

目前22/30个RPC实现。周期检查点/原子生产持久化、订阅/事件补发、完整重连、报警API、统计/CSV、客户端业务界面、TLS/跨机/干净部署、FT01—FT30完整业务与8小时性能仍待后续。OBS-001/OBS-002/OBS-003仍不因本轮有限回归关闭。
