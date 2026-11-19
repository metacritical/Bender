#!/usr/bin/env python3
"""AI-authored preregistered output-checked, sequential block runner."""
import hashlib,json,os,random,re,subprocess,sys,time
from pathlib import Path
HERE=Path(__file__).resolve().parent
m=json.loads(Path(sys.argv[1]).read_text()); assert m['frozen']; workloads=m['workloads']; seed=20261118

def sha(path): return hashlib.sha256(Path(path).read_bytes()).hexdigest()
def execute(w,a,phase,block,pos,out):
    assert sha(a['path'])==a['sha256'], 'binary drift'
    cmd=[a['path']]+[str(x) for x in a['args']]; env=dict(os.environ,LC_ALL='C',BENDER_NO_PROFILE='1'); start=time.perf_counter_ns()
    p=subprocess.run(['/usr/bin/time','-l']+cmd,stdout=subprocess.PIPE,stderr=subprocess.PIPE,env=env)
    elapsed=(time.perf_counter_ns()-start)/1e9; raw=p.stderr.decode(errors='replace')
    def count(s):
        r=re.search(r'(\d+)\s+'+s,raw); return int(r.group(1)) if r else None
    row=dict(workload=w['name'],arm=a['name'],phase=phase,block=block,position=pos,argv=cmd,sha256=sha(a['path']),stdout_sha256=hashlib.sha256(p.stdout).hexdigest(),stdout_bytes=len(p.stdout),status=p.returncode,seconds=elapsed,instructions=count('instructions retired'),cycles=count('cycles elapsed'),stderr=raw)
    out.write(json.dumps(row)+'\n'); out.flush(); os.fsync(out.fileno())
    if row['status'] or row['stdout_sha256']!=w['stdout_sha256'] or None in (row['instructions'],row['cycles']): raise RuntimeError('observation failed: '+json.dumps(row))

with (HERE/'raw.jsonl').open('x') as out:
    out.write(json.dumps(dict(phase='metadata',manifest=m,seed=seed,uname=list(os.uname()),date=subprocess.check_output(['date','-u']).decode().strip()))+'\n');out.flush()
    orders={}
    for w in workloads:
        arms=list(w['arms']); assert len(arms) in (2,3); random.Random(seed).shuffle(arms);orders[w['name']]=arms
        for a in arms: execute(w,a,'warmup',-1,-1,out)
    for b in range(24):
        for w in workloads:
            order=orders[w['name']]; k=len(order); shift=(b//2)%k; rev=b%2; order=order[shift:]+order[:shift]
            if rev: order=list(reversed(order))
            for pos,a in enumerate(order): execute(w,a,'timed',b,pos,out)
