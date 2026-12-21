from contextlib import closing
import json,pathlib,queue,secrets,sqlite3,subprocess,sys,tempfile,threading
server_bin,probe,evidence=sys.argv[1:];evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='历史查询 audit ') as directory:
    root=pathlib.Path(directory);database=root/'history.db';key=root/'private/keys.json';password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24)
    command=[server_bin,'--database',str(database),'--auth-key-file',str(key)]
    setup=subprocess.run(command+['--initialize-admin','history-admin'],input=json.dumps({'password':password,'display_name':'历史验证管理员'}),capture_output=True,text=True,encoding='utf-8',timeout=15)
    assert setup.returncode==0,(setup.returncode,setup.stderr)
    def stop(process):
        if process.poll() is None:process.terminate()
        try:process.wait(timeout=8)
        except subprocess.TimeoutExpired:process.kill();process.wait();raise
    def start(endpoint='127.0.0.1:0'):
        process=subprocess.Popen(command+['--listen',endpoint],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8')
        output=queue.Queue();threading.Thread(target=lambda:output.put(process.stdout.readline()),daemon=True).start()
        try:return process,json.loads(output.get(timeout=10))
        except BaseException:stop(process);raise
    def insert_record(db,n,robot,task,time):
        body=json.dumps({'safe':7,'session_token':'REDACTION_SENTINEL','nested':{'password':'REDACTION_SENTINEL','ok':True}})
        db.execute("INSERT INTO business_events(event_id,robot_id,task_id,kind,payload_json,occurred_at_ms) VALUES(?,?,?,'fixture-placement',?,?)",(f'fixture-event-{n}',robot,task,body,time))
        db.execute("INSERT INTO production_records(record_id,task_id,robot_id,side,placement_seq,box_delta,pallet_delta,completed_at_ms,event_id) VALUES(?,?,?,'LEFT',?,1,0,?,?)",(f'fixture-record-{n}',task,robot,n,time,f'fixture-event-{n}'))
    server,ready=start();scenario=None
    try:
        scenario=subprocess.Popen([probe,ready['endpoint']],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8')
        scenario.stdin.write(json.dumps({'password':password,'user_password':user_password})+'\n');scenario.stdin.flush();output=queue.Queue()
        def collect():
            for line in scenario.stdout:output.put(line)
            output.put('')
        threading.Thread(target=collect,daemon=True).start()
        def phase():
            line=output.get(timeout=35)
            if not line:
                scenario.wait(timeout=5);raise AssertionError((scenario.returncode,scenario.stderr.read()))
            return json.loads(line)
        def resume():scenario.stdin.write('resume\n');scenario.stdin.flush()
        first=phase();assert first['phase']=='fixtures_required';snapshot=first['snapshot']
        with closing(sqlite3.connect(database)) as db:
            db.execute('PRAGMA foreign_keys=ON');owner=db.execute("SELECT user_id FROM users WHERE username='history-operator'").fetchone()[0]
            for task,robot in [('task-one','robot-001'),('task-two','robot-002')]:
                db.execute("INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,created_at_ms) VALUES(?,?,?,1,?,9,'QUEUED',?,0)",(task,robot,snapshot['recipe_id'],json.dumps(snapshot),owner))
                db.execute("INSERT INTO task_pallets(task_id,side,enabled,target_layers,boxes_per_layer) VALUES(?,'LEFT',1,3,9)",(task,))
            for n,robot,task,time in [(1,'robot-001','task-one',100),(2,'robot-002','task-two',150),(3,'robot-001','task-one',199),(4,'robot-001','task-one',200)]:insert_record(db,n,robot,task,time)
            db.commit()
        resume();assert phase()['phase']=='append_required'
        with closing(sqlite3.connect(database)) as db:
            db.execute('PRAGMA foreign_keys=ON');insert_record(db,5,'robot-001','task-one',120);db.commit()
        resume();assert phase()['phase']=='restart_required';stop(server);server,ready=start(ready['endpoint']);resume();scenario.stdin.close();report=phase();assert report['phase']=='complete' and report['checks']>=80;assert scenario.wait(timeout=5)==0,scenario.stderr.read()
    finally:
        if scenario is not None and scenario.poll() is None:scenario.kill();scenario.wait()
        stop(server)
    with closing(sqlite3.connect(database)) as db:
        assert db.execute('PRAGMA integrity_check').fetchone()[0]=='ok';assert not db.execute('PRAGMA foreign_key_check').fetchall()
        assert db.execute('SELECT count(*) FROM production_records').fetchone()[0]==5
        for request in ['robot-history','recipe-history','user-history']:
            assert db.execute('SELECT count(*) FROM operation_logs WHERE request_id=?',(request,)).fetchone()[0]==1
        user_audit=json.loads(db.execute("SELECT before_after_json FROM operation_logs WHERE request_id='user-history'").fetchone()[0]);assert user_audit['before']['version']=='1' and user_audit['after']['version']=='2'
        for (value,) in db.execute('SELECT before_after_json FROM operation_logs'):
            assert password not in value and user_password not in value and 'password_hash' not in value and 'salt' not in value
    for path in root.glob('*.jsonl*'):
        raw=path.read_text(encoding='utf-8');assert password not in raw and user_password not in raw
report.update({'checks_description':['real RPC mutations traced by authenticated actor, target and request_id; public before/after values and safe user flags','all three roles read; anonymous/forged/revoked/disabled sessions rejected','time [from,to), robot/task separation, event lower bound, cursor binding and tamper rejection','interleaved SQL fixture appends excluded by event/production page watermarks; fresh query includes them; restart preserves sessions, audit and cursor','SQLite integrity and foreign keys; five production rows are SQL fixtures, task engine not implemented'],'task_engine_implemented':False,'ready':ready})
(evidence/'history.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))
