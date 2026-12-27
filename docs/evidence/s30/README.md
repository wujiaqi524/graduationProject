# S30 专项回归证据

本目录记录 S30 第三项专项回归。测试在 WSL 构建目录 `/home/zx/graduationProject/build/wsl-debug` 执行，未使用正式运行数据库、密钥或 token。

执行命令：

```bash
ctest --test-dir build/wsl-debug --output-on-failure \
  -R 'authentication_rpc_process|task_command_rpc_process|simulation_rpc_process|production_rpc_process'
```

结果为 4/4 通过，总耗时 12.50 秒。专项覆盖三角色权限矩阵、匿名和撤权拒绝、两客户端启动竞争、100 次顺序重复指令、12 路并发重复指令、服务端强制结束后的暂停恢复、实际生产回滚、已提交计数恢复、重复放箱去重、SQLite 完整性检查和外键检查。

边界仍保留。该专项没有执行 30 秒客户端断线、事件补发、TLS/局域网、Windows 干净部署或 8 小时稳定性实验。
