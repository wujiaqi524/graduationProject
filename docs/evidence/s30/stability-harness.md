# 稳定性实验入口

新增 `tools/stability_experiment.py` 和 `bash scripts/dev.sh stability`。入口按迭代启动隔离的真实业务闭环，记录每轮耗时、产量行数、重启恢复结果、子进程 CPU 时间、峰值常驻内存和错误数。

短时校验示例：

```bash
bash scripts/dev.sh stability --duration-seconds 20 --sample-interval-seconds 1
```

八小时实验示例：

```bash
bash scripts/dev.sh stability --duration-seconds 28800 --sample-interval-seconds 5
```

每轮使用临时数据库，结束后自动删除。因此报告将数据库大小标为不可用，并说明原因。该入口和短时校验不能替代实际八小时结果，正式长跑完成后应保留生成的 JSON 原始文件。
