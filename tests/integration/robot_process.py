from contextlib import closing
import hashlib,json,pathlib,queue,secrets,sqlite3,struct,subprocess,sys,tempfile,threading
server_bin,rpc_probe,caps_probe,evidence=sys.argv[1:]
evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
checks=[]
with tempfile.TemporaryDirectory(prefix="多机器人 registry ") as directory:
    root=pathlib.Path(directory);cfg=root/"server.json";database=root/"robots.db";key=root/"private/auth-keys.json"
    robots=[{"robot_id":"robot-gamma","name":"仿真三号","group":"产线A","mode":"MAINTENANCE","axes":[{"axis_id":"slide-c","kind":"LINEAR_MM"}]},
            {"robot_id":"robot-alpha","name":"仿真一号","group":"产线A","mode":"AUTO","axes":[{"axis_id":"joint-1","kind":"ROTARY_DEG"},{"axis_id":"joint-2","kind":"ROTARY_DEG"}]},
            {"robot_id":"robot-beta","name":"仿真二号","group":"产线B","mode":"MANUAL","axes":[{"axis_id":"slide-b","kind":"LINEAR_MM"},{"axis_id":"turn-b","kind":"ROTARY_DEG"}]}]
    config={"listen":"127.0.0.1:0","database":str(database),"data_directory":str(root),"auth_key_file":str(key),"robots":robots}
    def save(value):cfg.write_text(json.dumps(value,ensure_ascii=False),encoding="utf-8")
    save(config);command=[server_bin,"--config",str(cfg)]
    password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24)
    setup=subprocess.run(command+["--initialize-admin","robot-admin"],input=json.dumps({"password":password,"display_name":"注册验证管理员"}),capture_output=True,text=True,encoding="utf-8",timeout=15)
    assert setup.returncode==0,(setup.returncode,setup.stderr)
    def stop(process):
        if process.poll() is None:process.terminate()
        try:process.wait(timeout=8)
        except subprocess.TimeoutExpired:process.kill();process.wait();raise
    def start(endpoint="127.0.0.1:0"):
        process=subprocess.Popen(command+["--listen",endpoint],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8")
        lines=queue.Queue();threading.Thread(target=lambda:lines.put(process.stdout.readline()),daemon=True).start()
        try:
            ready=json.loads(lines.get(timeout=10));return process,ready
        except BaseException:
            stop(process);raise
    server,ready=start();probe=None
    try:
        assert ready["robots"]==3
        probe=subprocess.Popen([rpc_probe,ready["endpoint"]],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8")
        probe.stdin.write(json.dumps({"password":password,"user_password":user_password})+"\n");probe.stdin.flush()
        lines=queue.Queue()
        def collect():
            for line in probe.stdout:lines.put(line)
            lines.put("")
        threading.Thread(target=collect,daemon=True).start()
        first=lines.get(timeout=40)
        if not first:
            probe.wait(timeout=5);raise AssertionError((probe.returncode,probe.stderr.read()))
        assert json.loads(first)["phase"]=="restart_required"
        stop(server)
        # Reordering and changing seed labels must not replace edited metadata.
        config["robots"]=list(reversed(robots))
        for robot in config["robots"]:robot["name"]="新的种子名称";robot["group"]="新的种子分组"
        save(config);server,ready=start(ready["endpoint"]);probe.stdin.write("resume\n");probe.stdin.flush();probe.stdin.close()
        last=lines.get(timeout=20);assert last,(probe.poll(),probe.stderr.read())
        report=json.loads(last);assert report["phase"]=="complete" and report["checks"]>50
        assert probe.wait(timeout=5)==0,probe.stderr.read()
    finally:
        if probe is not None and probe.poll() is None:probe.kill();probe.wait()
        stop(server)
    checks.append("three configured IDs, axis kinds/modes, identity mismatch, role checks, grouped pagination, 12 concurrent replays, two concurrent version edits, restart persistence")
    with closing(sqlite3.connect(database)) as db:
        assert db.execute("PRAGMA integrity_check").fetchone()[0]=="ok"
        versions=dict(db.execute("SELECT robot_id,version FROM robots"));assert versions=={"robot-alpha":4,"robot-beta":1,"robot-gamma":1}
        assert db.execute("SELECT count(*) FROM users").fetchone()[0]==3
        assert db.execute("SELECT count(*) FROM operation_logs WHERE request_id='meta-once' AND robot_id='robot-alpha'").fetchone()[0]==1
        algorithm,key_id,digest=db.execute("SELECT payload_hash_algorithm,payload_hash_key_id,payload_hash FROM command_results WHERE request_id='meta-once'").fetchone()
        assert algorithm=="SHA256" and key_id is None
        def frame(value):
            value=value.encode();return struct.pack('>Q',len(value))+value
        canonical=b''.join(map(frame,["palletizing.robot-metadata.v1","/palletizing.v1.RobotService/UpdateRobotMetadata","robot-alpha",'一号, "改名"',"装配 B"]))+struct.pack('>QQ',1,1)
        assert hashlib.sha256(canonical).digest()==digest
        assert db.execute("SELECT count(*) FROM command_results WHERE method LIKE '%UserService%' AND (payload_hash_algorithm<>'HMAC-SHA256' OR payload_hash_key_id IS NULL)").fetchone()[0]==0
        for table,column in [("operation_logs","before_after_json"),("command_results","result_body")]:
            for (value,) in db.execute(f"SELECT {column} FROM {table}"):
                raw=value if isinstance(value,bytes) else value.encode()
                assert password.encode() not in raw and user_password.encode() not in raw
    checks.append("one effective metadata audit, SHA256 canonical golden check, cross-method ID collision, HMAC user records retained, no credentials in results")
    # Invalid nested fields are rejected before initialization/listening.
    variants=[]
    single=dict(config,robots=config["robots"][:1]);variants.append(single)
    duplicate=dict(config,robots=[config["robots"][0],config["robots"][0]]);variants.append(duplicate)
    invalid=json.loads(json.dumps(config));invalid["robots"][0]["axes"][0]["kind"]="RADIANS";variants.append(invalid)
    invalid=json.loads(json.dumps(config));invalid["robots"][0]["password"]="NEVER_ECHO_SECRET";variants.append(invalid)
    for value in variants:
        save(value);p=subprocess.run(command,capture_output=True,text=True,encoding="utf-8",timeout=10)
        assert p.returncode==2 and "INVALID_CONFIGURATION" in p.stderr and not p.stdout and "NEVER_ECHO_SECRET" not in p.stderr
    # Registration of a new ID before discovering a hardware mismatch must roll back.
    mismatch=json.loads(json.dumps(config));extra=json.loads(json.dumps(mismatch["robots"][0]));extra["robot_id"]="must-roll-back"
    mismatch["robots"].insert(0,extra)
    for robot in mismatch["robots"]:
        if robot["robot_id"]=="robot-alpha":robot["mode"]="MAINTENANCE"
    save(mismatch);p=subprocess.run(command,capture_output=True,text=True,encoding="utf-8",timeout=10)
    assert p.returncode==3 and "hardware configuration differs" in p.stderr and not p.stdout
    with closing(sqlite3.connect(database)) as db:assert db.execute("SELECT count(*) FROM robots").fetchone()[0]==3
    checks.append("strict nested configuration and atomic registry conflict rollback")
    # Inactive IDs remain in SQLite for history, but cannot be discovered at this endpoint.
    inactive=json.loads(json.dumps(config));inactive["robots"]=[x for x in inactive["robots"] if x["robot_id"]!="robot-alpha"];save(inactive)
    server,inactive_ready=start()
    try:
        p=subprocess.run([caps_probe,"--endpoint",inactive_ready["endpoint"]],capture_output=True,text=True,encoding="utf-8",timeout=5)
        assert p.returncode==0 and [x["robot_id"] for x in json.loads(p.stdout)["robots"]]==["robot-beta","robot-gamma"]
        p=subprocess.run([caps_probe,"--endpoint",inactive_ready["endpoint"],"--robot-id","robot-alpha"],capture_output=True,text=True,encoding="utf-8",timeout=5)
        assert p.returncode==1 and json.loads(p.stdout)["grpc_code"]==5
    finally:stop(server)
    with closing(sqlite3.connect(database)) as db:
        assert db.execute("SELECT count(*) FROM robots").fetchone()[0]==3
        # Synthetic SQL fixture only; no task engine has been implemented in S18.
        owner=db.execute("SELECT user_id FROM users WHERE username='robot-admin'").fetchone()[0]
        db.execute("PRAGMA foreign_keys=ON")
        db.execute("INSERT INTO recipes(recipe_id,name,latest_version,created_at_ms) VALUES('fixture','fixture',1,0)")
        db.execute("INSERT INTO recipe_versions VALUES('fixture',1,1,1,1,1,1,1,1,1,10,0,0)")
        db.execute("INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,created_at_ms,started_at_ms) VALUES('active-fixture','robot-alpha','fixture',1,'{}',1,'RUNNING',?,0,0)",(owner,));db.commit()
    p=subprocess.run(command,capture_output=True,text=True,encoding="utf-8",timeout=10)
    assert p.returncode==3 and "Cannot remove a robot with an active task" in p.stderr and not p.stdout
    checks.append("inactive registry rows retained, identity mismatch rejected, SQL active-task fixture blocks omission")
    for path in root.glob("*.jsonl*"):
        value=path.read_text(encoding="utf-8");assert password not in value and user_password not in value
(evidence/"robots.json").write_text(json.dumps({"checks":checks,"rpc_assertions":report["checks"],"ready":ready,"versions":versions},ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
print(json.dumps({"checks":checks,"rpc_assertions":report["checks"]},ensure_ascii=False))
