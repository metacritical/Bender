#!/usr/bin/env python3
"""AI-authored paired scalar loop vs loop-tail experiment; audit launches nothing."""
import hashlib
import json
import math
import os
from pathlib import Path
import random
import re
import signal
import statistics
import struct
import subprocess
import sys

CASES = ('linear', 'branch')
N, REPS = 64, 12000


def expected(case):
    if case == 'linear':
        acc = 7 + 3*N*(N+1)//2
        v = acc + 3
    else:
        # Separate signed sum of the n squared terms plus final drift.
        acc = 7 + 3*(2*(1+4) - N*(N+1)*(2*N+1)//6)
        v = acc - 3*(N+1)
    return tuple(struct.pack('>d', x).hex() for x in (v, v*REPS))


def raw(stem, expected_cmd, case, setting, stage):
    assert stem.with_suffix('.status').read_text().strip() == '0', stem
    assert json.loads(stem.with_suffix('.command.json').read_text()) == list(map(str, expected_cmd)), stem
    rows = [json.loads(line) for line in stem.with_suffix('.stdout').read_text().splitlines()
            if line.startswith('{')]
    assert len(rows) == 1, stem
    row = rows[0]
    assert (row['case'], row['setting'], row['attribution'], row['preflight_only']) == (
        case, setting, int(stage=='attribution'), stage=='preflight'), row
    assert row['calls'] == (2 if stage=='preflight' else REPS+2), row
    assert (row['result_bits'],row['checksum_bits']) == expected(case), row
    if stage=='timed':
        assert isinstance(row['elapsed_ns'],int) and row['elapsed_ns']>0
        err = stem.with_suffix('.stderr').read_text()
        for key, needle in [('instructions','instructions retired'),('cycles','cycles elapsed')]:
            m=re.search(r'(\d+)\s+'+needle,err)
            row[key]=int(m[1]) if m else None
    else:
        assert row['elapsed_ns'] is None
    if stage=='attribution':
        assert (row['loop_hits'],row['tail_hits']) == (REPS,setting*REPS), row
    return row


def cmd_for(root, case, setting, stage):
    attr = int(stage=='attribution')
    return (['/usr/bin/time','-l'] if stage=='timed' else []) + [
        str(root/f'tail-{attr}-{setting}'),case,str(root/'source.ben')]


def child(root, case, setting, stage, stem):
    cmd = cmd_for(root,case,setting,stage)
    env={k:v for k,v in os.environ.items() if not k.startswith(('BENDER_','PREFLIGHT_','DYLD_'))}
    env.update(BENDER_NO_PROFILE='1', BENDER_NATIVE_PRIVATE_CALLS='0')
    if stage=='preflight':env.update(PREFLIGHT_ONLY='1')
    p=subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,start_new_session=True)
    try:
        out,err=p.communicate(timeout=120)
        status=p.returncode
    except subprocess.TimeoutExpired:
        os.killpg(p.pid,signal.SIGKILL)
        out,err=p.communicate()
        status='timeout'
    for suffix,payload in [('stdout',out),('stderr',err),('status',str(status).encode()),
                            ('command.json',json.dumps(cmd).encode())]:
        stem.with_suffix('.'+suffix).write_bytes(payload)
    return raw(stem,cmd,case,setting,stage)


def summary(pairs,k,rng):
    if any(not a[k] or not b[k] for a,b in pairs):return {'status':'unavailable'}
    logs=[math.log(b[k]/a[k]) for a,b in pairs]
    sample=sorted(math.exp(statistics.mean(rng.choices(logs,k=8))) for _ in range(10000))
    return {'off_median':statistics.median(a[k] for a,b in pairs),
            'on_median':statistics.median(b[k] for a,b in pairs),
            'ratio':math.exp(statistics.mean(logs)),'interval':[sample[249],sample[9749]]}


def audit_summary(pairs,k,rng):
    a,b=zip(*[(x[k],y[k]) for x,y in pairs])
    if not all(a+b):return {'status':'unavailable'}
    logs=[math.log(y/x) for x,y in zip(a,b)]
    bs=sorted(math.exp(statistics.mean([logs[int(8*rng.random())] for _ in range(8)])) for _ in range(10000))
    return dict(off_median=statistics.median(a),on_median=statistics.median(b),
                ratio=math.exp(statistics.mean(logs)),interval=[bs[249],bs[9749]])


def main(stage, artifact, dest):
    artifact,dest=Path(artifact).resolve(),Path(dest).resolve()
    if stage!='audit':dest.mkdir(exist_ok=False)
    if stage in ('preflight','attribution'):
        rows=[child(artifact,case,i,stage,dest/f'{case}-{i}') for case in CASES for i in (0,1)]
        (dest/'records.json').write_text(json.dumps(rows,indent=2)+'\n')
        return 0
    assert stage in ('timed','audit')
    m=json.loads(artifact.read_text())
    assert all(hashlib.sha256(Path(p).read_bytes()).hexdigest()==d for p,d in m['files'].items())
    root=Path(m['build'])
    if stage=='audit':
        assert (dest/'manifest.json').read_bytes()==artifact.read_bytes()
        assert len(list(dest.glob('*.status')))==36
        records=json.loads((dest/'records.json').read_text())
    else:
        (dest/'manifest.json').write_bytes(artifact.read_bytes())
        records=[]
    rng=random.Random(20261127)
    for ci,case in enumerate(CASES):
        pairs=[]
        def one(setting,label):
            stem=dest/f'{case}-{label}-{setting}'
            if stage=='audit':return raw(stem,cmd_for(root,case,setting,'timed'),case,setting,'timed')
            return child(root,case,setting,'timed',stem)
        record={'case':case,'status':'pending','pairs':pairs}
        try:
            for setting in (0,1):one(setting,'warm')
            for i in range(8):
                results={j:one(j,f'{i:02d}') for j in ((0,1) if i%2==0 else (1,0))}
                pairs.append([results[0],results[1]])
            f=audit_summary if stage=='audit' else summary
            record.update(status='complete',summary={k:f(pairs,k,rng) for k in ('elapsed_ns','instructions','cycles')})
        except Exception as exc:
            if stage=='audit':raise
            record.update(status='failed-no-comparison',error=repr(exc))
            print(exc,file=sys.stderr)
        if stage=='audit':assert records[ci]==record, case
        else:
            records.append(record)
            (dest/'records.json').write_text(json.dumps(records,indent=2)+'\n')
    if stage=='audit':
        for s in ('preflight','attribution'):
            d=Path(m[s]); assert len(list(d.glob('*.status')))==4
            for c in CASES:
                for j in (0,1):raw(d/f'{c}-{j}',cmd_for(root,c,j,s),c,j,s)
        print('Audited all sealed inputs, eight no-clock controls, 36 raw children and six exact summaries.')
    return int(any(r['status']!='complete' for r in records))


if __name__=='__main__':
    raise SystemExit(main(*sys.argv[1:]))
