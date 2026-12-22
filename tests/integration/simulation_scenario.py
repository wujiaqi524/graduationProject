import copy,json,pathlib,subprocess,sys,tempfile
binary,config,evidence=sys.argv[1:];evidence=pathlib.Path(evidence);evidence.mkdir(parents=True,exist_ok=True)
def run(path):
    p=subprocess.run([binary,str(path)],capture_output=True,text=True,encoding='utf-8',timeout=15);assert p.returncode==0,(p.returncode,p.stderr);return json.loads(p.stdout)
a=run(config);b=run(config);assert a==b
assert a['mode']=='in_memory_dry_run' and a['database_writes'] is False
x,y,z=a['robots'];assert x['status']==x['phase']=='COMPLETED' and x['left_boxes']=='20' and x['right_boxes']=='30' and x['order']=='LR'*20+'R'*10
assert [int(v['sequence']) for v in x['placements']]==list(range(1,51))
assert sum(v['pallet_complete'] for v in x['placements'])==2
assert y['status']=='COMPLETED' and y['left_boxes']=='0' and y['right_boxes']=='10' and y['order']=='R'*10
assert z['status']==z['phase']=='CANCELED' and z['left_boxes']=='1' and z['right_boxes']=='1' and len(z['placements'])==2
with tempfile.TemporaryDirectory(prefix='simulation scenario ') as directory:
    p=pathlib.Path(directory)/'scenario.json';source=json.loads(pathlib.Path(config).read_text(encoding='utf-8'));source['seed']='123';p.write_text(json.dumps(source),encoding='utf-8');changed=run(p)
    for before,after in zip(a['robots'],changed['robots']):
        assert before['placements']==after['placements'] and before['status']==after['status'] and before['order']==after['order'];assert before['axes']!=after['axes']
    bad=copy.deepcopy(source);bad['robots'][0]['axes']*=2;p.write_text(json.dumps(bad),encoding='utf-8');rejected=subprocess.run([binary,str(p)],capture_output=True,text=True,encoding='utf-8',timeout=5);assert rejected.returncode==2 and not rejected.stdout
report={'same_scenario_identical':True,'different_seed_changes_synthetic_axes_only':True,'pause_cancel_isolation':True,'dry_run_only':True,'runs':3,'result':a}
(evidence/'simulation-scenario.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps({k:v for k,v in report.items() if k!='result'}))
