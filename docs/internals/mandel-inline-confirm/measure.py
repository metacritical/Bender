#!/usr/bin/env python3
"""AI-authored confirmation: one warm block, six complete permutations."""
import hashlib,itertools,json,os,subprocess,time
from pathlib import Path
HERE=Path(__file__).resolve().parent
m=json.loads((HERE.parent/'mandel-residency-audit/arms.json').read_text());w=m['workloads'][0]; arms={a['name']:a for a in w['arms'] if a['name'] in ('resident','sbcl-inline','sbcl-noninline')}; assert len(arms)==3
sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
with (HERE/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','arms':arms,'expected':w['stdout_sha256'],'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 for block,order in [(-1,list(arms))]+list(enumerate(itertools.permutations(sorted(arms)))):
  for pos,name in enumerate(order):
   a=arms[name]
   for p,h in a['artifacts'].items():assert sha(p)==h
   t=time.perf_counter_ns();p=subprocess.run(a['argv'],capture_output=True,env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'));sec=(time.perf_counter_ns()-t)/1e9
   row=dict(phase='warmup' if block<0 else 'timed',block=block,position=pos,arm=name,argv=a['argv'],seconds=sec,status=p.returncode,bytes=len(p.stdout),stdout_sha256=hashlib.sha256(p.stdout).hexdigest(),stderr=p.stderr.decode(errors='replace'))
   f.write(json.dumps(row)+'\n');f.flush();os.fsync(f.fileno());assert not p.returncode and row['stdout_sha256']==w['stdout_sha256']
