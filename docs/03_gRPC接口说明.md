# gRPC接口基线 V0.2（S13）

`proto/palletizing/v1/types.proto` 为公共消息，`robot.proto` 保留既有能力查询并扩展设备接口，`management.proto` 定义账号/配方/任务/报警/历史/仿真。共8服务、30方法。S23已实现设备4方法、账号6方法、配方4方法、历史3方法及任务5方法，合计22方法；其余8个业务处理器鉴权后返回UNIMPLEMENTED。features只公布已实现能力。

## 调用、错误与兼容

传输：gRPC一元及服务端流。生产连接TLS与Bearer会话；当前开发版只允许回环、无TLS；能力发现匿名，Auth/User、设备清单/元数据、RecipeService、三类历史查询及TaskService全部五方法已实现，其他业务方法鉴权后返回UNIMPLEMENTED。请求设置deadline；样例一元默认2秒。Query分页默认50、范围1—200，非法范围返回INVALID_ARGUMENT；page_token为服务端不透明游标，绑定筛选、排序、用户与首批水位，不接受客户端SQL。时间区间[from,to)使用UTC毫秒，反向/负值拒绝，缺省表示单边无界；实际性能时间使用单调时钟。

成功返回对应消息，MutationResult.code=OK。拒绝使用非OK gRPC状态，尾部`palletizing-error-bin`可携带序列化ErrorDetail；客户端即使没有详情也必须处理状态，不从消息文本解析业务码。任务指令结果查询作用域只来自当前会话用户。

| BusinessCode | gRPC状态 |
| --- | --- |
| INVALID_ARGUMENT | INVALID_ARGUMENT |
| INVALID_STATE / WRONG_MODE / BLOCKING_ALARM / TARGET_NOT_REACHED / RESYNC_REQUIRED | FAILED_PRECONDITION |
| VERSION_CONFLICT / ROBOT_BUSY | ABORTED |
| REQUEST_ID_REUSED | ALREADY_EXISTS |
| PERMISSION_DENIED | PERMISSION_DENIED |
| SESSION_EXPIRED / 无效会话 | UNAUTHENTICATED |
| NOT_FOUND | NOT_FOUND |
| STORAGE_FAILURE | UNAVAILABLE（结果未知，先核对） |
| 尚未实现方法 | UNIMPLEMENTED |

GetCapabilities原字段号不变；协议major维持1，传0仅能力发现，传非1/0拒绝。新字段追加，已发布字段不复用/变义，删除需reserved。proto3未指定枚举值0不作为合法业务输入；optional字段区分缺失与0/false。各version/seq虽然wire为uint64，持久化只接受≤INT64_MAX；target_boxes可超过32位。资源实体ID精确区分大小写，不因endpoint相同而合并身份。

## 方法策略与实现状态

下面由当前`src/domain/rpc_policy.cpp`生成；Read允许三角色，ManageUsers/ManageConnections/InjectFault仅管理员，EditRecipe/ControlTask/AcknowledgeAlarm为管理员或操作员。开发模式标志还需服务端配置检查。策略表已在S17接入已定义方法的运行鉴权，S18增加设备修改事务内权限复核；业务处理器是否实现需另看实际状态，不能因鉴权通过宣称任务或仿真已完成。

