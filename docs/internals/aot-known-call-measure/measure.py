#!/usr/bin/env python3
"""AI-authored 24-block sequential paired full-process timing."""
import os,time,json,hashlib,subprocess,re
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open(D.parent/'aot-known-call-cohort/manifest.json'));arms={x['name']:x for x in m['arms']};env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1',BENDER_NATIVE_PRIVATE_CALLS='0',BENDER_NATIVE_S1A='0',BENDER_NATIVE_S4='0');sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','manifest':m,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip()})+'\n');f.flush()
 def run(name,phase,b,pos):
  a=arms[name];assert sha(a['path'])==a['sha256'] and sha(m['source'])==m['source_sha256'];start=time.perf_counter_ns();p=subprocess.run(['/usr/bin/time','-l',a['path']]+a['argv'],capture_output=True,env=env);sec=(time.perf_counter_ns()-start)/1e9;err=p.stderr.decode(errors='replace')
  def get(label):
   z=re.search(r'(\d+)\s+'+label,err);return int(z[1]) if z else None
  act=re.search(r'known-call-work known=(\d+) interpreted=(\d+) continuations=(\d+)',err)
  row=dict(phase=phase,block=b,position=pos,arm=name,argv=[a['path']]+a['argv'],seconds=sec,instructions=get('instructions retired'),cycles=get('cycles elapsed'),status=p.returncode,digest=hashlib.sha256(p.stdout).hexdigest(),stderr=err);f.write(json.dumps(row)+'\n');f.flush();os.fsync(f.fileno());assert p.returncode==0 and row['digest']==a['checks'][-1]['stdout_sha256'] and row['instructions'] is not None and row['cycles'] is not None and act and int(act[1])==(0 if name=='control' else 131072)
 for n in ('control','known'):run(n,'warmup',-1,-1)
 for b in range(24):
  for pos,n in enumerate(('control','known') if b%2==0 else ('known','control')):run(n,'timed',b,pos)
