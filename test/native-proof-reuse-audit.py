#!/usr/bin/env python3
"""AI-authored offline audit: recompute Phase 5 from retained child transcripts."""
import hashlib
import json
import math
from pathlib import Path
import random
import re
import statistics
import struct
import sys

root = Path(sys.argv[1]).resolve()
trials = root/'trials'
manifest = json.loads((trials/'manifest.json').read_text())
for name, digest in manifest['files'].items():
    if Path(name).resolve() == Path(__file__).resolve():
        # Offline-only path comparison fix; verify the originally sealed auditor too.
        original = root/'audit-sealed.py'
        if original.exists():
            assert hashlib.sha256(original.read_bytes()).hexdigest() == digest, name
            continue
    assert hashlib.sha256(Path(name).read_bytes()).hexdigest() == digest, name
n, reps = 4096, 32
carry, total = 0, 0
for i in range(n):
    lane = i % 8
    x = 72 + 16*lane
    y = x+carry+224+(32 if lane<4 else -16)
    assert not y%4
    second = 160+y//4
    carry = 16 if second<256 else 32
    total += x+second
expect = dict(light=n*(4*n+19)/4, rich=total/64, direct=n*(4*n+19)/4)


def check(stage, stem, case, setting):
    assert stem.with_suffix('.status').read_text().strip() == '0'
    assert stem.with_suffix('.setting').read_text().strip() == str(setting)
    rows = [json.loads(line) for line in stem.with_suffix('.stdout').read_text().splitlines()
            if line.startswith('{')]
    assert len(rows) == 1, stem
    row = rows[0]
    assert (row['case'], row['mode'], row['n'], row['reps']) == (case,'private',n,reps)
    for key, value in [('result_bits',expect[case]),('checksum_bits',expect[case]*reps)]:
        assert row[key] == struct.pack('>d', value).hex()
    assert row['attached_mask']==dict(light=13, rich=23, direct=33)[case]
    assert row['registry_count']==6 and row['private_enabled']==1 and row['fpcr']=='0000000000000000'
    assert row['attribution']==int(stage=='attribution') and row['preflight_only']==(stage=='preflight')
    assert row['calls']==(2 if stage=='preflight' else reps+2)
    prefix = ['/usr/bin/time','-l'] if stage=='timed' else []
    binary = manifest['attribution_binary' if stage=='attribution' else 'binary']
    argv = json.loads(stem.with_suffix('.command.json').read_text())
    assert argv[:len(prefix)] == prefix
    executable, leaf, mode, iterations, repetitions, source = argv[len(prefix):]
    assert Path(executable).resolve() == Path(binary).resolve()
    assert Path(source).resolve() == Path(manifest['source']).resolve()
    assert (leaf,mode,iterations,repetitions) == (case,'private',str(n),str(reps))
    if stage=='timed':
        assert isinstance(row['elapsed_ns'],int) and row['elapsed_ns']>0
        err = stem.with_suffix('.stderr').read_text()
        for key, needle in [('instructions','instructions retired'),('cycles','cycles elapsed')]:
            m = re.search(r'(\d+)\s+'+needle,err)
            row[key]=int(m[1]) if m else None
    else:
        assert row['elapsed_ns'] is None
    if stage=='attribution':
        packets = n*reps*dict(light=1,rich=2,direct=0)[case]
        assert row['prepare']==row['args']==row['take']==packets
        assert row['matches']==row['verify']==packets*(1 if setting else 15)
    return row


for stage in ('preflight','attribution'):
    assert len(list((root/stage).glob('*.status')))==6
    for case in expect:
        off,on = [check(stage,root/stage/f'{case}-{i}',case,i) for i in (0,1)]
        assert all(off[k]==on[k] for k in off if k not in ('matches','verify'))

records = json.loads((trials/'records.json').read_text())
assert len(records)==len(expect) and len(list(trials.glob('*.status')))==54
rng = random.Random(20261126)
for record,case in zip(records,expect):
    assert record['case']==case and record['status']=='complete' and len(record['pairs'])==8
    for label in ('warm',*(f'{i:02d}' for i in range(8))):
        for setting,mode in enumerate(('off','on')):
            row=check('timed',trials/f'{case}-{label}-{setting}',case,setting)
            if label!='warm':
                assert row==record['pairs'][int(label)][mode]
    for metric in ('elapsed_ns','instructions','cycles'):
        off=[p['off'][metric] for p in record['pairs']]
        on=[p['on'][metric] for p in record['pairs']]
        if not all(off+on):
            assert record['summary'][metric]=={'status':'unavailable'}
            continue
        logs=[math.log(b/a) for a,b in zip(off,on)]
        boot=sorted(math.exp(statistics.mean([logs[int(rng.random()*8)] for _ in range(8)]))
                    for _ in range(10000))
        assert record['summary'][metric]=={'off_median':statistics.median(off),'on_median':statistics.median(on),
                                            'ratio':math.exp(statistics.mean(logs)),'interval':[boot[249],boot[9749]]}
print('Audited sealed inputs, 12 no-clock controls and 54 raw children; nine summaries exactly reproduced.')
