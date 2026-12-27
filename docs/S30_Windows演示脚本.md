# Windows 演示脚本

本脚本用于最终答辩演示的单机回环模式。当前程序的回环模式使用明文 gRPC，只在演示机本地使用。局域网演示必须先完成 S29 TLS credentials 和证书校验，不能直接把本脚本的地址改成局域网地址。

## 1. 生成发布目录

在 Visual Studio Developer PowerShell 中执行：

```powershell
Set-Location D:\graduationProject
.\packaging\package.ps1 `
  -BuildDir D:\graduationProject-deps\build\product-debug `
  -OutputDir D:\demo\palletizing-monitor-windows `
  -QtBin C:\Qt\6.8.3\msvc2022_64\bin
```

发布目录只放程序、示例配置、迁移和文档。运行数据库、密钥、日志和导出文件放在发布目录外。

## 2. 初始化和启动服务端

```powershell
$release = 'D:\demo\palletizing-monitor-windows'
$runtime = 'D:\demo\palletizing-runtime'
New-Item -ItemType Directory -Force $runtime | Out-Null

$adminJson = '{"password":"答辩临时口令","display_name":"答辩管理员"}'
$adminJson |
  & "$release\bin\palletizing_server.exe" --initialize-admin demo-admin

& "$release\bin\palletizing_server.exe" `
  --config "$release\config\examples\multi-robot-server.json" `
  --data-dir $runtime
```

服务端输出 `server_ready` 后记录其中的 `endpoint`。演示时使用 `127.0.0.1` 回环地址，避免把明文服务暴露到网络。

## 3. 启动客户端和演示顺序

在第二个 PowerShell 窗口执行，其中 `<endpoint>` 替换为服务端输出地址：

```powershell
& "$release\bin\palletizing_client.exe" --endpoint '<endpoint>'
```

演示顺序固定为登录、查看机器人状态和速度、刷新报警、刷新遥测统计、刷新任务历史、选择任务执行启动/暂停/继续/取消、导出生产/任务/报警 CSV。每一步完成后保存一张截图，文件名使用 `01-login.png`、`02-robot.png`、`03-alarm.png`、`04-telemetry.png`、`05-task.png`、`06-export.png`。

## 4. 结束和材料归档

退出客户端后停止服务端，复制服务端 JSONL 日志、三类 CSV、版本号和截图到独立证据目录。版本号使用：

```powershell
git -C D:\graduationProject rev-parse HEAD
git -C D:\graduationProject log -1 --format='%h %s'
```

不得归档口令、token、私钥或运行数据库。证据目录应同时记录 Windows 版本、Qt 版本、构建目录、执行时间和是否使用 TLS。

## 当前执行边界

脚本和材料清单已固化，发布目录脚本已有 WSL 静态验证。当前会话没有 Windows 主机，因此没有把 Windows 原生打包、客户端演示截图、视频或局域网 TLS 运行写成已完成。
