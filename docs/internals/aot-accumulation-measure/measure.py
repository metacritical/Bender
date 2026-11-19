#!/usr/bin/env python3
import hashlib,json,os,re,subprocess,time
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D.parent/'aot-accumulation-evidence/manifest.json'));arms={a['name']:a for a in m['arms']};sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','arms':arms,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 def run(n,extra,phase,b,pos):
  a=arms[n];z=next(x for x in a['checks'] if x['extra']==extra);assert sha(a['path'])==a['sha256'];assert sha(z['argv'][0])==sha(m['source_hashes'] and z['argv'][0]);start=time.perf_counter_ns();p=subprocess.run(['/usr/bin/time','-l',a['path']]+z['argv'],capture_output=True,env=dict(os.environ,BENDER_NO_PROFILE='1',LC_ALL='C'));sec=(time.perf_counter_ns()-start)/1e9;raw=p.stderr.decode(errors='replace')
  def count(s):
   x=re.search(r'(\d+)\s+'+s,raw);return int(x[1]) if x else None
  r=dict(phase=phase,block=b,position=pos,arm=n,extra=extra,argv=[a['path']]+z['argv'],seconds=sec,instructions=count('instructions retired'),cycles=count('cycles elapsed'),status=p.returncode,digest=hashlib.sha256(p.stdout).hexdigest(),stderr=raw);f.write(json.dumps(r)+'\n');f.flush();os.fsync(f.fileno());assert not p.returncode and r['digest']==z['stdout_sha256'] and r['instructions'] is not None and r['cycles'] is not None
 for extra in (0,1):
  for a in ('generic','resident'):run(a,extra,'warmup',-1,-1)
 for b in range(24):
  for extra in (0,1):
   for i,a in enumerate(('generic','resident') if b%2==0 else ('resident','generic')):run(a,extra,'timed',b,i)
