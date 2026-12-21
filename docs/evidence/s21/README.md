# S21真实验证证据

2026-12-21，接续a8d0486。结果汇总见validation-summary.json，22个实际构建/测试源文件摘要见validated-source-sha256.json；包含冻结001摘要，原字节保持不变。新增server 002，client仍v1，协议字段/major未改变。

- wsl-build-full.log / wsl-test-full.log / wsl-ctest-full.log：完整21/21，53.68秒；保留完整LastTest，不以子集代替全套。
- windows-first-build-test-failure.log：原生配置/构建和首次完整20/21，S21新任务测试均通过；既有能力探针进程超时。windows-test-full.log / windows-ctest-full.log为随后相同二进制/预算的完整21/21，129.12秒。
- 两平台task-unit.txt：各7/7（5个业务槽+初始化/清理），覆盖权威快照、目标/来源、64位目标、100次/12路重放、事件/审计/回执分别失败整笔回滚、权限与分页/坏侧数据。
- 两平台migration-unit.txt：各9/9，增加实际v1旧任务/侧数据升级、002失败回滚恢复原触发器、升级后无变化UPDATE允许/目标变更仍拒绝、ALTER TABLE恢复及修订上界；原有迁移漂移/约束/并发回归保留。
- 两平台tasks.json：独立C++真实RPC探针各141项断言；Python独立核对v1账本校验/标记保留、5条真实API任务、10条侧记录、5个TASK_CREATED事件、单份审计和SHA256规范指纹。12路并发重放不重复创建；配方修改/归档与重启不改变旧任务，旧回执可重放，注销后拒绝。
- wsl-server-only-*：新build-server-s21目录以BUILD_CLIENT=OFF/BUILD_TESTING=OFF完整构建，ldd无Widgets/Charts/x-sdk或缺失动态库，并通过同一141项RPC场景。
- windows-smoke-repeat.log：先保存完整LastTest后，原2秒RPC/5秒探针进程预算、12进程场景连续复测3轮通过。原始失败并未覆盖，稳定性问题仍未关闭。

保留的失败与边界：

- windows-first-ctest-full.log保留OBS-002：能力探针已输出grpc_code=0成功JSON，但进程超过5秒总上限。暂无法区分启动/调度/析构耗时，不能把之后通过记作根因已修复；此前S16生命周期引用缓解不等于长期消除该现象。OBS-001既有认证偶发deadline本轮未重现，仍未确认根因。
- wsl-first-build-failure.log / wsl-second-build-failure.log：初轮使用Qt slots宏名作局部变量，后改为placeholders并完成重新构建；在途失败同样保留。最终及独立完整构建无项目源码告警；Windows仅有第三方gRPC弃用告警。
- wsl-unit-not-run.log：在构建未成功生成目标时执行CTest，实际Not Run；它不是通过记录，也不用于汇总业务测试数量。wsl-first-migrations.log与wsl-first-task-tests.log为阶段早期子集通过，最终全套另存。

TaskService仅实现创建/详情/列表，所有API任务仍为QUEUED，无实际运动或产量。RPC场景没有用SQL插入业务任务；Python仅构造v1 schema/账本与标记检验自动升级。单元终态来源规则用SQL把已创建任务改为CANCELED，不代表取消命令已实现。临时账号/口令/token/键及数据库不提交，正式业务库没有测试数据。

BUG-007通过追加002修复并两平台验证，S20失败证据仍保留。任务命令/回执查询、仿真/遥测/放箱、报警、统计/CSV、业务界面、TLS/跨机/干净部署、完整FT01—FT30及8小时性能仍待后续。
