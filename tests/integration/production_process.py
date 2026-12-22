from contextlib import closing
import json,pathlib,queue,secrets,sqlite3,subprocess,sys,tempfile,threading
server_bin,probe,evidence=sys.argv[1:];evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='原子生产 production ') as directory:
    root=pathlib.Path(directory);database=root/'production.db';key=root/'private/keys.json';config=root/'server.json';password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24)
    axes=[{'axis_id':'slide-x','kind':'LINEAR_MM'},{'axis_id':'joint-y','kind':'ROTARY_DEG'},{'axis_id':'slide-z','kind':'LINEAR_MM'}]
    config.write_text(json.dumps({'listen':'127.0.0.1:0','data_directory':str(root),'database':str(database),'auth_key_file':str(key),'simulation':{'seed':'20261222','tick_ms':10},'robots':[{'robot_id':f'robot-00{i}','name':f'生产仿真站{i}','group':'真实计数','mode':'AUTO','axes':axes} for i in (1,2,3)]},ensure_ascii=False),encoding='utf-8')
    command=[server_bin,'--config',str(config)]
    setup=subprocess.run(command+['--initialize-admin','production-admin'],input=json.dumps({'password':password,'display_name':'生产管理员'}),capture_output=True,text=True,encoding='utf-8',timeout=15);assert setup.returncode==0,(setup.returncode,setup.stderr)
    def stop(p):
        if p.poll() is None:p.terminate()
        try:p.wait(timeout=8)
        except subprocess.TimeoutExpired:p.kill();p.wait();raise
    def start(endpoint=None):
        p=subprocess.Popen(command+(['--listen',endpoint] if endpoint else []),stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8');q=queue.Queue();threading.Thread(target=lambda:q.put(p.stdout.readline()),daemon=True).start()
        try:return p,json.loads(q.get(timeout=10))
        except BaseException:stop(p);raise
    server,ready=start();scenario=None
    try:
        assert ready['schema_version']==4 and ready['simulation_commit_placements'] is True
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
        ids=phase();assert ids['phase']=='restart_required';server.kill();server.wait(timeout=8)
        with closing(sqlite3.connect(database)) as db:
            saved_left,saved_right=db.execute("SELECT (SELECT completed_boxes FROM task_pallets WHERE task_id=? AND side='LEFT'),(SELECT completed_boxes FROM task_pallets WHERE task_id=? AND side='RIGHT')",(ids['task_c'],ids['task_c'])).fetchone();saved_ms=db.execute('SELECT sum(duration_ms) FROM task_run_segments WHERE task_id=?',(ids['task_c'],)).fetchone()[0];assert saved_left+saved_right>0 and saved_ms>0
        server,second=start(ready['endpoint']);scenario.stdin.write(json.dumps({'left':str(saved_left),'right':str(saved_right),'effective_ms':str(saved_ms)})+'\n');scenario.stdin.flush();report=phase();assert report['phase']=='complete';scenario.wait(timeout=5);assert scenario.returncode==0,scenario.stderr.read();stop(server)
    finally:
        if scenario is not None:stop(scenario)
        stop(server)
    with closing(sqlite3.connect(database)) as db:
        assert db.execute('PRAGMA integrity_check').fetchone()[0]=='ok' and not db.execute('PRAGMA foreign_key_check').fetchall()
        assert db.execute('PRAGMA user_version').fetchone()[0]==4
        expected={'task_a':(50,'COMPLETED',5),'task_b':(int(report['b_boxes']),'CANCELED',3),'task_c':(int(report['c_boxes']),'CANCELED',5)}
        for key_name,(boxes,status,version) in expected.items():
            task=ids[key_name];summary=db.execute('SELECT status,task_version,completed_boxes,effective_run_ms,natural_elapsed_ms,completed_pallets,target_boxes,reason FROM task_summaries WHERE task_id=?',(task,)).fetchone();assert summary[:3]==(status,version,boxes) and summary[6]==(100 if key_name=='task_c' else 50) and summary[7]==('' if key_name=='task_a' else 'Canceled by user')
            sides=dict(db.execute('SELECT side,completed_boxes FROM task_pallets WHERE task_id=?',(task,)));assert sum(sides.values())==boxes
            records=db.execute('SELECT placement_seq,side,pallet_delta,source_boot_id,expected_task_version,side_box,layer_index,box_index_in_layer,event_id FROM production_records WHERE task_id=? ORDER BY placement_seq',(task,)).fetchall();assert len(records)==boxes and [r[0] for r in records]==list(range(1,boxes+1));counts={'LEFT':0,'RIGHT':0}
            for seq,side,pallet,boot,expected_version,side_box,layer,index,event in records:
                counts[side]+=1;target=50 if key_name=='task_c' else (20 if side=='LEFT' else 30);assert side_box==counts[side] and layer==(side_box-1)//5+1 and index==(side_box-1)%5 and pallet==int(side_box==target) and boot and expected_version>0
                assert db.execute('SELECT kind,task_id FROM business_events WHERE event_id=?',(event,)).fetchone()==('BOX_PLACED',task)
            assert counts==sides and sum(row[2] for row in records)==summary[5]
            duration=db.execute('SELECT coalesce(sum(duration_ms),0) FROM task_run_segments WHERE task_id=?',(task,)).fetchone()[0];assert duration==summary[3]
            started,ended=db.execute('SELECT started_at_ms,ended_at_ms FROM tasks WHERE task_id=?',(task,)).fetchone();assert summary[4]==(0 if started is None else max(0,ended-started))
        a=db.execute('SELECT left_boxes,right_boxes,completed_pallets,effective_run_ms,natural_elapsed_ms FROM task_summaries WHERE task_id=?',(ids['task_a'],)).fetchone();assert a[:3]==(20,30,2) and a[3]>=2000 and a[4]>=a[3]+100
        c_boots=db.execute('SELECT count(DISTINCT source_boot_id) FROM production_records WHERE task_id=?',(ids['task_c'],)).fetchone()[0];assert c_boots==2
        assert db.execute('SELECT count(*) FROM task_summaries').fetchone()[0]==3 and db.execute('SELECT count(*) FROM task_run_segments WHERE ended_at_ms IS NULL').fetchone()[0]==0
        assert db.execute("SELECT count(*) FROM business_events WHERE kind='TASK_COMPLETED'").fetchone()[0]==1
        assert db.execute("SELECT count(*) FROM business_events WHERE kind='RESTART_RECOVERY'").fetchone()[0]==1
        assert db.execute("SELECT count(*) FROM operation_logs WHERE action='TASK_COMPLETED' AND actor_id IS NULL").fetchone()[0]==1
        assert db.execute('SELECT count(*) FROM telemetry_samples').fetchone()[0]==0
        production_rows=db.execute('SELECT count(*) FROM production_records').fetchone()[0]
        for table,column in [('operation_logs','before_after_json'),('business_events','payload_json'),('command_results','result_body')]:
            for (value,) in db.execute(f'SELECT {column} FROM {table}'):
                raw=value if isinstance(value,bytes) else value.encode();assert password.encode() not in raw and user_password.encode() not in raw
    for path in root.glob('*.jsonl*'):
        raw=path.read_text(encoding='utf-8');assert password not in raw and user_password not in raw
report.update({'actual_placements_from_rpc_created_tasks':True,'sql_injected_business_rows':False,'production_rows':production_rows,'summary_rows':3,'a_completed_pallets':2,'duplicate_placement_sequences':False,'c_producer_boot_count':2,'ready':ready,'checks_description':['real 50-box production: left20/right30, LR x20 then R x10, two full pallets','real pause/resume excludes paused duration; cancellation preserves partial production, robots remain independent','QueryProduction reads authoritative persisted placement records through viewer session','force kill with committed production/checkpoints; exact counts/time restored PAUSED, old START replay has no new effect','explicit RESUME continues unique sequence under new boot and retains all committed boxes on cancel','Python independently reconciles summaries, per-side counts, record/event links, callback metadata, duration segments, FKs/integrity and secret exclusion']})
(evidence/'production-rpc.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))
