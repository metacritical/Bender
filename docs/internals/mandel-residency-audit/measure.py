#!/usr/bin/env python3
"""AI-authored sequential balanced full-process capture; aborts on any mismatch."""
import hashlib,json,os,random,re,subprocess,sys,time
from pathlib import Path
D=Path(__file__).resolve().parent; m=json.loads(Path(sys.argv[1]).read_text());assert m['frozen'];seed=20261118

def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def run(w,a,phase,block,pos,f):
 for p,h in a['artifacts'].items():
  if sha(p)!=h: raise RuntimeError('artifact drift '+p)
 t=time.perf_counter_ns();p=subprocess.run(['/usr/bin/time','-l']+a['argv'],env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'),stdout=subprocess.PIPE,stderr=subprocess.PIPE);elapsed=(time.perf_counter_ns()-t)/1e9
 raw=p.stderr.decode(errors='replace')
 def count(s):
  z=re.search(r'(\d+)\s+'+s,raw);return int(z.group(1)) if z else None
 row=dict(workload=w['name'],arm=a['name'],phase=phase,block=block,position=pos,argv=a['argv'],seconds=elapsed,instructions=count('instructions retired'),cycles=count('cycles elapsed'),status=p.returncode,stdout_sha256=hashlib.sha256(p.stdout).hexdigest(),stdout_bytes=len(p.stdout),stderr=raw)
 f.write(json.dumps(row)+'\n');f.flush();os.fsync(f.fileno())
 if p.returncode or row['stdout_sha256']!=w['stdout_sha256'] or row['instructions'] is None or row['cycles'] is None:raise RuntimeError('failed observation: '+json.dumps(row))
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps(dict(phase='metadata',manifest=m,seed=seed,uname=list(os.uname()),date=subprocess.check_output(['date','-u']).decode().strip()))+'\n');f.flush();orders={}
 for w in m['workloads']:
  order=list(w['arms']);random.Random(seed).shuffle(order);orders[w['name']]=order
  for a in order:run(w,a,'warmup',-1,-1,f)
 assert len({len(x['arms']) for x in m['workloads']})==1
 k=len(m['workloads'][0]['arms'])
 for b in range(12*k):
  for w in m['workloads']:
   a=orders[w['name']];n=len(a);q=(b//2)%n;a=a[q:]+a[:q]
   if b%2:a=list(reversed(a))
   for pos,arm in enumerate(a):run(w,arm,'timed',b,pos,f)
