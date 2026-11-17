#!/usr/bin/env python3
"""AI-authored frozen 4-case, 8-triplet offline backend experiment."""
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

p=argparse.ArgumentParser();p.add_argument('manifest',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
m=json.loads(a.manifest.read_text())
required={'name','n','repetitions','result_bits','frontier_hash','checksum_bits','source_words_hash','slotcount','header','resume','fpcr'}
for case in m['cases']:
    if not required.issubset(case):raise RuntimeError('incomplete case oracle')
for name,value in m['files'].items():
    if hashlib.sha256(Path(name).read_bytes()).hexdigest()!=value:raise RuntimeError('changed input: '+name)
a.output.mkdir(parents=True,exist_ok=False)
(a.output/'manifest.json').write_bytes(a.manifest.read_bytes())
env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','SBCL_','STUDY_'))}
env.update(m['environment'])
rng=random.Random(20261120)
records=[]

def child(case,backend,label):
    command=[m['executable'],case['name'],backend,str(case['n']),'0.25',str(case['repetitions']),m['source']]
    proc=subprocess.Popen(['/usr/bin/time','-l',*command],text=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE,start_new_session=True,env=env)
    timeout=False
    try:out,err=proc.communicate(timeout=120)
    except subprocess.TimeoutExpired:
        timeout=True;os.killpg(proc.pid,signal.SIGKILL);out,err=proc.communicate()
    for suffix,text in [('stdout',out),('stderr',err),('status','timeout' if timeout else str(proc.returncode))]:
        (a.output/(label+'.'+suffix)).write_text(text)
    (a.output/(label+'.command.json')).write_text(json.dumps(command)+'\n')
    if timeout or proc.returncode:raise RuntimeError(label+' failed; no retry')
    rows=[json.loads(line) for line in out.splitlines() if line.startswith('{')]
    if len(rows)!=1:raise RuntimeError(label+' missing/ambiguous JSON')
    row=rows[0]
    if row.get('preflight_only') is not False or row['instrumented']:raise RuntimeError(label+' wrong measurement mode')
    if not isinstance(row['elapsed_ns'],int) or row['elapsed_ns']<=0:raise RuntimeError(label+' invalid elapsed interval')
    if row['study']!='offline-native-backend' or row['roi']!='region+common-boundary+full-frame-hash' or row['preflight_calls']!=1 or row['source_vm_oracle'] is not True or row['fpcr']!=case['fpcr']:raise RuntimeError(label+' scope/oracle/environment mismatch')
    for key in ['case','backend','n','repetitions','result_bits','frontier_hash','checksum_bits','source_words_hash','slotcount','header','resume']:
        want=backend if key=='backend' else case['name'] if key=='case' else case.get(key)
        if want is not None and row[key]!=want:raise RuntimeError(label+' mismatch '+key)
    if row['scale_bits']!='3fd0000000000000' or row['state_bytes']!=1816:raise RuntimeError(label+' argument/layout mismatch')
    for key,pat in [('process_instructions',r'(\d+)\s+instructions retired'),('process_cycles',r'(\d+)\s+cycles elapsed')]:
        match=re.search(pat,err);row[key]=int(match[1]) if match else None
    return row

def summary(triplets,key,backend):
    if any(t[x][key] is None or t[x][key]<=0 for t in triplets for x in ['c',backend]):return {'status':'unavailable-or-clock-floor'}
    logs=[math.log(t[backend][key]/t['c'][key]) for t in triplets]
    bs=sorted(math.exp(statistics.mean(rng.choices(logs,k=8))) for _ in range(10000))
    return {'c_median':statistics.median(t['c'][key] for t in triplets),'backend_median':statistics.median(t[backend][key] for t in triplets),'backend_c_geomean':math.exp(statistics.mean(logs)),'paired_bootstrap95':[bs[249],bs[9749]]}

for case in m['cases']:
    r={'case':case['name'],'status':'in-progress','triplets':[]};records.append(r)
    try:
        for backend in ['c','llvm','arm']:child(case,backend,case['name']+'-warmup-'+backend)
        for i in range(8):
            order=[['c','llvm','arm'],['llvm','arm','c'],['arm','c','llvm']][i%3]
            t={'index':i,'order':order}
            for backend in order:t[backend]=child(case,backend,f"{case['name']}-triplet-{i:02d}-{backend}")
            r['triplets'].append(t)
            (a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n')
            print(case['name'],i,' '.join(f'{x}={t[x]["elapsed_ns"]}' for x in order),flush=True)
        r['status']='complete'
        r['summary']={metric:{backend:summary(r['triplets'],metric,backend) for backend in ['llvm','arm']} for metric in ['elapsed_ns','process_instructions','process_cycles']}
    except Exception as exc:
        r['status']='failed-no-comparison';r['error']=str(exc);print(case['name'],'FAILED',str(exc),flush=True)
    (a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n')
print(json.dumps([{k:v for k,v in r.items() if k!='triplets'} for r in records],indent=2))
if any(r['status']!='complete' for r in records):raise SystemExit(1)
