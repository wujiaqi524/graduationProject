from contextlib import closing
import hashlib,json,pathlib,queue,secrets,sqlite3,struct,subprocess,sys,tempfile,threading
server_bin,probe,v1_schema,evidence=sys.argv[1:];evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='任务快照 task ') as directory:
    root=pathlib.Path(directory);database=root/'tasks.db';key=root/'private/keys.json';password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24)
    text=pathlib.Path(v1_schema).read_text(encoding='utf-8').replace('\r\n','\n');statements=[part.strip() for part in text.split('-- @statement\n') if part.strip()];digest=hashlib.sha256()
    for statement in statements:
        raw=statement.encode();digest.update(str(len(raw)).encode()+b':'+raw)
    old_checksum=digest.hexdigest()
    with closing(sqlite3.connect(database)) as db:
        db.execute('PRAGMA foreign_keys=ON');db.executescript(text)
        db.execute('CREATE TABLE schema_migrations (version INTEGER PRIMARY KEY,name TEXT NOT NULL,checksum TEXT NOT NULL,applied_at_ms INTEGER NOT NULL) STRICT')
        db.execute("INSERT INTO schema_migrations VALUES(1,'server_initial',?,0)",(old_checksum,));db.execute("INSERT INTO bootstrap_settings VALUES('v1-marker','preserved')");db.execute(f'PRAGMA application_id={0x47505356}');db.execute('PRAGMA user_version=1');db.commit()
    command=[server_bin,'--database',str(database),'--auth-key-file',str(key)]
    setup=subprocess.run(command+['--initialize-admin','task-admin'],input=json.dumps({'password':password,'display_name':'任务验证管理员'}),capture_output=True,text=True,encoding='utf-8',timeout=15)
    assert setup.returncode==0,(setup.returncode,setup.stderr)
    def stop(process):
        if process.poll() is None:process.terminate()
        try:process.wait(timeout=8)
        except subprocess.TimeoutExpired:process.kill();process.wait();raise
    def start(endpoint='127.0.0.1:0'):
        process=subprocess.Popen(command+['--listen',endpoint],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8');output=queue.Queue();threading.Thread(target=lambda:output.put(process.stdout.readline()),daemon=True).start()
        try:return process,json.loads(output.get(timeout=10))
        except BaseException:stop(process);raise
    server,ready=start();scenario=None
    try:
        assert ready['schema_version']==4
        scenario=subprocess.Popen([probe,ready['endpoint']],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8');scenario.stdin.write(json.dumps({'password':password,'user_password':user_password})+'\n');scenario.stdin.flush();output=queue.Queue()
        def collect():
            for line in scenario.stdout:output.put(line)
            output.put('')
        threading.Thread(target=collect,daemon=True).start()
        def phase(timeout):
            line=output.get(timeout=timeout)
            if not line:
                scenario.wait(timeout=5);raise AssertionError((scenario.returncode,scenario.stderr.read()))
            return json.loads(line)
        first=phase(50);assert first['phase']=='restart_required';task_id=first['first_task_id'];recipe_id=first['recipe_id']
        with closing(sqlite3.connect(database)) as db:snapshot=db.execute('SELECT recipe_snapshot_json FROM tasks WHERE task_id=?',(task_id,)).fetchone()[0]
        stop(server);server,ready=start(ready['endpoint']);scenario.stdin.write('resume\n');scenario.stdin.flush();scenario.stdin.close();report=phase(20);assert report['phase']=='complete' and report['checks']>=90;assert scenario.wait(timeout=5)==0,scenario.stderr.read()
    finally:
        if scenario is not None and scenario.poll() is None:scenario.kill();scenario.wait()
        stop(server)
    with closing(sqlite3.connect(database)) as db:
        assert db.execute('PRAGMA integrity_check').fetchone()[0]=='ok' and not db.execute('PRAGMA foreign_key_check').fetchall()
        assert db.execute('PRAGMA user_version').fetchone()[0]==4 and db.execute('SELECT count(*) FROM schema_migrations').fetchone()[0]==4
        assert db.execute('SELECT checksum FROM schema_migrations WHERE version=1').fetchone()[0]==old_checksum
        assert db.execute("SELECT value FROM bootstrap_settings WHERE key='v1-marker'").fetchone()[0]=='preserved'
        assert db.execute('SELECT count(*) FROM tasks').fetchone()[0]==5 and db.execute('SELECT count(*) FROM task_pallets').fetchone()[0]==10
        assert db.execute("SELECT count(*) FROM tasks WHERE status='QUEUED'").fetchone()[0]==5 and db.execute('SELECT count(*) FROM production_records').fetchone()[0]==0
        assert db.execute("SELECT value FROM bootstrap_settings WHERE key='tasks_revision'").fetchone()[0]=='15'
        assert db.execute('SELECT recipe_snapshot_json FROM tasks WHERE task_id=?',(task_id,)).fetchone()[0]==snapshot
        frozen=json.loads(snapshot);assert frozen['name']=='任务快照,"原始"' and frozen['parameters']['boxes_per_layer']==9
        assert db.execute("SELECT count(*) FROM business_events WHERE kind='TASK_CREATED'").fetchone()[0]==5
        assert db.execute("SELECT count(*) FROM operation_logs WHERE request_id='task-first' AND task_id=?",(task_id,)).fetchone()[0]==1
        owner=db.execute("SELECT user_id FROM users WHERE username='task-operator'").fetchone()[0]
        def frame(value):
            raw=value.encode();return struct.pack('>Q',len(raw))+raw
        canonical=b''.join(map(frame,['palletizing.task-create.v1','/palletizing.v1.TaskService/CreateTask','robot-001',recipe_id]))+struct.pack('>QQQQQ',1,1,3,1,2)+frame('')
        assert db.execute("SELECT payload_hash FROM command_results WHERE user_id=? AND request_id='task-first'",(owner,)).fetchone()[0]==hashlib.sha256(canonical).digest()
        assert db.execute("SELECT count(*) FROM command_results WHERE method='/palletizing.v1.TaskService/CreateTask' AND grpc_code=0").fetchone()[0]==5
        # This no-op compiled against the broken v1 trigger previously failed. Real targets remain immutable.
        db.execute('UPDATE task_pallets SET task_id=task_id,side=side,enabled=enabled,target_layers=target_layers,boxes_per_layer=boxes_per_layer WHERE task_id=?',(task_id,));db.rollback()
        for table,column in [('operation_logs','before_after_json'),('business_events','payload_json'),('command_results','result_body')]:
            for (value,) in db.execute(f'SELECT {column} FROM {table}'):
                raw=value if isinstance(value,bytes) else value.encode();assert password.encode() not in raw and user_password.encode() not in raw
    for path in root.glob('*.jsonl*'):
        raw=path.read_text(encoding='utf-8');assert password not in raw and user_password not in raw
report.update({'checks_description':['v1 schema fixture upgraded by real server to v2; original checksum and marker preserved','five tasks created through real RPC only; ten pallet rows, five creation events, audit and SHA256 receipt checked independently','12 concurrent replays have one creation effect; illegal targets, archived recipe, source state, role and session rejection','task snapshot unchanged after recipe edit/archive and restart; new task uses selected version; bounded signed list with filters and revision invalidation','tasks remain QUEUED; no motion/production; this scenario does not exercise task commands'],'task_commands_exercised':False,'business_task_rows_from_sql_fixture':False,'schema_v1_fixture_used':True,'ready':ready})
(evidence/'tasks.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))
