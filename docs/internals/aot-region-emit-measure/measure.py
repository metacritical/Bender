#!/usr/bin/env python3
import hashlib,json,os,random,re,subprocess,time
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D.parent/'aot-region-emit-evidence/manifest.json'));arms=m['arms'][:];random.Random(20261118).shuffle(arms);sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();want='b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1'
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','arms':arms,'seed':20261118,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 def run(a,phase,b,pos):
  assert sha(a['path'])==a['sha256']; t=time.perf_counter_ns();p=subprocess.run(['/usr/bin/time','-l',a['path'],'1600'],capture_output=True,env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'));sec=(time.perf_counter_ns()-t)/1e9;raw=p.stderr.decode(errors='replace')
  def counter(x):
   z=re.search(r'(\d+)\s+'+x,raw);return int(z[1]) if z else None
  r=dict(phase=phase,block=b,position=pos,arm=a['arm'],argv=[a['path'],'1600'],seconds=sec,instructions=counter('instructions retired'),cycles=counter('cycles elapsed'),status=p.returncode,digest=hashlib.sha256(p.stdout).hexdigest(),stderr=raw);f.write(json.dumps(r)+'\n');f.flush();os.fsync(f.fileno());assert p.returncode==0 and r['digest']==want and r['instructions'] is not None and r['cycles'] is not None
 for a in arms:run(a,'warmup',-1,-1)
 for b in range(24):
  shift=(b//2)%4;order=arms[shift:]+arms[:shift]
  if b%2:order=list(reversed(order))
  for pos,a in enumerate(order):run(a,'timed',b,pos)
