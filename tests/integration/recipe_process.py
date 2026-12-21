from contextlib import closing
import hashlib,json,pathlib,queue,secrets,sqlite3,struct,subprocess,sys,tempfile,threading
server_bin,probe,example_path,evidence=sys.argv[1:]
evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
examples=json.loads(pathlib.Path(example_path).read_text(encoding='utf-8'));checks=[]
with tempfile.TemporaryDirectory(prefix='配方版本 snapshot ') as directory:
    root=pathlib.Path(directory);database=root/'recipes.db';key=root/'private/auth-keys.json'
    password=secrets.token_urlsafe(24);user_password=secrets.token_urlsafe(24)
    command=[server_bin,'--database',str(database),'--auth-key-file',str(key)]
    setup=subprocess.run(command+['--initialize-admin','recipe-admin'],input=json.dumps({'password':password,'display_name':'配方验证管理员'}),capture_output=True,text=True,encoding='utf-8',timeout=15)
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
    server,ready=start();scenario=None
    try:
        scenario=subprocess.Popen([probe,ready['endpoint']],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding='utf-8')
        scenario.stdin.write(json.dumps({'password':password,'user_password':user_password,'examples':examples},ensure_ascii=False)+'\n');scenario.stdin.flush()
        output=queue.Queue()
        def collect():
            for line in scenario.stdout:output.put(line)
            output.put('')
        threading.Thread(target=collect,daemon=True).start()
        def phase(timeout):
            line=output.get(timeout=timeout)
            if not line:
                scenario.wait(timeout=5);raise AssertionError((scenario.returncode,scenario.stderr.read()))
            return json.loads(line)
        first=phase(40);assert first['phase']=='snapshot_required';snapshot=first['snapshot'];recipe_id=snapshot['recipe_id'];snapshot_json=json.dumps(snapshot,ensure_ascii=False)
        with closing(sqlite3.connect(database)) as db:
            db.execute('PRAGMA foreign_keys=ON');owner=db.execute("SELECT user_id FROM users WHERE username='recipe-operator'").fetchone()[0]
            db.execute("INSERT INTO tasks(task_id,robot_id,recipe_id,recipe_version,recipe_snapshot_json,boxes_per_layer,status,created_by,created_at_ms) VALUES('snapshot-fixture','robot-001',?,1,?,9,'QUEUED',?,0)",(recipe_id,snapshot_json,owner));db.commit()
        scenario.stdin.write('snapshot-saved\n');scenario.stdin.flush();assert phase(30)['phase']=='restart_required'
        stop(server);server,ready=start(ready['endpoint']);scenario.stdin.write('resume\n');scenario.stdin.flush();scenario.stdin.close()
        report=phase(20);assert report['phase']=='complete' and report['checks']>50
        assert scenario.wait(timeout=5)==0,scenario.stderr.read()
    finally:
        if scenario is not None and scenario.poll() is None:scenario.kill();scenario.wait()
        stop(server)
    checks.append('real operator/admin/viewer permissions, two JSON examples, bounded signed pages, illegal dimensions/grid/height/uint32 bounds, 12 concurrent create replays, version edit race, archive and restart')
    with closing(sqlite3.connect(database)) as db:
        assert db.execute('PRAGMA integrity_check').fetchone()[0]=='ok'
        assert db.execute('SELECT count(*) FROM recipes').fetchone()[0]==2
        assert db.execute('SELECT count(*) FROM recipe_versions').fetchone()[0]==4
        assert db.execute('SELECT latest_version,version,archived FROM recipes WHERE recipe_id=?',(recipe_id,)).fetchone()==(3,4,1)
        assert db.execute("SELECT value FROM bootstrap_settings WHERE key='recipes_revision'").fetchone()[0]=='5'
        assert db.execute("SELECT recipe_snapshot_json FROM tasks WHERE task_id='snapshot-fixture'").fetchone()[0]==snapshot_json
        assert db.execute('SELECT boxes_per_layer FROM recipe_versions WHERE recipe_id=? AND version=1',(recipe_id,)).fetchone()[0]==9
        assert db.execute("SELECT count(*) FROM operation_logs WHERE request_id='create-a'").fetchone()[0]==1
        assert db.execute("SELECT count(*) FROM command_results WHERE method LIKE '%RecipeService%' AND (payload_hash_algorithm<>'SHA256' OR payload_hash_key_id IS NOT NULL)").fetchone()[0]==0
        def frame(value):
            raw=value.encode();return struct.pack('>Q',len(raw))+raw
        canonical=b''.join(map(frame,['palletizing.recipe-save.v1','/palletizing.v1.RecipeService/SaveRecipe','',examples[0]['name']]))+struct.pack('>QQ',0,0)
        fields=['box_length_mm','box_width_mm','box_height_mm','pallet_length_mm','pallet_width_mm','boxes_per_layer','default_layers','max_height_mm','cycle_ms','rotate_boxes']
        canonical+=b''.join(struct.pack('>Q',int(examples[0]['parameters'][name])) for name in fields)
        assert db.execute("SELECT payload_hash FROM command_results WHERE user_id=? AND request_id='create-a'",(owner,)).fetchone()[0]==hashlib.sha256(canonical).digest()
        for table,column in [('operation_logs','before_after_json'),('command_results','result_body')]:
            for (value,) in db.execute(f'SELECT {column} FROM {table}'):
                raw=value if isinstance(value,bytes) else value.encode();assert password.encode() not in raw and user_password.encode() not in raw
    checks.append('immutable parameter versions and SQL task snapshot fixture unchanged after edit/archive; SHA256 golden and single effective creation; credentials absent from audit/results')
    for path in root.glob('*.jsonl*'):
        raw=path.read_text(encoding='utf-8');assert password not in raw and user_password not in raw
(evidence/'recipes.json').write_text(json.dumps({'checks':checks,'rpc_assertions':report['checks'],'ready':ready,'snapshot_fixture_recipe_id':recipe_id,'task_engine_implemented':False},ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps({'checks':checks,'rpc_assertions':report['checks']},ensure_ascii=False))
