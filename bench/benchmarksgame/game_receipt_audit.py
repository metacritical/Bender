"""AI-authored strict read-only audit of whole-process Game receipt format.

The caller supplies independently prepared commands and oracle/input paths.
This validates recorded data, not launch authorization or observed host quiet.
"""
import hashlib
import json
import math
import re
from pathlib import Path

ARMS = ('bender-native', 'julia', 'sbcl', 'sbcl-best', 'c', 'rust')
CASES = ('fasta', 'binary-trees', 'mandelbrot', 'revcomp', 'k-nucleotide',
         'regex-redux', 'nbody', 'spectralnorm', 'fannkuch')


def need(ok,reason):
    if not ok: raise ValueError(reason)


def unique(items):
    d=dict(items); need(len(d)==len(items),'duplicate JSON key'); return d


def J(f):
    def invalid(s): raise ValueError('nonfinite JSON: '+s)
    def finite(s):
        v=float(s); need(math.isfinite(v),'nonfinite JSON: '+s); return v
    return json.loads(Path(f).read_text(),object_pairs_hook=unique,parse_constant=invalid,parse_float=finite)


def equals(a,b):
    return json.dumps(a,sort_keys=True,allow_nan=False)==json.dumps(b,sort_keys=True,allow_nan=False)


def H(f):
    h=hashlib.sha256()
    with Path(f).open('rb') as r:
        for b in iter(lambda:r.read(1<<20),b''): h.update(b)
    return h.hexdigest()


def fields(row, keys):
    return isinstance(row, dict) and row.keys() == keys


def number(value):
    return type(value) is int or (type(value) is float and math.isfinite(value))


def regular(path):
    return not path.is_symlink() and path.is_file()


def processes(rows,key):
    need(isinstance(rows,list),'invalid process rows'); flagged=False
    for r in rows:
        need(fields(r, {'pid','cpu_percent','command',key}) and type(r['pid']) is int and r['pid']>0 and type(r[key]) is bool and isinstance(r['command'],str) and r['command'] and number(r['cpu_percent']) and r['cpu_percent']>15,'invalid process sample')
        lower=r['command'].lower(); webkit='webkit' in lower and ('content' in lower or 'gpu' in lower)
        if not webkit: need(r[key]==any(x in lower for x in ('anton','blueant','c0ntext','windowserver')),'non-WebKit exemption drift')
        flagged |= not r[key]
    return flagged


def attempt(load,pair,index):
    need(fields(load, {'pair','attempt','before','after','samples','flagged'}) and type(load['pair']) is type(load['attempt']) is int and (load['pair'],load['attempt'])==(pair,index),'attempt order/identity drift')
    for k in ('before','after'):
        need(isinstance(load[k],list) and len(load[k])==3 and all(number(v) and v>=0 for v in load[k]),'invalid load average')
    samples=load['samples']; need(isinstance(samples,list) and len(samples)>0,'sample stream empty'); dirty=False; prev=0
    for s in samples:
        need(fields(s, {'time_ns','processes_over_15_percent'}) and type(s['time_ns']) is int and s['time_ns']>prev,'sample clock unordered'); prev=s['time_ns']; dirty |= processes(s['processes_over_15_percent'],'exempt')
    need(load['flagged'] is dirty,'flag does not match raw sample'); return dirty


def verify_trial(row,stem,cmd,stdin,digest,oracle,arm):
    for suffix in ('.json','.stdout','.stderr'):
        f=stem.with_suffix(suffix); need(regular(f),'missing or nonregular trial artifact')
    payload=J(stem.with_suffix('.json')); keys={'argv','stdin','status','elapsed_ns','kernel_s','stdout_sha256','stdout_bytes','environment'}
    need(fields(payload, keys) and equals(row,{**payload,'pair':row['pair'],'attempt':row['attempt'],'arm':arm}),'summary/raw JSON drift')
    env={k:v for k,v in cmd[1].items() if k.startswith(('BENCH_','BENDER_')) or k in ('LC_ALL','CC')}
    need(payload['argv']==cmd[0] and payload['environment']==env and payload['stdin']==(str(stdin) if stdin else None),'trial command, stdin or logged environment drift')
    elapsed=payload['elapsed_ns']; need(type(payload['status']) is int and payload['status']==0 and type(elapsed) is int and elapsed>0,'bad status or elapsed time')
    out=stem.with_suffix('.stdout'); need(type(payload['stdout_bytes']) is int and out.stat().st_size==payload['stdout_bytes'] and H(out)==payload['stdout_sha256']==digest,'raw output mismatch')
    if oracle.suffix=='.out': need(out.read_bytes()==oracle.read_bytes(),'oracle bytes differ')
    err=stem.with_suffix('.stderr').read_text(errors='replace'); markers=re.findall(r'^kernel_s=([0-9]+\.[0-9]+)$',err,re.M)
    if arm in ('sbcl', 'sbcl-best'):
        need(len(markers)==1 and math.isfinite(float(markers[0])) and type(payload['kernel_s']) is float and payload['kernel_s']==float(markers[0]) and payload['kernel_s']>=0,'SBCL marker mismatch')
    else:
        need(not markers and payload['kernel_s'] is None,'unexpected kernel marker')
    return elapsed


