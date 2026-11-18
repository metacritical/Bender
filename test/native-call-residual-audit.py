#!/usr/bin/env python3
"""AI-authored offline audit of the sealed Phase 4 study; launches no workloads."""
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
manifest = json.loads((root/'trials/manifest.json').read_text())
for name, digest in manifest['files'].items():
    assert hashlib.sha256(Path(name).read_bytes()).hexdigest() == digest, name

def json_out(stem):
    assert stem.with_suffix('.status').read_text().strip() == '0', stem
    rows = [json.loads(l) for l in stem.with_suffix('.stdout').read_text().splitlines() if l.startswith('{')]
    assert len(rows) == 1, stem
    return rows[0]

n, reps = 4096, 32
# Independent integer-unit calculation (64ths): no reuse of the runner oracle.
carry = total = 0
for i in range(n):
    lane = i & 7
    x = 72 + 16*lane
    y = x + carry + 224 + (32 if lane < 4 else -16)
    assert y % 4 == 0
    second = 160 + y//4
    carry = 16 if second < 256 else 32
    total += second+x
light = n*(4*n+19)/4
expect = dict(light=light, rich=total/64, direct=light)

def check(row, case, mode):
    assert (row['case'],row['mode'],row['n'],row['reps']) == (case,mode,n,reps)
    assert row['result_bits'] == struct.pack('>d', expect[case]).hex()
    assert row['checksum_bits'] == struct.pack('>d', reps*expect[case]).hex()

for stage in ('preflight', 'attribution'):
    for case in expect:
        for mode in ('public','private','interpreter'):
            row = json_out(root/stage/f'{case}-{mode}')
            check(row, case, mode)
            assert row['elapsed_ns'] is None
            if stage == 'attribution':
                want = n*reps*(2 if case=='rich' else 1) if mode=='private' and case!='direct' else 0
                assert all(row[k]==want for k in ('prepare','args','take'))

trials = root/'trials'
records = json.loads((trials/'records.json').read_text())
rng = random.Random(20261125)
for record, case in zip(records, expect, strict=True):
    assert record['case'] == case and record['status'] == 'complete' and len(record['pairs']) == 8
    for label in ('warm', *(f'{i:02d}' for i in range(8))):
        for mode in ('public','private'):
            stem = trials/f'{case}-{label}-{mode}'
            row = json_out(stem)
            check(row, case, mode)
            assert row['elapsed_ns'] > 0
            assert json.loads(stem.with_suffix('.command.json').read_text()) == [
                '/usr/bin/time','-l',manifest['binary'],case,mode,str(n),str(reps),manifest['source']]
            if label == 'warm':
                continue
            stderr = stem.with_suffix('.stderr').read_text()
            for key, suffix in [('instructions','instructions retired'),('cycles','cycles elapsed')]:
                match = re.search(r'(\d+)\s+'+suffix, stderr)
                row[key] = int(match[1]) if match else None
            assert row == record['pairs'][int(label)][mode]
    for metric in ('elapsed_ns','instructions','cycles'):
        pub = [p['public'][metric] for p in record['pairs']]
        prv = [p['private'][metric] for p in record['pairs']]
        if not all(pub+prv):
            assert record['summary'][metric] == {'status':'unavailable'}
            continue
        logs = [math.log(q/p) for p,q in zip(pub,prv)]
        # Random.choices has an explicit floor(U*8) equal-weight rule.
        samples = sorted(math.exp(statistics.mean([logs[int(rng.random()*8)] for _ in range(8)]))
                         for _ in range(10000))
        assert record['summary'][metric] == {
            'public_median':statistics.median(pub), 'private_median':statistics.median(prv),
            'ratio':math.exp(statistics.mean(logs)), 'interval':[samples[249],samples[9749]]}
assert len(list(trials.glob('*.status'))) == 54
print('Audited sealed hashes, 18 no-clock children, 54 timed/warmup children, and all nine summaries.')
