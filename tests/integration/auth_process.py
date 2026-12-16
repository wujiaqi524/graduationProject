from contextlib import closing
import hashlib,json,os,pathlib,queue,secrets,sqlite3,subprocess,sys,tempfile,threading
server_bin,probe,evidence=sys.argv[1:]
evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
checks=[]
with tempfile.TemporaryDirectory(prefix="账号与会话 ") as directory:
    root=pathlib.Path(directory);dbpath=root/"服务端.db";keypath=root/"private/auth-keys.json"
    admin_password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24);changed_password=secrets.token_urlsafe(24)
    command=[server_bin,"--database",str(dbpath),"--auth-key-file",str(keypath)]
    setup=subprocess.run(command+["--initialize-admin","admin-case"],input=json.dumps({"password":admin_password,"display_name":"初始管理员"}),capture_output=True,text=True,encoding="utf-8",timeout=15)
    assert setup.returncode==0,(setup.returncode,setup.stdout,setup.stderr)
    assert json.loads(setup.stdout)["event"]=="administrator_initialized"
    repeated=subprocess.run(command+["--initialize-admin","another"],input="{}",capture_output=True,text=True,encoding="utf-8",timeout=12)
    assert repeated.returncode==6 and "ALREADY_INITIALIZED" in repeated.stderr and not repeated.stdout
    with closing(sqlite3.connect(dbpath)) as db:
        stored,salt,iterations=db.execute("SELECT password_hash,salt,kdf_iterations FROM users").fetchone()
        assert len(salt)>=16 and iterations>=600000 and stored==hashlib.pbkdf2_hmac("sha256",admin_password.encode(),salt,iterations)
    checks.append("one-time local initialization, non-default credentials, private keyring, independent Python PBKDF2 check")
    def start(endpoint):
        process=subprocess.Popen(command+["--listen",endpoint],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8")
        lines=queue.Queue();threading.Thread(target=lambda:lines.put(process.stdout.readline()),daemon=True).start()
        ready=json.loads(lines.get(timeout=10));assert ready["auth_initialized"] is True
        return process,ready
    def stop(process):
        if process.poll() is None:process.terminate()
        try:process.wait(timeout=8)
        except subprocess.TimeoutExpired:process.kill();process.wait();raise
        return process.stderr.read()
    server,ready=start("127.0.0.1:0");scenario=None;stderr=[]
    try:
        scenario=subprocess.Popen([probe,ready["endpoint"]],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8")
        scenario.stdin.write(json.dumps({"admin_password":admin_password,"user_password":user_password,"changed_password":changed_password})+"\n");scenario.stdin.flush()
        lines=queue.Queue()
        def collect():
            for line in scenario.stdout:lines.put(line)
            lines.put("")
        threading.Thread(target=collect,daemon=True).start()
        first=lines.get(timeout=40)
        if not first:
            scenario.wait(timeout=5);raise AssertionError((scenario.returncode,scenario.stderr.read()))
        assert json.loads(first)["phase"]=="restart_required"
        stderr.append(stop(server));server,ready=start(ready["endpoint"])
        scenario.stdin.write("resume\n");scenario.stdin.flush();scenario.stdin.close()
        last=lines.get(timeout=20);assert last,(scenario.poll(),scenario.stderr.read())
        result=json.loads(last);assert result["phase"]=="complete" and result["checks"]>=100
        assert scenario.wait(timeout=5)==0,scenario.stderr.read()
    finally:
        if scenario is not None and scenario.poll() is None:scenario.kill();scenario.wait()
        stderr.append(stop(server))
    checks.append("real RPC matrix for three roles and anonymous access, forged metadata, user mutations, revocation, logout, restart session and replay")
    with closing(sqlite3.connect(dbpath)) as db:
        assert db.execute("PRAGMA integrity_check").fetchone()[0]=="ok"
        assert db.execute("SELECT count(*) FROM users").fetchone()[0]==3
        assert db.execute("SELECT count(*) FROM sessions WHERE length(token_hash)<>32").fetchone()[0]==0
        assert db.execute("SELECT count(*) FROM command_results WHERE payload_hash_algorithm<>'HMAC-SHA256' OR payload_hash_key_id IS NULL").fetchone()[0]==0
        assert db.execute("SELECT count(*) FROM operation_logs WHERE action='USER_CREATE' AND request_id='create-operator'").fetchone()[0]==1
        for table,column in [("operation_logs","before_after_json"),("command_results","result_body")]:
            for (value,) in db.execute(f"SELECT {column} FROM {table}"):
                raw=value if isinstance(value,bytes) else value.encode()
                for secret in [admin_password,user_password,changed_password]:assert secret.encode() not in raw
    for secret in [admin_password,user_password,changed_password]:
        assert secret not in setup.stdout+setup.stderr+"".join(stderr)
        for path in root.glob("*.jsonl*"):assert secret not in path.read_text(encoding="utf-8")
    checks.append("SQLite integrity, token hashes only, HMAC key IDs, one audit per replayed create, no passwords in audit/results/logs")
    keypath.unlink()
    missing=subprocess.run(command+["--listen","127.0.0.1:0","--run-for-ms","100"],capture_output=True,text=True,encoding="utf-8",timeout=12)
    assert missing.returncode==6 and "KEY_FAILURE" in missing.stderr and not missing.stdout
    checks.append("missing key after initialization prevents startup; no silent regeneration")
(evidence/"authentication.json").write_text(json.dumps({"checks":checks,"rpc_assertions":result["checks"],"ready":ready},ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
print(json.dumps({"checks":checks,"rpc_assertions":result["checks"]},ensure_ascii=False))
