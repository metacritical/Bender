#!/usr/bin/env python3
"""AI-authored fixed full-function verified-C/SBCL paired study."""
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
for f,h in m['files'].items():
    if hashlib.sha256(Path(f).read_bytes()).hexdigest()!=h:raise RuntimeError('changed artifact '+f)
for c in m['cases']:
    if not {'name','n','repetitions','result_bits','checksum_bits'}.issubset(c):raise RuntimeError('incomplete case oracle')
a.output.mkdir(parents=True,exist_ok=False);(a.output/'manifest.json').write_bytes(a.manifest.read_bytes())
env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','SBCL_','STUDY_','PREFLIGHT_')) and k not in ['CASE','N','SCALE','REPS']};env.update(m['environment'])
rng=random.Random(20261121);records=[]

def child(case,mode,label):
    if mode=='bender':command=[m['bender'],case['name'],'native',str(case['n']),'0.25',str(case['repetitions']),m['source']];e=env.copy()
    else:
        command=[m['sbcl'],'--noinform','--no-sysinit','--no-userinit','--non-interactive','--load',m['fasl'],'--eval','(scalar-sbcl:main)']
        e={**env,'CASE':case['name'],'N':str(case['n']),'SCALE':'0.25','REPS':str(case['repetitions'])}
    p=subprocess.Popen(['/usr/bin/time','-l',*command],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env=e,start_new_session=True)
    timeout=False
    try:out,err=p.communicate(timeout=120)
    except subprocess.TimeoutExpired:
        timeout=True;os.killpg(p.pid,signal.SIGKILL);out,err=p.communicate()
    for suffix,text in [('stdout',out),('stderr',err),('status','timeout' if timeout else str(p.returncode))]:
        (a.output/(label+'.'+suffix)).write_text(text)
    (a.output/(label+'.command.json')).write_text(json.dumps(command)+'\n')
    if timeout or p.returncode:raise RuntimeError(label+' failed; no retry')
    rows=[json.loads(l) for l in out.splitlines() if l.startswith('{')]
    if len(rows)!=1:raise RuntimeError(label+' ambiguous JSON')
    x=rows[0]
    for key in ['n','repetitions','result_bits','checksum_bits']:
        if x[key]!=case[key]:raise RuntimeError(label+' oracle mismatch '+key)
    if x['case']!=case['name'] or x['scale']!=0.25 or x['preflight_only'] is not False:raise RuntimeError(label+' input/mode mismatch')
    if not isinstance(x['elapsed_ns'],int) or x['elapsed_ns']<=0:raise RuntimeError(label+' invalid elapsed interval')
    if x['preflight_calls']!=1 or x['actual_calls']!=case['repetitions']+1 or x['timed_calls']!=case['repetitions'] or x['fp_policy']!='finite-binary64':raise RuntimeError(label+' call-count/FP-policy mismatch')
    want_third='cutoff' if case['name']=='branch-copy' else 'opaque' if case['name']=='branch-root' else 'none'
    if x['third_arg']!=want_third or x['cutoff_bits']!=('4000000000000000' if want_third=='cutoff' else None) or x['root_mode']!=('opaque' if want_third=='opaque' else None):raise RuntimeError(label+' third argument mismatch')
    if mode=='bender':
        if x['mode']!='native' or x['activation'] or x['telemetry'] or x['hooks_enabled'] or x['fpcr']!='0000000000000000' or x['registry_count']!=4 or x['native_possible']!=1 or x['quantum']!=0 or not x['polls_enabled'] or x['scalar_loop']!=1 or x['weighted_numeric_loop']!=0:raise RuntimeError(label+' wrong native execution policy')
        for d in x['descriptors']:
            if not d['full_identity'] or d['attached']!=(d['name']==case['name']) or d['raw_hooks'] is not None:raise RuntimeError(label+' descriptor/telemetry mismatch')
    else:
        if x['mode']!='sbcl' or x['fp_rounding_mode']!='nearest' or x['fp_effective_traps']!=[] or x['fp_fast_mode'] or x['clock']!='get-internal-real-time' or x['internal_time_units_per_second']!=m['sbcl_clock_units']:raise RuntimeError(label+' wrong Lisp policy/clock')
    for key,pat in [('process_instructions',r'(\d+)\s+instructions retired'),('process_cycles',r'(\d+)\s+cycles elapsed')]:
        match=re.search(pat,err);x[key]=int(match[1]) if match else None
    return x

def summary(pairs,key):
    if any(t[b][key] is None or t[b][key]<=0 for t in pairs for b in ['bender','sbcl']):return {'status':'unavailable'}
    logs=[math.log(t['sbcl'][key]/t['bender'][key]) for t in pairs]
    samples=sorted(math.exp(statistics.mean(rng.choices(logs,k=8))) for _ in range(10000))
    return {'bender_median':statistics.median(t['bender'][key] for t in pairs),'sbcl_median':statistics.median(t['sbcl'][key] for t in pairs),'sbcl_bender_geomean':math.exp(statistics.mean(logs)),'paired_bootstrap95':[samples[249],samples[9749]]}

for case in m['cases']:
    r={'case':case['name'],'status':'in-progress','pairs':[]};records.append(r)
    try:
        for b in ['bender','sbcl']:child(case,b,case['name']+'-warmup-'+b)
        for i in range(8):
            order=['bender','sbcl'] if i%2==0 else ['sbcl','bender'];t={'index':i,'order':order}
            for b in order:t[b]=child(case,b,f"{case['name']}-pair-{i:02d}-{b}")
            r['pairs'].append(t);(a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n')
            print(case['name'],i,' '.join(f'{b}={t[b]["elapsed_ns"]}' for b in order),flush=True)
        r['status']='complete';r['summary']={metric:summary(r['pairs'],metric) for metric in ['elapsed_ns','process_instructions','process_cycles']}
    except Exception as e:r['status']='failed-no-comparison';r['error']=str(e);print('FAILED',case['name'],str(e),flush=True)
    (a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n')
print(json.dumps([{k:v for k,v in r.items() if k!='pairs'} for r in records],indent=2))
if any(r['status']!='complete' for r in records):raise SystemExit(1)
