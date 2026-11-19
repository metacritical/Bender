#!/usr/bin/env python3
import hashlib,json,os,re,subprocess,time
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D.parent/'aot-deferred-region-evidence/manifest.json'));arms={a['arm']:a for a in m['arms']};sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();want='b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1'
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','arms':arms,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 def run(n,phase,b,pos):
  a=arms[n];assert sha(a['path'])==a['sha256'];t=time.perf_counter_ns();p=subprocess.run(['/usr/bin/time','-l',a['path'],'1600'],capture_output=True,env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'));sec=(time.perf_counter_ns()-t)/1e9;raw=p.stderr.decode(errors='replace')
  def count(x):
   z=re.search(r'(\d+)\s+'+x,raw);return int(z[1]) if z else None
  r=dict(phase=phase,block=b,position=pos,arm=n,argv=[a['path'],'1600'],seconds=sec,instructions=count('instructions retired'),cycles=count('cycles elapsed'),status=p.returncode,digest=hashlib.sha256(p.stdout).hexdigest(),stderr=raw);f.write(json.dumps(r)+'\n');f.flush();os.fsync(f.fileno());assert not p.returncode and r['digest']==want and r['instructions'] is not None and r['cycles'] is not None
 for n in ('eager','deferred'):run(n,'warmup',-1,-1)
 for b in range(24):
  for i,n in enumerate(('eager','deferred') if b%2==0 else ('deferred','eager')):run(n,'timed',b,i)
