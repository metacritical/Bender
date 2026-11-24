#!/usr/bin/env python3
"""AI-authored offline audit of paired benchmark records and provenance."""
import hashlib
import json
import math
import random
import statistics
import sys
from pathlib import Path

root = Path(sys.argv[1])
m = json.loads((root/'manifest.json').read_text())
results = json.loads((root/'results.json').read_text())
assert m['schema_version'] == 2
for path, digest in m['files'].items():
    assert hashlib.sha256(Path(path).read_bytes()).hexdigest() == digest, path
rng = random.Random(m['seed'])
observations = 0
for case, spec in m['cases'].items():
    times = {arm: [] for arm in m['arms']}
    kernels = {arm: [] for arm in m['arms'] if arm.startswith('sbcl')}
    for i in range(-1, m['pairs']):
        for arm in m['arms']:
            stem = root/'trials'/case/f'{i:02d}-{arm}'
            row = json.loads(stem.with_suffix('.json').read_text())
            output = stem.with_suffix('.stdout').read_bytes()
            assert row['status'] == 0 and row['elapsed_ns'] > 0
            assert hashlib.sha256(output).hexdigest() == spec['oracle'] == row['stdout_sha256']
            if m['size'] == 'small':
                assert output == Path(spec['reference']).read_bytes()
            if arm in kernels:
                assert row['kernel_s'] is not None and row['kernel_s'] >= 0
            if i >= 0:
                times[arm].append(row['elapsed_ns'])
                if arm in kernels:
                    kernels[arm].append(row['kernel_s'])
            observations += 1
    assert times == results[case]['times'] and kernels == results[case]['kernel_s']
    comparisons = {}
    if 'default' in m['arms']:
        for arm in m['arms']:
            if arm == 'default':
                continue
            logs = [math.log(y/x) for x, y in zip(times[arm], times['default'])]
            samples = sorted(math.exp(statistics.mean(rng.choices(logs, k=m['pairs']))) for _ in range(10000))
            comparisons[f'default/{arm}'] = dict(control_ns=statistics.median(times[arm]), comparison_ns=statistics.median(times['default']), comparison_over_control=math.exp(statistics.mean(logs)), interval=[samples[249], samples[9749]])
    assert comparisons == results[case]['comparisons']
assert len(list((root/'trials').glob('*/*.json'))) == observations
print(f'Audited {observations} warm/retained runs, output identities, hashes and paired summaries.')
