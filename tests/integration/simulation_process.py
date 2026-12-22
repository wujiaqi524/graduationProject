from contextlib import closing
import json,pathlib,queue,secrets,sqlite3,subprocess,sys,tempfile,threading,time
server_bin,probe,evidence=sys.argv[1:];evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='仿真 simulation ') as directory:
    root=pathlib.Path(directory);database=root/'simulation.db';key=root/'private/keys.json';config=root/'server.json';password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24)
    axes=[{'axis_id':'slide-x','kind':'LINEAR_MM'},{'axis_id':'joint-y','kind':'ROTARY_DEG'},{'axis_id':'slide-z','kind':'LINEAR_MM'}]
    config.write_text(json.dumps({'listen':'127.0.0.1:0','data_directory':str(root),'database':str(database),'auth_key_file':str(key),'simulation':{'seed':'20261222','tick_ms':10},'robots':[{'robot_id':f'robot-00{i}','name':f'仿真设备{i}','group':'混合轴','mode':'AUTO','axes':axes[:4-i]} for i in (1,2,3)]},ensure_ascii=False),encoding='utf-8')
    command=[server_bin,'--simulation-preview','--config',str(config)]
    setup=subprocess.run(command+['--initialize-admin','simulation-admin'],input=json.dumps({'password':password,'display_name':'仿真管理员'}),capture_output=True,text=True,encoding='utf-8',timeout=15);assert setup.returncode==0,(setup.returncode,setup.stderr)
    def stop(process):
        if process.poll() is None:process.terminate()
        try:process.wait(timeout=8)
        except subprocess.TimeoutExpired:process.kill();process.wait();raise
    def start(endpoint=None):
        p=subprocess.Popen(command+(['--listen',endpoint] if endpoint else []),stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8');q=queue.Queue();threading.Thread(target=lambda:q.put(p.stdout.readline()),daemon=True).start()
        try:return p,json.loads(q.get(timeout=10))
        except BaseException:stop(p);raise
    server,ready=start();scenario=None
    try:
        assert ready['schema_version']==4 and ready['robots']==3 and ready['simulation_commit_placements'] is False
        scenario=subprocess.Popen([probe,ready['endpoint']],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8');scenario.stdin.write(json.dumps({'password':password,'user_password':user_password})+'\n');scenario.stdin.flush();output=queue.Queue()
        def collect():
            for line in scenario.stdout:output.put(line)
            output.put('')
        threading.Thread(target=collect,daemon=True).start()
        def phase():
            line=output.get(timeout=40)
            if not line:
                scenario.wait(timeout=5);raise AssertionError((scenario.returncode,scenario.stderr.read()))
            return json.loads(line)
        def resume():scenario.stdin.write('resume\n');scenario.stdin.flush()
        assert phase()['phase']=='mode_alarm_fixture_required'
        with closing(sqlite3.connect(database)) as db:
            now=int(time.time()*1000);db.execute("UPDATE robots SET mode='MANUAL' WHERE robot_id='robot-002'");db.execute("INSERT INTO alarms(alarm_id,robot_id,code,severity,blocking,occurred_at_ms,acknowledged_at_ms,acknowledged_by) VALUES('feed-fixture','robot-002','FEED','ERROR',1,?,?,(SELECT user_id FROM users WHERE username='simulation-admin'))",(now,now));db.commit()
        resume();assert phase()['phase']=='fixture_recovery_required'
        with closing(sqlite3.connect(database)) as db:db.execute("UPDATE robots SET mode='AUTO' WHERE robot_id='robot-002'");db.execute("UPDATE alarms SET recovered_at_ms=max(occurred_at_ms,?)",(int(time.time()*1000),));db.commit()
        resume();assert phase()['phase']=='restart_required'
        server.kill();server.wait(timeout=8);server,second=start(ready['endpoint']);resume();report=phase();assert report['phase']=='complete';scenario.wait(timeout=5);assert scenario.returncode==0,scenario.stderr.read();stop(server)
    finally:
        if scenario is not None:stop(scenario)
        stop(server)
    with closing(sqlite3.connect(database)) as db:
        assert db.execute('PRAGMA integrity_check').fetchone()[0]=='ok' and not db.execute('PRAGMA foreign_key_check').fetchall()
        assert db.execute('SELECT count(*) FROM production_records').fetchone()[0]==0 and db.execute('SELECT sum(completed_boxes) FROM task_pallets').fetchone()[0]==0
        assert db.execute('SELECT count(*) FROM telemetry_samples').fetchone()[0]==0
        assert db.execute("SELECT count(*) FROM tasks WHERE status='CANCELED'").fetchone()[0]==2
        assert dict(db.execute('SELECT robot_id,version FROM tasks'))=={'robot-001':5,'robot-002':4}
        assert db.execute('SELECT count(*) FROM business_events').fetchone()[0]==9
        assert db.execute("SELECT count(*) FROM business_events WHERE kind='RESTART_RECOVERY'").fetchone()[0]==1
        assert db.execute('SELECT count(*) FROM task_run_segments WHERE ended_at_ms IS NULL').fetchone()[0]==0
        for table,column in [('operation_logs','before_after_json'),('business_events','payload_json'),('command_results','result_body')]:
            for (value,) in db.execute(f'SELECT {column} FROM {table}'):
                raw=value if isinstance(value,bytes) else value.encode();assert password.encode() not in raw and user_password.encode() not in raw
    for path in root.glob('*.jsonl*'):
        raw=path.read_text(encoding='utf-8');assert password not in raw and user_password not in raw
report.update({'timer_motion_observed':True,'pause_resume_cancel_isolation':True,'placement_preview_only':True,'scenario_mode':'simulation_preview','periodic_checkpoints_enabled_in_this_scenario':False,'production_rows':0,'telemetry_rows':0,'robot_count':3,'ready':ready,'checks_description':['three-role authenticated real RPC snapshots and mixed-axis units','real START, PAUSE, RESUME, CANCEL; phase freeze and multi-robot isolation','one placement preview held pending; repeated reads never create production or business events','SQL fixtures for mode/acknowledged blocking alarm/recovery reflected in snapshot','force kill/restart preserves server identity, replaces boot identity, recovers RUNNING task to PAUSED without uncommitted duration or boxes','SQLite integrity/FKs, 9 real task events, zero SQL production/telemetry']})
(evidence/'simulation-rpc.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))