| 完整方法 | 权限 | 会话 | 修改 | 必需expected_version | 持久幂等设计 | 仅开发模式 |
| --- | --- | --- | --- | --- | --- | --- |
| /palletizing.v1.AuthService/Login | Read | 否 | 是 | 否 | 否 | 否 |
| /palletizing.v1.AuthService/Logout | Read | 是 | 是 | 否 | 否 | 否 |
| /palletizing.v1.AuthService/GetCurrentUser | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.UserService/ListUsers | ManageUsers | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.UserService/CreateUser | ManageUsers | 是 | 是 | 否 | 是 | 否 |
| /palletizing.v1.UserService/UpdateUser | ManageUsers | 是 | 是 | 是 | 是 | 否 |
| /palletizing.v1.RobotService/GetCapabilities | Read | 否 | 否 | 否 | 否 | 否 |
| /palletizing.v1.RobotService/ListRobots | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.RobotService/GetRobotSnapshot | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.RobotService/SubscribeRobot | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.RobotService/UpdateRobotMetadata | ManageConnections | 是 | 是 | 是 | 是 | 否 |
| /palletizing.v1.RecipeService/ListRecipes | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.RecipeService/GetRecipe | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.RecipeService/SaveRecipe | EditRecipe | 是 | 是 | 否 | 是 | 否 |
| /palletizing.v1.RecipeService/ArchiveRecipe | EditRecipe | 是 | 是 | 是 | 是 | 否 |
| /palletizing.v1.TaskService/GetTask | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.TaskService/ListTasks | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.TaskService/GetCommandResult | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.TaskService/CreateTask | ControlTask | 是 | 是 | 否 | 是 | 否 |
| /palletizing.v1.TaskService/ExecuteTaskCommand | ControlTask | 是 | 是 | 是 | 是 | 否 |
| /palletizing.v1.AlarmService/ListAlarms | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.AlarmService/AcknowledgeAlarm | AcknowledgeAlarm | 是 | 是 | 是 | 是 | 否 |
| /palletizing.v1.HistoryService/QueryEvents | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.HistoryService/QueryTelemetry | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.HistoryService/QueryAudit | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.HistoryService/QueryProduction | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.HistoryService/GetProductionStatistics | Read | 是 | 否 | 否 | 否 | 否 |
| /palletizing.v1.SimulatorService/LoadScenario | InjectFault | 是 | 是 | 否 | 是 | 是 |
| /palletizing.v1.SimulatorService/InjectFault | InjectFault | 是 | 是 | 否 | 是 | 是 |
| /palletizing.v1.SimulatorService/ClearFault | InjectFault | 是 | 是 | 是 | 是 | 是 |

SaveRecipe创建时recipe_id为空、无expected_version；编辑时recipe_id必填且expected_version=recipes.version，不能把参数版本当元数据版本。ArchiveRecipe同样使用metadata_version。User.Update使用users.version，并在安全属性变化时另提升auth_version。Task.Execute使用状态revision；Alarm.Acknowledge/ClearFault使用alarm.version；Robot.Update使用robot.version。LoadScenario要求全局串行、无活动任务，InjectFault创建/复用活动报警，无已有报警revision前置。

Login为认证例外，无MutationContext，不重放含token回执。Logout按当前会话撤销，不进入通用结果表；已撤销token再次调用返回UNAUTHENTICATED。所有其他修改类都具有MutationContext，角色、操作者不能由请求自报。

## 业务消息与使用约定

- RecipeVersion保存选定方向与完整参数；任务携带不可变快照。TaskCommand只含START/PAUSE/RESUME/CANCEL，不能客户端指定完成/失败/重启恢复。
- PalletProgress满托盘/禁用时current_layer=0、boxes_in_current_layer=0；完成整层与当前层区分。仿真加速场景显式标识，不作为性能数据。
- RobotStreamMessage为snapshot/telemetry/event/heartbeat/resync_required的oneof。遥测附带task_id（空闲为空），boot_id+sample_seq用于样本新旧判断，持久event_seq用于重放；详见安全与一致性设计。
- Task.GetCommandResult返回提交时的结果与快照，不保证等于当前任务；客户端再GetRobotSnapshot核对当前状态。
- History.QueryProduction按completed_at事件时间筛选。统计actual_boxes=completed_task_boxes+partial_task_boxes，前者按查询时任务是否COMPLETED分类，后者含运行/取消/失败任务中的实际产量；分类可能随任务终态变化，但实际总箱数不变。completed_pallets只按已实际满侧增量。终态任务数量与自然/有效耗时按任务ended_at落入区间统计，界面明确标注与箱数事件口径不同。分页明细在首批水位下保持排序稳定；跨页持续变化需要刷新，不能声称全库快照永久不变。
- CSV由客户端后台分页读取相同筛选并正确转义，不额外提供远程文件路径写接口。
- QueryAudit只返回脱敏操作字段；可按actor_id筛选不意味着可模拟该用户。登录/账号维护审计不含密码、token或KDF秘密。

