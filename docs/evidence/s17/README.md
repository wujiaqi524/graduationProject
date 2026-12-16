# S17真实验证证据

日期：2026-12-16，基于已同步606249b接续。最终结果见validation-summary.json，源文件摘要见validated-source-sha256.json。

- wsl-build-final.log / wsl-test-final.log / wsl-ctest-final.log：最终编译与13/13 CTest，包含6个账号测试槽（加初始化/清理共8项）与真实RPC进程场景。
- windows-prepare-build-test.log：固定依赖复用、原生配置/编译及13/13测试；末轮小幅源码修订后windows-build-test-final.log再次编译并13/13通过。
- windows-ctest-final.log / windows-auth-unit.txt：CTest完整过程和显式-o导出的QtTest逐槽结果。Windows默认QtTest控制台输出未进入CTest捕获，额外导出文件确认8项通过，未用缺失输出推断具体断言。
- 两平台authentication.json：真实服务端和C++独立探针，共485项状态/消息断言；这不是485个业务验收用例。包含三角色/匿名矩阵、伪造/重复元数据、禁用/改密/降权撤销、幂等和重启。输入密码仅进程内存；证据不保存密码、原token或密钥文件。
- wsl-server-only-*：BUILD_CLIENT=OFF、BUILD_TESTING=OFF新目录干净构建设备端，ldd检查无Widgets/Charts或x-sdk，再与独立探针执行同一485项断言。
- wsl-initial-openssl-header-failure.log / wsl-initial-cursor-failure.log：实际首次失败，修复前记录保留。分别是独立开发包multiarch头路径遗漏、分页空QString绑定NULL。

PBKDF2黄金样例由Python hashlib独立计算；600000次的单次向量测量WSL为325ms、Windows为319ms，属于当时负载与Debug环境下的记录，不作为系统性能结论。密钥轮换保留旧键、缺键拒绝、过期与登录退避的时钟控制测试位于authentication_unit；正常登录/撤权/退出/重启使用真实RPC进程验证。

未设置正式库管理员口令，未完成客户端登录页、任务/遥测业务、TLS、干净部署、长时间性能或全部30个FT验收。历史S16证据未覆盖。

末轮日志审阅后，仅将runtime_config.cpp中遮蔽外层directory的局部变量改名keyDirectory，清除项目C4456警告，行为不变。两平台重新编译并分别补跑server_runtime_unit/process，两项通过，日志为*-config-warning-cleanup.log；源文件摘要包含该最终改名。完整13项日志保留于改名前的全套检查点，不将末轮两项冒充全套重跑。生成protobuf的C4100与gRPC头的C4996保留，未全局关闭告警。