def row_audit(folder,entry,loads,commands,oracle,stdin):
    need(folder.is_dir() and not folder.is_symlink(), "nonlocal row directory")
    need(oracle.suffix in ('.out', '.sha256'), 'bad oracle suffix')
    tokens = oracle.read_text().split() if oracle.suffix == '.sha256' else []
    digest = H(oracle) if oracle.suffix == '.out' else (tokens[0].lower() if tokens else '')
    need(re.fullmatch('[0-9a-f]{64}',digest) is not None,'bad oracle digest')
    need(fields(entry, {'runs','skips','oracle','oracle_sha256','pair_attempts'}) and entry['skips']=={} and entry['oracle']==str(oracle) and entry['oracle_sha256']==digest and equals(entry['pair_attempts'],loads),'result scope, oracle or attempt list drift');
    raw = entry['runs']
    need(isinstance(raw, list) and isinstance(loads, list), 'invalid trial arrays')
    seen=set(); accepted={a:{} for a in ARMS}; step=ix=retries=0
    for b in range(-1,6):
        order=ARMS[b%len(ARMS):]+ARMS[:b%len(ARMS)]
        for k in range(2):
            need(step<len(loads),'missing attempt'); dirty=attempt(loads[step],b,k); step+=1; retries+=k
            for a in order:
                need(ix<len(raw),'incomplete arm set'); run=raw[ix]; ix+=1;
                need(isinstance(run, dict) and type(run.get('pair')) is type(run.get('attempt')) is int and (run['pair'],run['attempt'],run.get('arm'))==(b,k,a),'arm rotation chronology drift'); stem=folder/f'{b:03d}-{k}-{a}'; seen.update(f'{stem.name}.{s}' for s in ('json','stdout','stderr'))
                t=verify_trial(run,stem,commands[a],stdin,digest,oracle,a)
                if not dirty and b>=0: accepted[a][b]=t
            if not dirty: break
        else: raise ValueError('no clean whole-block attempt')
    need(step==len(loads) and ix==len(raw) and seen=={v.name for v in folder.iterdir()},'extra attempt, arm or file'); return accepted,retries


def audit(root, commands, oracles):
    """Read all nine rows of a fresh perf packet; return clean samples, not scores.

    commands maps case/arm to (argv, env); oracles maps case to (path, stdin).
    Get both mappings from independent preparation, not the trial logs.
    This is a format audit, not provenance, seal, or work-equivalence checking.
    """
    root = Path(root)
    manifest_file, results_file = root/'manifest.json', root/'results.json'
    need(not root.is_symlink() and regular(manifest_file) and regular(results_file),
         'nonlocal or missing receipt')
    manifest = J(manifest_file)
    m = manifest.get('measurement') if isinstance(manifest, dict) else None
    expected = {'size':'perf', 'arms':list(ARMS), 'programs':list(CASES),
                'pairs':6, 'warmups':1, 'timeout_seconds':120,
                'preflight_mode':'quiet-and-pair-guarded', 'skip_config':{'perf':{}}}
    need(fields(m, expected.keys() | {'quiet_readings','pair_loads'}) and
         all(equals(m[k],v) for k,v in expected.items()), 'measurement scope, bypass, or resumption drift')
    quiet = m['quiet_readings']
    need(isinstance(quiet, list) and len(quiet) == 2, 'missing quiet windows')
    for i, w in enumerate(quiet, 1):
        need(fields(w, {'window','processes_over_15_percent'}) and
             type(w['window']) is int and w['window'] == i and
             not processes(w['processes_over_15_percent'], 'excluded'), 'preflight contamination or order drift')
    trials = root/'trials'
    need(not trials.is_symlink() and trials.is_dir(), 'nonlocal or missing trials directory')
    need(not (root/'interrupted').exists() and not (root/'interrupted').is_symlink(), 'interrupted trials')
    results, loads = J(results_file), m['pair_loads']
    need(isinstance(results, dict) and isinstance(loads, dict) and
         results.keys() == loads.keys() == set(CASES) == {p.name for p in trials.iterdir()},
         'missing or extra program rows')
    out = {}
    for case in CASES:
        samples, retries = row_audit(trials/case,results[case],loads[case],commands[case],*oracles[case])
        out[case] = {'raw_elapsed_ns':samples, 'retries_including_warmup':retries}
    return out
