#!/usr/bin/env python3
import hashlib,json,os,random,subprocess,time
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D/'manifest.json'));assert m['frozen'];env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','DYLD_','SBCL_'))};env.update(BENDER_NO_PROFILE='1',LC_ALL='C');sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
with (D/'raw.jsonl').open('x') as f:
 def put(x):f.write(json.dumps(x)+'\n');f.flush();os.fsync(f.fileno())
 put({'phase':'metadata','baseline':m['baseline_commit'],'date':subprocess.check_output(['date','-u']).decode().strip(),'uname':list(os.uname()),'interactive_host':True,'seed':20261119})
 def run(name,arm,phase,b,pos):
  w=m['cases'][name];a=w['arms'][arm]
  for p,h in a['artifacts'].items():assert sha(p)==h,p
  start=time.perf_counter_ns();p=subprocess.run(a['argv'],capture_output=True,env=env,timeout=1800);sec=(time.perf_counter_ns()-start)/1e9;row={'case':name,'arm':arm,'phase':phase,'block':b,'position':pos,'argv':a['argv'],'seconds':sec,'status':p.returncode,'stdout_sha256':hashlib.sha256(p.stdout).hexdigest(),'stderr_tail':p.stderr.decode(errors='replace')[-1000:]};put(row);assert p.returncode==0 and row['stdout_sha256']==w['oracle'],row
 for name,w in m['cases'].items():
  arms=list(w['arms']);random.Random('20261119:'+name).shuffle(arms)
  for a in arms:run(name,a,'warmup',-1,-1)
  for b in range(5):
   put({'phase':'boundary','case':name,'block':b,'loadavg':os.getloadavg(),'date':subprocess.check_output(['date','-u']).decode().strip()});order=arms[b:]+arms[:b]
   for pos,a in enumerate(order):run(name,a,'timed',b,pos)
  print(name,'complete',flush=True)
 put({'phase':'end','loadavg':os.getloadavg(),'date':subprocess.check_output(['date','-u']).decode().strip()})
