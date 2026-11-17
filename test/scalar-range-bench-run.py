#!/usr/bin/env python3
"""AI-authored fixed one-site proof before/after full-call experiment."""
import argparse,hashlib,json,math,os,random,re,signal,statistics,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('manifest',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
m=json.loads(a.manifest.read_text())
for f,h in m['files'].items():
    if hashlib.sha256(Path(f).read_bytes()).hexdigest()!=h:raise RuntimeError('changed artifact '+f)
for c in m['cases']:
    if not {'name','n','repetitions','result_bits','checksum_bits'}.issubset(c):raise RuntimeError('incomplete oracle')
a.output.mkdir(parents=True,exist_ok=False);(a.output/'manifest.json').write_bytes(a.manifest.read_bytes())
env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','SBCL_','STUDY_','PREFLIGHT_')) and k not in ['CASE','N','SCALE','REPS']};env.update(m['environment'])
rng=random.Random(20261122);records=[]
def child(case,variant,label):
    cmd=[m[variant],case['name'],'native',str(case['n']),'0.25',str(case['repetitions']),m['source']]
    e={**env,'BENDER_NATIVE_SCALAR_RANGE':'1' if variant=='after' else '0'}
    q=subprocess.Popen(['/usr/bin/time','-l',*cmd],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env=e,start_new_session=True);timeout=False
    try:out,err=q.communicate(timeout=120)
    except subprocess.TimeoutExpired:timeout=True;os.killpg(q.pid,signal.SIGKILL);out,err=q.communicate()
    for suffix,t in [('stdout',out),('stderr',err),('status','timeout' if timeout else str(q.returncode)),('command.json',json.dumps(cmd))]:(a.output/(label+'.'+suffix)).write_text(t+'\n')
    if timeout or q.returncode:raise RuntimeError(label+' failed; no retry')
    rows=[json.loads(s) for s in out.splitlines() if s.startswith('{')]
    if len(rows)!=1:raise RuntimeError(label+' ambiguous JSON')
    x=rows[0]
    for key in ['n','repetitions','result_bits','checksum_bits']:
        if x[key]!=case[key]:raise RuntimeError(label+' oracle mismatch '+key)
    if x['case']!=case['name'] or x['scale']!=0.25 or x['preflight_only'] is not False:raise RuntimeError(label+' arguments mismatch')
    if not isinstance(x['elapsed_ns'],int) or x['elapsed_ns']<=0:raise RuntimeError(label+' invalid clock interval')
    if x['actual_calls']!=case['repetitions']+1 or x['timed_calls']!=case['repetitions'] or x['preflight_calls']!=1:raise RuntimeError(label+' call count mismatch')
    if x['mode']!='native' or x['range_requested']!=int(variant=='after') or x['write_tags_requested']!=0 or x['activation'] or x['telemetry'] or x['hooks_enabled'] or x.get('range_hooks_enabled',False):raise RuntimeError(label+' wrong variant/instrumentation')
    if x['fp_policy']!='finite-binary64' or x['fpcr']!='0000000000000000' or x['registry_count']!=4 or x['native_possible']!=1 or x['quantum']!=0 or not x['polls_enabled'] or x['scalar_loop']!=1 or x['weighted_numeric_loop']!=0:raise RuntimeError(label+' runtime policy mismatch')
    want='cutoff' if case['name']=='branch-copy' else 'opaque' if case['name']=='branch-root' else 'none'
    if x['third_arg']!=want or x['cutoff_bits']!=('4000000000000000' if want=='cutoff' else None) or x['root_mode']!=('opaque' if want=='opaque' else None):raise RuntimeError(label+' third argument mismatch')
    if x['s4']!=7 or x['checksum_expected_only'] or x['preflight']:raise RuntimeError(label+' wrong full-call observation policy')
    expected=[('branch-weighted',1,2,14),('branch-extra',2,2,18),('branch-copy',3,3,16),('branch-root',4,3,17)]
    if len(x['descriptors'])!=4:raise RuntimeError(label+' missing descriptor')
    for d,(name,identity,arity,words) in zip(x['descriptors'],expected):
        if (d['name'],d['id'],d['arity'],d['words'],d['flags'])!=(name,identity,arity,words,1625030656):raise RuntimeError(label+' descriptor source mismatch')
        if not d['full_identity'] or d['attached']!=(d['name']==case['name']) or any(d[k] is not None for k in ['raw_hooks','scalar_hooks','range_hooks','native_entries','native_ops']):raise RuntimeError(label+' invalid descriptor/hook state')
    for key,pat in [('process_instructions',r'(\d+)\s+instructions retired'),('process_cycles',r'(\d+)\s+cycles elapsed')]:
        z=re.search(pat,err);x[key]=int(z[1]) if z else None
    return x

def summarize(pairs,key):
    if any(t[b][key] is None or t[b][key]<=0 for t in pairs for b in ['before','after']):return {'status':'unavailable'}
    logs=[math.log(t['after'][key]/t['before'][key]) for t in pairs];bs=sorted(math.exp(statistics.mean(rng.choices(logs,k=8))) for _ in range(10000))
    return {'before_median':statistics.median(t['before'][key] for t in pairs),'after_median':statistics.median(t['after'][key] for t in pairs),'after_before_geomean':math.exp(statistics.mean(logs)),'paired_bootstrap95':[bs[249],bs[9749]]}
for case in m['cases']:
    r={'case':case['name'],'status':'in-progress','pairs':[]};records.append(r)
    try:
        for b in ['before','after']:child(case,b,case['name']+'-warmup-'+b)
        for i in range(8):
            order=['before','after'] if i%2==0 else ['after','before'];t={'index':i,'order':order}
            for b in order:t[b]=child(case,b,f"{case['name']}-pair-{i:02d}-{b}")
            r['pairs'].append(t);(a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n');print(case['name'],i,' '.join(f'{b}={t[b]["elapsed_ns"]}' for b in order),flush=True)
        r['status']='complete';r['summary']={k:summarize(r['pairs'],k) for k in ['elapsed_ns','process_instructions','process_cycles']}
    except Exception as e:r['status']='failed-no-comparison';r['error']=str(e);print('FAILED',case['name'],str(e),flush=True)
    (a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n')
print(json.dumps([{k:v for k,v in r.items() if k!='pairs'} for r in records],indent=2))
if any(r['status']!='complete' for r in records):raise SystemExit(1)
