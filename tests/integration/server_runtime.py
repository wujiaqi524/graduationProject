from contextlib import closing
import json, pathlib, sqlite3, subprocess, sys, tempfile
server, probe, evidence = sys.argv[1:]
evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
checks=[]
with tempfile.TemporaryDirectory(prefix="基础设施 config ") as folder:
    root=pathlib.Path(folder)
    cfg=root/"server.json"
    cfg.write_text(json.dumps({"listen":"127.0.0.1:0","data_directory":"数据","database":"server.db","log_file":"日志/server.jsonl","run_for_ms":250}),encoding="utf-8")
    p=subprocess.run([server,"--config",str(cfg)],capture_output=True,text=True,encoding="utf-8",timeout=12)
    assert p.returncode==0,(p.returncode,p.stdout,p.stderr)
    ready=json.loads(p.stdout.strip())
    assert ready["event"]=="server_ready" and ready["schema_version"]==4 and ready["journal_mode"]=="wal"
    with closing(sqlite3.connect(root/"数据/server.db")) as db:
        assert db.execute("PRAGMA integrity_check").fetchone()[0]=="ok"
        assert db.execute("select value from bootstrap_settings where key='server_version'").fetchone()[0]=="0.1.0"
    logs=[json.loads(x) for x in (root/"数据/日志/server.jsonl").read_text(encoding="utf-8").splitlines()]
    assert [x["event"] for x in logs]==["server_starting","server_ready","server_stopped"]
    for field in ("platform_os", "platform_arch", "pointer_bits"):
        assert logs[1]["fields"][field] == ready[field]
    if sys.platform == "win32":
        assert (ready["platform_os"],ready["platform_arch"],ready["pointer_bits"]) == ("Windows","x86_64",64)
    checks.append("relative config/data/log paths, durable writer startup, readiness, graceful auto shutdown, SQLite reopen")
    for content,expected in [({"unknown_password":"SECRET_MUST_NOT_LEAK"},"INVALID_CONFIGURATION"),
                             ({"listen":"0.0.0.0:40000"},"INVALID_CONFIGURATION"),
                             ({"db_queue_capacity":False},"INVALID_CONFIGURATION")]:
        cfg.write_text(json.dumps(content),encoding="utf-8")
        p=subprocess.run([server,"--config",str(cfg)],capture_output=True,text=True,encoding="utf-8",timeout=8)
        assert p.returncode==2 and not p.stdout
        assert json.loads(p.stderr.strip())["error_code"]==expected
        assert "SECRET_MUST_NOT_LEAK" not in p.stderr
    checks.append("invalid config rejected before listening without secret echo")
    blocker=root/"blocked";blocker.write_text("user data",encoding="utf-8")
    p=subprocess.run([server,"--database",str(blocker/"cannot.db")],capture_output=True,text=True,encoding="utf-8",timeout=8)
    assert p.returncode==3 and "DATA_DIRECTORY_UNWRITABLE" in p.stderr and blocker.read_text()=="user data"
    # A client DB must not be adopted as a server DB; preserve its version and application id.
    bad=root/"client.db"
    with closing(sqlite3.connect(bad)) as db:
        db.execute(f"PRAGMA application_id={0x4750434c}");db.execute("PRAGMA user_version=1");db.commit()
    p=subprocess.run([server,"--database",str(bad)],capture_output=True,text=True,encoding="utf-8",timeout=8)
    assert p.returncode==3 and "STORAGE_FAILURE" in p.stderr and not p.stdout
    with closing(sqlite3.connect(bad)) as db:
        assert db.execute("PRAGMA application_id").fetchone()[0]==0x4750434c
        assert db.execute("PRAGMA user_version").fetchone()[0]==1
        assert db.execute("PRAGMA journal_mode").fetchone()[0]=="delete"
    checks.append("unwritable data path and database kind errors prevent readiness")
(evidence/"server-runtime.json").write_text(json.dumps({"checks":checks,"ready":ready},ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
print(json.dumps(checks,ensure_ascii=False))
