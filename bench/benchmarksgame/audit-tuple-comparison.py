#!/usr/bin/env python3
"""AI-authored offline audit of the retained Benchmarks Game trial records."""
import hashlib
import json
import math
import random
import statistics
import sys
from pathlib import Path

root = Path(sys.argv[1])
manifest = json.loads((root/'manifest.json').read_text())
results = json.loads((root/'results.json').read_text())
builds = json.loads((root/'builds.json').read_text())
coverage_path = root/'work-profile-summary.json'
coverage = json.loads(coverage_path.read_text()) if coverage_path.is_file() else None
assert list(results) == list(manifest['cases']) == list(builds)
if coverage is not None:
    assert list(results) == list(coverage)

rng = random.Random(manifest['seed'])
pairs = manifest['pairs']
observations = 0
comparisons = 0
for case, pre in manifest['cases'].items():
    c = builds[case]
    assert all(c[a]['status']==0 and not c[a]['tuple_emitted'] for a in ('off','default'))
    assert c['off']['native_sha256']==c['default']['native_sha256']
    if coverage is not None:
        assert coverage[case]['off']==coverage[case]['on']
    assert not results[case]['failures']
    for arm in pre['valid']:
        assert pre['rows'][arm]['small']['status']==0
        assert pre['rows'][arm]['perf']['status']==0
        assert pre['rows'][arm]['perf']['stdout_sha256']==pre['oracle']
    arms = [a for a in ('off','default','sbcl') if a in pre['valid']]
    times = {a:[] for a in arms}
    for i in range(-1,pairs):
        for arm in arms:
            stem = root/'trials'/case/f'{i:02d}-{arm}'
            trial = json.loads(stem.with_suffix('.json').read_text())
            assert trial['status']==0 and trial['elapsed_ns']>0
            assert trial['stdout_sha256']==pre['oracle']
            assert trial['argv']==pre['rows'][arm]['perf']['argv']
            assert trial['stdin']==pre['rows'][arm]['perf']['stdin']
            # Full raw output in the live run, compact hashes in the archive.
            out = stem.with_suffix('.stdout')
            if out.is_file():
                assert out.stat().st_size==trial['stdout_bytes']
                assert hashlib.sha256(out.read_bytes()).hexdigest()==pre['oracle']
            if i>=0:
                times[arm].append(trial['elapsed_ns'])
            observations += 1
    assert times==results[case]['times']
    want = {}
    for a,b in (('off','default'),('sbcl','default')):
        if a not in times or b not in times:
            continue
        logs = [math.log(y/x) for x,y in zip(times[a],times[b])]
        # Match compare-tuples.py exactly: the seeded audit must consume the
        # same PRNG operations as the producer, not merely draw from the same
        # distribution with a different random-selection implementation.
        samples = sorted(math.exp(statistics.mean(rng.choices(logs, k=pairs)))
                         for _ in range(10000))
        want[f'{b}/{a}'] = dict(control_ns=statistics.median(times[a]),
                               comparison_ns=statistics.median(times[b]),
                               comparison_over_control=math.exp(statistics.mean(logs)),
                               interval=[samples[249],samples[9749]])
        comparisons += 1
    assert want==results[case]['comparisons']
assert len(list((root/'trials').glob('*/*.json')))==observations
suffix = ' and nine coverage controls' if coverage is not None else ''
print(f'Audited {observations} warm/retained runs, {comparisons} paired summaries, all output identities{suffix}.')