## 验证边界

协议测试锁定旧字段号、30方法策略覆盖、12个带context的修改接口、服务端流方向、oneof、optional presence、64位计数及领域状态词汇。S17真实RPC测试覆盖匿名及三角色调用、伪造/重复元数据、撤权、退出、账号幂等和重启：Robot.ListRobots与Task.CreateTask匿名调用为UNAUTHENTICATED，有权限但业务未实现时为UNIMPLEMENTED，无权限为PERMISSION_DENIED。485项探针断言不等于485个业务验收用例，也不代表30方法均已业务实现。


## S18协议扩展与实施状态

RobotCapability原字段1—5保持；追加axes=6、mode=7、metadata_version=8；AxisDefinition字段axis_id=1、kind=2。GetCapabilities发现/筛选当前配置中的稳定ID并读取数据库最新标签，未知ID返回NOT_FOUND。ListRobots三角色可读，UpdateRobotMetadata仅管理员，成功修改metadata version+1并持久化SHA256幂等结果；账号变更仍用HMAC。字段号测试与S17保留探针的真实通信验证扩展兼容。

Robot.ListRobots授权后现返回真实清单；Robot.UpdateRobotMetadata授权后校验输入并执行编辑，不再返回UNIMPLEMENTED。GetRobotSnapshot与SubscribeRobot仍未实现运行状态/推流；S17历史485项断言对应当时状态，S18回归探针按新增实现调整预期，实际断言数以evidence/s18为准。分组分页绑定登记库修订，变化后要求重新分页；命令重放返回提交时结果，不能当成最新设备状态。


## S19配方实施

四个RecipeService方法已实现。新建SaveRecipe不带recipe_id/expected_version；编辑需ID及当前metadata_version，服务端插入新参数版本并递增元数据版本。Archive只递增metadata_version，不删除参数行。管理员/操作员可写，只读用户只读；归档后默认列表隐藏，历史版本可查，新任务快照来源拒绝已归档配方。

历史GetRecipe(version)的parameters/创建时间来自对应不可变参数行，name/archived/metadata_version为当前配方元数据；任务创建时的名称/参数/版本由独立快照冻结。Save/Archive使用非秘密SHA256规范指纹，版本、回执与审计同事务。列表为索引定位+LIMIT，签名游标绑定用户/页大小/归档筛选/库修订，数据改变要求重新分页。

任务快照编码辅助函数与SQL合成任务行已验证，不代表Task.Create或任务引擎实现。S17/S18原授权UNIMPLEMENTED测试按新配方实现调整为成功/输入拒绝，匿名和越权拒绝覆盖保留。


## S20查询与审计实施

QueryAudit、QueryEvents、QueryProduction已实现，三角色Read；QueryTelemetry与GetProductionStatistics尚未实现。新增特性history_audit/history_events/history_production。筛选的actor_id/request_id不授予身份；单页默认50、最大200，SQL定位+LIMIT，JSON原始载荷16KiB/行、整页预算512KiB，字节预算可能使实际条数低于page_size，始终以next_page_token判断结束。

时间[from,to)非负，缺省端点无界，相等为空，反向拒绝。ID/request_id采用1—128字节公开ASCII资源字符集，空值为不限；已存在任务与设备不匹配拒绝。返回按log_id/event_seq/生产内部rowid提交序号升序，时间仅为筛选。签名游标绑定方法/用户/筛选/页大小/首批水位，页间新记录不混入，刷新可见；当前追加写入前提下生效，未来清理/VACUUM/换库需加入代次失效，不能永久复用旧游标。

审计保存目标、主体、request_id、结果和公开前后值；账号只保存安全摘要及变化布尔值，配方保存完整公开参数。查询递归移除敏感字段，超长返回RESOURCE_EXHAUSTED，存储形态错误返回DATA_LOSS，SQL失败返回UNAVAILABLE；均附STORAGE_FAILURE业务码且不返回部分成功页。过滤不能识别任意自由文本中的秘密，生产者仍须只写允许字段。完整边界与复现命令见S20文档。


## S21任务创建与查询实施

