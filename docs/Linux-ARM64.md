# Linux ARM64 使用说明

适用于 Ubuntu 24.04 ARM64 桌面，包括平板上运行的同架构 Ubuntu。需要图形桌面和系统动态库。该程序不能直接装到 Android 中。

安装运行依赖，解压后进入 palletizing-linux-arm64 目录。

~~~bash
sudo apt update
sudo apt install python3 libqt6charts6 libqt6sql6-sqlite qt6-qpa-plugins libgrpc++1.51t64 libprotobuf32t64 libssl3t64
tar -xzf palletizing-linux-arm64.tar.gz
cd palletizing-linux-arm64
data="$HOME/.local/share/palletizing-demo"
mkdir -p "$data"
# 首次空库初始化，交互输入至少 12 个字符的口令
python3 initialize-admin.py --server bin/palletizing_server --database "$data/server.db" --auth-key-file "$data/private/auth-keys.json" --username demo-admin
./bin/palletizing_server --data-dir "$data" --database "$data/server.db" --auth-key-file "$data/private/auth-keys.json" --listen 127.0.0.1:50051
~~~

再次启动时跳过初始化。看到 server_ready 后，在发布目录另开终端执行以下命令。

~~~bash
./bin/palletizing_client --endpoint 127.0.0.1:50051 --database "$HOME/.local/share/palletizing-demo/client.db"
~~~

使用 demo-admin 登录，刷新遥测和报警。空库需先通过服务接口创建配方和任务，界面可以控制已有任务。退出客户端后在服务端按 Ctrl+C。此版本仅支持本机回环。
