import pathlib, subprocess, sys, tempfile
probe = sys.argv[1]
with tempfile.TemporaryDirectory(prefix="毕业设计 SQLite ") as temp:
    db = str(pathlib.Path(temp) / "缓存.db")
    def run(mode, key, value, success=True):
        p = subprocess.run([probe, mode, db, key, value], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=5)
        assert (p.returncode == 0) == success, (p.returncode, p.stdout, p.stderr)
        return p
    run("write", "device", "机器人一号，持久化验证")
    assert run("read", "device", "机器人一号，持久化验证").stdout.strip() == "机器人一号，持久化验证"
    run("write", "device", "机器人二号")
    run("read", "device", "机器人二号")
    run("read", "missing", "", False)
    bad = subprocess.run([probe, "write", str(pathlib.Path(temp)/"missing"/"x.db"), "k", "v"], capture_output=True, timeout=5)
    assert bad.returncode != 0
print("PASS: distinct processes write/reopen/read/upsert UTF-8 values; missing key and unwritable path rejected")
