#!/usr/bin/env python3
"""AI-authored frozen same-binary private/public full-call study."""
import argparse,hashlib,json,math,os,random,re,signal,statistics,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('manifest',type=Path);p.add_argument('output',type=Path);a=p.parse_args();m=json.loads(a.manifest.read_text())
for f,h in m['files'].items():
    if hashlib.sha256(Path(f).read_bytes()).hexdigest()!=h:raise RuntimeError('changed sealed artifact '+f)
a.output.mkdir(parents=True,exist_ok=False);(a.output/'manifest.json').write_bytes(a.manifest.read_bytes())
env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','SBCL_','STUDY_','PREFLIGHT_')) and k not in ['CASE','N','SCALE','REPS']};env.update(m['environment']);rng=random.Random(20261124);records=[]
def child(case,mode,label):
    cmd=[m['binary'],case['name'],mode,str(case['calls']),m['source']];q=subprocess.Popen(['/usr/bin/time','-l',*cmd],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env=env,start_new_session=True);timeout=False
    try:out,err=q.communicate(timeout=120)
    except subprocess.TimeoutExpired:timeout=True;os.killpg(q.pid,signal.SIGKILL);out,err=q.communicate()
    for suf,t in [('stdout',out),('stderr',err),('status','timeout' if timeout else str(q.returncode)),('command.json',json.dumps(cmd))]:(a.output/(label+'.'+suf)).write_text(t+'\n')
    if timeout or q.returncode:raise RuntimeError(label+' failed; no retry')
    rows=[json.loads(s) for s in out.splitlines() if s.startswith('{')]
    if len(rows)!=1:raise RuntimeError(label+' ambiguous JSON')
    x=rows[0]
    for k in ['calls','result_bits','checksum_bits']:
        if x[k]!=case[k]:raise RuntimeError(label+' oracle mismatch '+k)
    if x['case']!=case['name'] or x['mode']!=mode or x['a']!=2.25 or x['b']!=.5:raise RuntimeError(label+' wrong input/mode')
    if x['preflight_only'] or x['checksum_expected_only'] or not isinstance(x['elapsed_ns'],int) or x['elapsed_ns']<=0:raise RuntimeError(label+' invalid timed record')
    if x['expected_result_bits']!=case['result_bits'] or x['expected_checksum_bits']!=case['checksum_bits']:raise RuntimeError(label+' internal oracle mismatch')
    if x['attachment_calls']!=1 or x['preflight_calls']!=1 or x['actual_calls']!=case['calls']+2 or x['timed_calls']!=case['calls']:raise RuntimeError(label+' wrong call counts')
    if x['private_enabled']!=int(mode=='private') or x['private_compiled']!=1 or x['raw_packet_transport']!=(mode=='private') or x['telemetry'] or x['activation'] or x['hooks_enabled'] or x['runtime_counters'] is not None:raise RuntimeError(label+' wrong private/instrumentation policy')
    if x['registry_count']!=4 or x['native_possible']!=1 or x['fp_policy']!='finite-binary64' or x['fpcr']!='0000000000000000' or x['quantum']!=0 or not x['polls_enabled'] or x['call_gc_checks_expected']!=3 or not x['boxed_frames_retained']:raise RuntimeError(label+' wrong runtime policy')
    if len(x['descriptors'])!=4:raise RuntimeError(label+' missing descriptors')
    for d,e in zip(x['descriptors'],case['descriptors']):
        for k in ['name','id','flags','arity','words','word_hash_fnv1a64','full_identity','sidecar_identity','attached']:
            if d[k]!=e[k]:raise RuntimeError(label+' descriptor mismatch '+k)
        if any(d[k] is not None for k in ['hooks','cold_hooks','preflight_hooks','timed_hooks']):raise RuntimeError(label+' timed instrumentation')
    for key,pat in [('process_instructions',r'(\d+)\s+instructions retired'),('process_cycles',r'(\d+)\s+cycles elapsed')]:
        z=re.search(pat,err);x[key]=int(z[1]) if z else None
    return x

def summary(pairs,key):
    if any(t[b][key] is None or t[b][key]<=0 for t in pairs for b in ['public','private']):return {'status':'unavailable'}
    logs=[math.log(t['private'][key]/t['public'][key]) for t in pairs];bs=sorted(math.exp(statistics.mean(rng.choices(logs,k=8))) for _ in range(10000));return {'public_median':statistics.median(t['public'][key] for t in pairs),'private_median':statistics.median(t['private'][key] for t in pairs),'private_public_geomean':math.exp(statistics.mean(logs)),'paired_bootstrap95':[bs[249],bs[9749]]}
for case in m['cases']:
    r={'case':case['name'],'status':'in-progress','pairs':[]};records.append(r)
    try:
        for b in ['public','private']:child(case,b,case['name']+'-warmup-'+b)
        for i in range(8):
            order=['public','private'] if i%2==0 else ['private','public'];t={'index':i,'order':order}
            for b in order:t[b]=child(case,b,f"{case['name']}-pair-{i:02d}-{b}")
            r['pairs'].append(t);(a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n');print(case['name'],i,' '.join(f'{b}={t[b]["elapsed_ns"]}' for b in order),flush=True)
        r['status']='complete';r['summary']={k:summary(r['pairs'],k) for k in ['elapsed_ns','process_instructions','process_cycles']}
    except Exception as e:r['status']='failed-no-comparison';r['error']=str(e);print('FAILED',case['name'],str(e),flush=True)
    (a.output/'records.json').write_text(json.dumps(records,indent=2)+'\n')
print(json.dumps([{k:v for k,v in r.items() if k!='pairs'} for r in records],indent=2))
if any(r['status']!='complete' for r in records):raise SystemExit(1)
