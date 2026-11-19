#!/usr/bin/env python3
"""AI-authored fixed six-case benchmark study. No tuning or replacement trials."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import random
import re
import signal
import statistics
import subprocess

p=argparse.ArgumentParser()
p.add_argument('manifest',type=Path)
p.add_argument('output',type=Path)
a=p.parse_args()
m=json.loads(a.manifest.read_text())
for name,value in m['files'].items():
    if hashlib.sha256(Path(name).read_bytes()).hexdigest()!=value:
        raise RuntimeError('frozen input changed: '+name)
a.output.mkdir(parents=True,exist_ok=False)
(a.output/'manifest.json').write_text(json.dumps(m,indent=2)+'\n')
results=[]
rng=random.Random(20261119)

def run(case,mode,label):
    command=case['commands'][mode]
    env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','SBCL_','STUDY_')) and k not in ('N','SCALE','REPS')}
    env.update(m['environment'])
    proc=subprocess.Popen(['/usr/bin/time','-l',*command],stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE,text=True,start_new_session=True,env=env)
    timeout=False
    try:out,err=proc.communicate(timeout=120)
    except subprocess.TimeoutExpired:
        timeout=True;os.killpg(proc.pid,signal.SIGKILL);out,err=proc.communicate()
    for suffix,text in [('stdout',out),('stderr',err),('status','timeout' if timeout else str(proc.returncode))]:
        (a.output/(label+'.'+suffix)).write_text(text)
    if timeout or proc.returncode:raise RuntimeError(label+' child failed; no retry')
    row=json.loads(out)
    if row['case']!=case['name'] or row['n']!=case['n'] or row['scale']!=case['scale'] or row['repetitions']!=case['repetitions']:
        raise RuntimeError(label+' input mismatch')
    if row['checksum_bits'].lower()!=case['checksum_bits'].lower():
        raise RuntimeError(label+' checksum mismatch')
    if mode=='sbcl' and row['mode']!='sbcl':raise RuntimeError('wrong SBCL mode')
    if mode!='sbcl' and row['mode']!=mode:raise RuntimeError('wrong Bender mode')
    for key,pattern in [('process_instructions',r'(\d+)\s+instructions retired'),('process_cycles',r'(\d+)\s+cycles elapsed')]:
        match=re.search(pattern,err);row[key]=int(match[1]) if match else None
    return row

def summarize(pairs,key):
    if any(p[x][key] is None for p in pairs for x in ['native','sbcl']):return None
    if any(p[x][key]<=0 for p in pairs for x in ['native','sbcl']):return {'status':'clock-floor-or-zero'}
    logs=[math.log(p['sbcl'][key]/p['native'][key]) for p in pairs]
    boot=sorted(math.exp(statistics.mean(rng.choices(logs,k=8))) for _ in range(10000))
    return {'native_median':statistics.median(p['native'][key] for p in pairs),
            'sbcl_median':statistics.median(p['sbcl'][key] for p in pairs),
            'sbcl_native_geomean':math.exp(statistics.mean(logs)),
            'paired_bootstrap95':[boot[249],boot[9749]]}

for case in m['cases']:
    record={'name':case['name'],'status':'in-progress','pairs':[]}
    results.append(record)
    try:
        record['interpreter_observation']=run(case,'interpreter',case['name']+'-interpreter-only')
        for mode in ['native','sbcl']:run(case,mode,case['name']+'-warmup-'+mode)
        for index in range(8):
            order=['native','sbcl'] if index%2==0 else ['sbcl','native']
            pair={'index':index,'order':order}
            for mode in order:pair[mode]=run(case,mode,f"{case['name']}-pair-{index:02d}-{mode}")
            record['pairs'].append(pair)
            (a.output/'records.json').write_text(json.dumps(results,indent=2)+'\n')
            print(case['name'],index,' '.join(f'{mode}={pair[mode]["elapsed_ns"]}' for mode in order),flush=True)
        record['status']='complete'
        record['summary']={key:summarize(record['pairs'],key) for key in ['elapsed_ns','process_instructions','process_cycles']}
    except Exception as exc:
        record['status']='failed-no-comparison';record['error']=str(exc)
        print(case['name'],'FAILED',str(exc),flush=True)
    (a.output/'records.json').write_text(json.dumps(results,indent=2)+'\n')
print(json.dumps([{k:v for k,v in r.items() if k!='pairs'} for r in results],indent=2))
if any(r['status']!='complete' for r in results):raise SystemExit(1)
