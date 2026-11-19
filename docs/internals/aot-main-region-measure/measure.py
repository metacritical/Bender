#!/usr/bin/env python3
import hashlib,json,os,re,subprocess,time,random
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D.parent/'aot-main-region-evidence/manifest.json'));old=json.load(open(D.parent/'mandel-residency-audit/arms.json'));s=next(a for a in old['workloads'][0]['arms'] if a['name']=='sbcl-inline');arms=[{'name':a['arm'],'argv':[a['path'],'1600'],'artifacts':{a['path']:a['sha256']}} for a in m['arms']]+[s];random.Random(20261118).shuffle(arms);sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();want='b170aab43769d31e8148dfe09c5dd489488cc4740098bad5d9eb31a25558e9d1'
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','arms':arms,'seed':20261118,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 def run(a,phase,b,pos):
  for p,h in a['artifacts'].items():assert sha(p)==h,p
  t=time.perf_counter_ns();p=subprocess.run(['/usr/bin/time','-l']+a['argv'],capture_output=True,env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'));sec=(time.perf_counter_ns()-t)/1e9;raw=p.stderr.decode(errors='replace')
  def count(s):
   z=re.search(r'(\d+)\s+'+s,raw);return int(z[1]) if z else None
  r=dict(phase=phase,block=b,position=pos,arm=a['name'],argv=a['argv'],seconds=sec,instructions=count('instructions retired'),cycles=count('cycles elapsed'),status=p.returncode,digest=hashlib.sha256(p.stdout).hexdigest(),stderr=raw);f.write(json.dumps(r)+'\n');f.flush();os.fsync(f.fileno());assert not p.returncode and r['digest']==want and r['instructions'] is not None and r['cycles'] is not None
 for a in arms:run(a,'warmup',-1,-1)
 for b in range(24):
  q=(b//2)%3;order=arms[q:]+arms[:q]
  if b%2:order=order[::-1]
  for pos,a in enumerate(order):run(a,'timed',b,pos)