CreateTask/GetTask/ListTasks已实现，命令与回执查询仍未实现。CreateTask指定活动设备、明确配方参数版本和左右目标，服务器在同一事务复制权威快照，写入QUEUED任务、两侧、TASK_CREATED事件、带task_id外键审计及SHA256回执。三角色读取，管理员/操作员创建；可同设备多QUEUED，启动校验在S22。终态来源仅作为同设备关系，不原地重启。新建无expected_version，重放先鉴权。

GetTask可检查expected_robot_id，快照取创建时存储值，不随配方名称/参数/归档变化；已有任务在设备移出配置后仍可查。ListTasks按task_id升序、创建时间[from,to)和规范化statuses集合筛选，默认50/最大200、512KiB预算。签名游标绑定用户/排序/筛选/页大小与聚合修订，任务/侧/运行段持久写入后需RESYNC_REQUIRED刷新；非法/跨用户游标为INVALID_ARGUMENT。server schema升级2，client仍1；协议字段号和major未变。细节、错误边界与复现见S21文档。


## S22命令与持久结果实施

ExecuteTaskCommand实现START/PAUSE/RESUME/CANCEL，管理员/操作员可执行。expected_version必需，重放在事务内鉴权之后、状态/条件检查之前；数据、运行段、事件、审计与回执同事务。模式/未恢复阻断报警只限制START/RESUME，暂停与取消允许停止任务；PAUSED仍占用设备。reason按UTF8精确编码，规范指纹复用S14 task-command-canonical-v1及黄金摘要。

GetCommandResult仅返回当前用户下CreateTask/ExecuteTaskCommand记录，其他用户或方法均NOT_FOUND。查到时外层OK，grpc_code携带原调用状态；原成功有result/task_at_commit，原业务拒绝有error。结果是提交时快照，不以当前状态重算；重启、取消后的旧START回执仍是原RUNNING版本，必须再GetTask核对。NOT_FOUND也不能排除尚在网络/队列中的原请求，重发仍用原ID。

server schema3、client1，wire字段号/major不变。运行段记录进程boot与单调锚点，暂停/取消按单调差关闭；启动前把遗留RUNNING恢复PAUSED并按已提交checkpoint关闭旧段，恢复失败不监听。周期checkpoint、实际运动/计数及客户端自动重连未实现。新增能力task_commands/task_command_results；详见S22文档。


## S23仿真与一元快照基础

GetRobotSnapshot已实现三角色授权读取，返回本次配置设备的元数据、合成轴/速度、同事务权威任务与两侧、最多64活动报警、持久server_id/进程boot_id/设备sample_seq和设备事件水位。空/非法ID拒绝，未知配置设备NOT_FOUND，坏存储/超过报警边界UNAVAILABLE，不伪造零进度。运行effective_run_ms包含开放段实时单调差；GetTask/历史回执仍是持久化段口径。

首个放箱候选等待S24确认，真实计数为0；没有生产/遥测采样持久写入。订阅边界/事件补发和客户端推流仍在S26，不能把一元快照当作完整流协议验收。新增features=robot_snapshot/simulation_motion_preview；wire字段号/major与schema不变。详细配置、模拟轴局限和复现见S23文档。


## S24生产提交与耗时口径

未新增RPC/wire字段，仍22/30实现。服务端默认在仿真周期完成后原子提交侧进度、BOX_PLACED/满托盘事件与production_records，COMMIT后发布计数确认；最后一箱自动COMPLETED。QueryProduction现可读取真实产量，SQL测试夹具的历史场景仍明确区分。Task.version仍为状态版本，普通放箱不加版本；状态变化增加，placement_seq/event_seq/sample_seq区分持久进度/事件/采样。

GetTask返回持久化段时长，已加入约1000ms周期检查点及放箱/停机命令强制检查点；GetRobotSnapshot可含开放段实时差。完成/取消/失败汇总入库，但没有新增汇总读取、FAIL、报警或Simulator RPC，统计接口仍UNIMPLEMENTED。--simulation-preview或commit_placements=false可复现S23，默认true的启用状态出现在server_ready中。新增实现能力simulation_production/task_terminal_summaries/run_checkpoints。细节见S24说明。
