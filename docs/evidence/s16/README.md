# S16验证证据（2026-12-16）

当前结果见 validation-summary.json：WSL与Windows产品编译、11/11 CTest通过；Windows并发RPC烟测连续3轮通过。两个平台的失败、修复前诊断和最终结果分别保留，历史日志未覆盖。

- wsl-build-lifetime.log / wsl-test-lifetime.log / wsl-ctest-lifetime.log：最终源码构建、11项测试与逐项输出。
- windows-build-test-lifetime.log / windows-ctest-lifetime.log：原生产品构建与最终11项测试，退出0。
- windows-rpc-repeat-lifetime.log：原5秒探针进程上限、2秒RPC deadline下连续3轮成功；每轮12次独立进程并发查询，最大4并行。
- 两平台 rpc-smoke.json / server-runtime.json：实际设备身份、GUI、重启和基础设施场景。
- windows-resume-before-fix.log：新旧Protobuf字符串返回类型不兼容的首次构建失败。
- windows-resume-7of9.log：修复编译后，SQLite句柄未关闭和重启/定时竞争造成的测试失败。
- windows-s16-10of11.log / windows-rpc-repeat-before-lifetime.log：并发探针退出超时的失败记录。
- windows-rpc-response-before-lifetime.log：超时进程已经输出成功RPC JSON且stderr为空，问题定位到响应之后的退出阶段；未将其改写为RPC失败或成功退出。
- windows-probe-timing.log：另一次诊断14个探针均成功，响应约0.32—0.49秒、整体约0.34—1.39秒；它没有排除间歇退出问题。

探针增加平衡的grpc_init/grpc_shutdown作用域引用，先销毁所有应用RPC对象，再释放该引用，改善进程退出清理顺序。随后完整CTest和3轮复测通过；没有延长超时、重试失败请求、跳过并发或强制成功退出。此结果不替代FT29的100次连接及FT30的8小时性能验证，也未证明所有gRPC生命周期边界。

wsl-*-final.log、windows-build-test-final.log与windows-ctest-before-repeat.log是此前已通过的中间检查点，保留供诊断。Windows日志中编译器本地化文本保留原字节，部分终端可能按不同代码页显示；测试JSON报告采用UTF-8。仅保存输出证据，不提交运行数据库/依赖包/构建产物。
