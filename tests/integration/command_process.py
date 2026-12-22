from contextlib import closing
import hashlib,json,pathlib,queue,secrets,sqlite3,struct,subprocess,sys,tempfile,threading,time
server_bin,probe,evidence=sys.argv[1:];evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='任务命令 command ') as directory:
    root=pathlib.Path(directory);database=root/'commands.db';key=root/'private/keys.json';password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24)
    command=[server_bin,'--simulation-preview','--database',str(database),'--auth-key-file',str(key)]
    setup=subprocess.run(command+['--initialize-admin','commands-admin'],input=json.dumps({'password':password,'display_name':'命令验证管理员'}),capture_output=True,text=True,encoding='utf-8',timeout=15);assert setup.returncode==0,(setup.returncode,setup.stderr)
    def stop(process):
        if process.poll() is None:process.terminate()
        try:process.wait(timeout=8)
        except subprocess.TimeoutExpired:process.kill();process.wait();raise
    def start(endpoint='127.0.0.1:0'):
        p=subprocess.Popen(command+['--listen',endpoint],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8');q=queue.Queue();threading.Thread(target=lambda:q.put(p.stdout.readline()),daemon=True).start()
        try:return p,json.loads(q.get(timeout=10))
        except BaseException:stop(p);raise
    server,ready=start();scenario=None
    try:
        assert ready['schema_version']==4
        scenario=subprocess.Popen([probe,ready['endpoint']],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8');scenario.stdin.write(json.dumps({'password':password,'user_password':user_password})+'\n');scenario.stdin.flush();output=queue.Queue()
        def collect():
            for line in scenario.stdout:output.put(line)
            output.put('')
        threading.Thread(target=collect,daemon=True).start()
        def phase():
            line=output.get(timeout=50)
            if not line:
                scenario.wait(timeout=5);raise AssertionError((scenario.returncode,scenario.stderr.read()))
            return json.loads(line)
        def resume():scenario.stdin.write('resume\n');scenario.stdin.flush()
        assert phase()['phase']=='mode_alarm_required'
        with closing(sqlite3.connect(database)) as db:
            db.execute('PRAGMA foreign_keys=ON');db.execute("UPDATE robots SET mode='MANUAL' WHERE robot_id='robot-002'");now=int(time.time()*1000)
            db.execute("INSERT INTO alarms(alarm_id,robot_id,code,severity,blocking,occurred_at_ms) VALUES('fixture-blocking','robot-002','FEED','ERROR',1,?)",(now,));db.commit()
        resume();assert phase()['phase']=='alarm_acknowledged_required'
        with closing(sqlite3.connect(database)) as db:
            db.execute("UPDATE robots SET mode='AUTO' WHERE robot_id='robot-002'");db.execute("UPDATE alarms SET acknowledged_at_ms=max(occurred_at_ms,?),acknowledged_by=(SELECT user_id FROM users WHERE username='commands-admin') WHERE alarm_id='fixture-blocking'",(int(time.time()*1000),));db.commit()
        resume();assert phase()['phase']=='alarm_recovery_required'
        with closing(sqlite3.connect(database)) as db:db.execute("UPDATE alarms SET recovered_at_ms=max(acknowledged_at_ms,?) WHERE alarm_id='fixture-blocking'",(int(time.time()*1000),));db.commit()
        resume();ids=phase();assert ids['phase']=='restart_required'
        with closing(sqlite3.connect(database)) as db:
            # Controlled persisted-checkpoint fixture; periodic simulator checkpoints are not implemented yet.
            db.execute('UPDATE task_run_segments SET duration_ms=17,checkpoint_at_ms=started_at_ms+17 WHERE ended_at_ms IS NULL');db.commit();assert db.execute("SELECT count(*) FROM tasks WHERE status='RUNNING'").fetchone()[0]==2
        server.kill();server.wait(timeout=8);server,ready=start(ready['endpoint']);resume();scenario.stdin.close();report=phase();assert report['phase']=='complete' and report['checks']>=250;assert scenario.wait(timeout=5)==0,scenario.stderr.read()
    except BaseException as failure:
        diagnostic={'server_exit':server.poll(),'ready':ready,'failure':str(failure)}
        (evidence/'commands-failure.json').write_text(json.dumps(diagnostic,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
        raise
    finally:
        if scenario is not None and scenario.poll() is None:scenario.kill();scenario.wait()
        stop(server)
    with closing(sqlite3.connect(database)) as db:
        assert db.execute('PRAGMA integrity_check').fetchone()[0]=='ok' and not db.execute('PRAGMA foreign_key_check').fetchall()
        assert db.execute('SELECT count(*) FROM tasks').fetchone()[0]==4 and db.execute("SELECT count(*) FROM tasks WHERE status='CANCELED'").fetchone()[0]==4
        versions=dict(db.execute('SELECT task_id,version FROM tasks'));assert versions[ids['winner']]==4 and versions[ids['loser']]==5 and versions[ids['other']]==6 and versions[ids['queued']]==2
        assert db.execute('SELECT count(*) FROM task_run_segments').fetchone()[0]==5 and db.execute('SELECT count(*) FROM task_run_segments WHERE ended_at_ms IS NULL').fetchone()[0]==0
        assert db.execute("SELECT count(*) FROM task_run_segments WHERE boot_id<>'' AND started_steady_ms IS NOT NULL").fetchone()[0]==5
        assert db.execute("SELECT count(*) FROM business_events WHERE kind='RESTART_RECOVERY'").fetchone()[0]==2
        assert db.execute("SELECT count(*) FROM operation_logs WHERE action='RESTART_RECOVERY' AND actor_id IS NULL AND task_id IS NOT NULL").fetchone()[0]==2
        assert db.execute('SELECT count(*) FROM business_events').fetchone()[0]==17 and db.execute('SELECT count(*) FROM production_records').fetchone()[0]==0
        owner=db.execute("SELECT user_id FROM users WHERE username='commands-operator'").fetchone()[0]
        def frame(text):
            raw=text.encode();return struct.pack('>Q',len(raw))+raw
        canonical=b''.join(map(frame,['task-command-canonical-v1','/palletizing.v1.TaskService/ExecuteTaskCommand','robot-001',ids['task_a']]))+struct.pack('>QQ',1,1)+frame('')
        assert db.execute("SELECT payload_hash FROM command_results WHERE user_id=? AND request_id='start-a'",(owner,)).fetchone()[0]==hashlib.sha256(canonical).digest()
        assert db.execute("SELECT count(*) FROM command_results WHERE user_id=? AND request_id IN ('start-a','start-b') AND grpc_code=0",(owner,)).fetchone()[0]==1
        assert db.execute("SELECT count(*) FROM operation_logs WHERE request_id IN ('start-a','start-b')").fetchone()[0]==2
        for table,column in [('operation_logs','before_after_json'),('business_events','payload_json'),('command_results','result_body')]:
            for (value,) in db.execute(f'SELECT {column} FROM {table}'):
                raw=value if isinstance(value,bytes) else value.encode();assert password.encode() not in raw and user_password.encode() not in raw
    for path in root.glob('*.jsonl*'):
        raw=path.read_text(encoding='utf-8');assert password not in raw and user_password not in raw
report.update({'checks_description':['real RPC START/PAUSE/RESUME/CANCEL; two-client start race, 100 sequential plus 12 concurrent replays, version and ID conflicts','mode/alarm/acknowledgment gates read SQL fixtures; pause/cancel remain allowed, robots are independent','GetCommandResult task-only, current authenticated user scope; original commit snapshot/error preserved after state changes and restart; revocation rejects replay','two running tasks force-killed; startup atomically restores PAUSED and closes old segments only at committed checkpoints','independent SHA256 normative bytes, SQLite integrity/FKs, 17 events and one transition per command; zero actual production'],'mode_alarm_and_checkpoint_use_sql_fixtures':True,'scenario_mode':'simulation_preview','periodic_checkpoints_enabled_in_this_scenario':False,'motion_asserted_in_this_scenario':False,'production_persistence_enabled_in_this_scenario':False,'ready':ready})
(evidence/'commands.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))
