#!/usr/bin/env python3
import hashlib,json,os,random,subprocess,time
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D/'manifest.json'));assert m['frozen'];ref=json.load(open(D.parent/'mandel-crosslang/arms.json'));sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','DYLD_','SBCL_'))};env.update(BENDER_NO_PROFILE='1',LC_ALL='C');
for a in ref['arms']:
 if a['name'] in ('C','Rust','sbcl-inline'):
  for p,h in a['artifacts'].items():assert sha(p)==h,p
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','manifest':m,'references':ref,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 def run(case,name,cmd,artifacts,stdin,want,phase,b,pos):
  for p,h in artifacts.items():assert sha(p)==h,p
  with (open(stdin,'rb') if stdin else open('/dev/null','rb')) as fin:
   t=time.perf_counter_ns();p=subprocess.run(cmd,stdin=fin,capture_output=True,env=env,timeout=240);sec=(time.perf_counter_ns()-t)/1e9
  row={'case':case,'arm':name,'phase':phase,'block':b,'position':pos,'argv':cmd,'stdin':stdin,'seconds':sec,'status':p.returncode,'stdout_sha256':hashlib.sha256(p.stdout).hexdigest(),'stdout_bytes':len(p.stdout),'stderr':p.stderr.decode(errors='replace')};f.write(json.dumps(row)+'\n');f.flush();os.fsync(f.fileno());assert not p.returncode and row['stdout_sha256']==want
 for name,w in m['cases'].items():
  stdin=m['input_path'] if w['n'] is None else None;argv=[] if w['n'] is None else [str(w['n'])];want=w['arms']['control']['perf']['sha256'];common={w['source']:w['source_sha256']};
  if stdin:common[stdin]=m['input_sha256']
  for arm in ('control','best'):
   a=w['arms'][arm];run(name,arm,[a['path']]+argv,dict(common,**{a['path']:a['sha256']}),stdin,want,'warmup',-1,-1)
  for b in range(12):
   for pos,arm in enumerate(('control','best') if b%2==0 else ('best','control')):
    a=w['arms'][arm];run(name,arm,[a['path']]+argv,dict(common,**{a['path']:a['sha256']}),stdin,want,'timed',b,pos)
  print(name,'complete',flush=True)
 best=m['cases']['mandelbrot']['arms']['best'];arms=[{'name':'best','argv':[best['path'],'1600'],'artifacts':{best['path']:best['sha256']}}]+[a for a in ref['arms'] if a['name'] in ('C','Rust','sbcl-inline')];random.Random(20261118).shuffle(arms);want=m['cases']['mandelbrot']['arms']['best']['perf']['sha256']
 for a in arms:run('cross-mandel',a['name'],a['argv'],a['artifacts'],None,want,'warmup',-1,-1)
 for b in range(12):
  shift=(b//2)%4;order=arms[shift:]+arms[:shift]
  if b%2:order=order[::-1]
  for pos,a in enumerate(order):run('cross-mandel',a['name'],a['argv'],a['artifacts'],None,want,'timed',b,pos)
 print('cross-mandel complete',flush=True)
