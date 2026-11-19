#!/usr/bin/env python3
"""AI-authored 24 balanced serial blocks; full output/counters verified."""
import hashlib,json,os,random,re,subprocess,time
from pathlib import Path
D=Path(__file__).resolve().parent;m=json.load(open('/tmp/poll-visible-failclosed-qyj_t6t8/manifest.json'));old=json.load(open(D.parent/'mandel-residency-audit/arms.json'));sb=next(a for a in old['workloads'][0]['arms'] if a['name']=='sbcl-inline');sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest();work=[]
for w in m['workloads']:
 arms=[{'name':a['name'],'argv':[a['path']]+a['argv'],'artifacts':{a['path']:a['sha256']}} for a in w['arms']]
 if w['name']=='mandelbrot':arms.append(sb)
 random.Random(20261118).shuffle(arms);work.append({'name':w['name'],'expected':w['arms'][0]['stdout_sha256'],'arms':arms})
def run(w,a,phase,b,pos,f):
 for p,h in a['artifacts'].items():
  if sha(p)!=h:raise RuntimeError('hash drift '+p)
 t=time.perf_counter_ns();p=subprocess.run(['/usr/bin/time','-l']+a['argv'],capture_output=True,env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'));sec=(time.perf_counter_ns()-t)/1e9;raw=p.stderr.decode(errors='replace')
 def count(x):
  z=re.search(r'(\d+)\s+'+x,raw);return int(z.group(1)) if z else None
 r=dict(workload=w['name'],arm=a['name'],phase=phase,block=b,position=pos,argv=a['argv'],seconds=sec,instructions=count('instructions retired'),cycles=count('cycles elapsed'),exit_status=p.returncode,digest=hashlib.sha256(p.stdout).hexdigest(),bytes=len(p.stdout),stderr=raw);f.write(json.dumps(r)+'\n');f.flush();os.fsync(f.fileno())
 if p.returncode or r['digest']!=w['expected'] or None in (r['instructions'],r['cycles']):raise RuntimeError('failed: '+json.dumps(r))
with (D/'raw.jsonl').open('x') as f:
 f.write(json.dumps({'phase':'metadata','workloads':work,'uname':list(os.uname()),'date':subprocess.check_output(['date','-u']).decode().strip(),'seed':20261118})+'\n');f.flush()
 for w in work:
  for a in w['arms']:run(w,a,'warmup',-1,-1,f)
 for b in range(24):
  for w in work:
   a=w['arms'];s=(b//2)%len(a);a=a[s:]+a[:s]
   if b%2:a=list(reversed(a))
   for pos,arm in enumerate(a):run(w,arm,'timed',b,pos,f)
