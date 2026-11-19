#!/usr/bin/env python3
"""AI-authored: 8 balanced blocks, one warmup; full output checked."""
import hashlib,json,os,random,subprocess,time
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.loads((D/'arms.json').read_text());order=m['arms'][:];random.Random(20261118).shuffle(order)
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','seed':20261118,'manifest':m,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 def run(a,phase,b,pos):
  for p,h in a['artifacts'].items():assert sha(p)==h
  start=time.perf_counter_ns();p=subprocess.run(a['argv'],capture_output=True,env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'));s=(time.perf_counter_ns()-start)/1e9
  r={'phase':phase,'block':b,'position':pos,'arm':a['name'],'argv':a['argv'],'seconds':s,'status':p.returncode,'bytes':len(p.stdout),'stdout_sha256':hashlib.sha256(p.stdout).hexdigest(),'stderr':p.stderr.decode(errors='replace')};f.write(json.dumps(r)+'\n');f.flush();os.fsync(f.fileno());assert not p.returncode and r['stdout_sha256']==m['expected']
 for a in order:run(a,'warmup',-1,-1)
 for b in range(8):
  k=b//2;rot=order[k:]+order[:k]
  if b%2:rot=rot[::-1]
  for pos,a in enumerate(rot):run(a,'timed',b,pos)
