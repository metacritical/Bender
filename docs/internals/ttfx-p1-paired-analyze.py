#!/usr/bin/env python3
"""Analyze the adjacent recorded P1 JSON; no measurement is performed."""
import json
import math
import random
import statistics
import sys
from pathlib import Path

ARMS = ('source', 'aot', 'native', 'sbcl')
PAIRS = (('source', 'aot'), ('aot', 'native'), ('native', 'sbcl'))
METRICS = ('wall', 'kernel')
SEED = 20261124
RESAMPLES = 10000


def analyze(rows):
    rounds = {}
    for row in rows:
        if row['phase'] != 'sample':
            continue
        arm, number = row['arm'], row['round']
        if arm not in ARMS or arm in rounds.setdefault(number, {}):
            raise ValueError(f'invalid or duplicate arm in round {number}: {arm}')
        if any(not math.isfinite(row[m]) or row[m] <= 0 for m in METRICS):
            raise ValueError(f'invalid timing in round {number}: {arm}')
        rounds[number][arm] = row
    if len(rounds) != 16 or any(set(r) != set(ARMS) for r in rounds.values()):
        raise ValueError('expected 16 complete sample rounds')
    ordered = [rounds[n] for n in sorted(rounds)]
    medians = {m: [statistics.median(r[a][m] for r in ordered) for a in ARMS]
               for m in METRICS}
    rng = random.Random(SEED)
    ratios = []
    for metric in METRICS:
        for numerator, denominator in PAIRS:
            logs = [math.log(r[numerator][metric] / r[denominator][metric]) for r in ordered]
            estimate = math.exp(statistics.mean(logs))
            boot = sorted(math.exp(statistics.mean(rng.choices(logs, k=len(logs))))
                          for _ in range(RESAMPLES))
            ratios.append((metric, numerator, denominator, estimate, boot[250], boot[9750]))
    return medians, ratios


def main():
    rows = json.loads(Path(__file__).with_name('ttfx-p1-paired-data.json').read_text())
    medians, ratios = analyze(rows)
    lines = []
    for metric in METRICS:
        lines.append(f"{metric} medians: " + ' / '.join(format(x, '.10g') for x in medians[metric]))
    for metric, num, den, estimate, low, high in ratios:
        lines.append(f'{metric} {num} / {den}: {estimate:.4f} [{low:.4f}, {high:.4f}]')
    output = '\n'.join(lines)
    print(output)
    if sys.argv[1:] == ['--check']:
        if output != EXPECTED:
            raise SystemExit('expected-output check FAILED')
        print('expected-output check passed')
    elif sys.argv[1:]:
        raise SystemExit('usage: ttfx-p1-paired-analyze.py [--check]')


EXPECTED = '''wall medians: 0.042991417 / 0.038264167 / 0.0276953545 / 0.0342409585
kernel medians: 0.035739 / 0.03132 / 0.02055 / 0.0105805
wall source / aot: 1.1341 [1.1199, 1.1546]
wall aot / native: 1.3867 [1.3785, 1.3950]
wall native / sbcl: 0.7873 [0.7557, 0.8163]
kernel source / aot: 1.1531 [1.1415, 1.1688]
kernel aot / native: 1.5229 [1.5140, 1.5315]
kernel native / sbcl: 1.9374 [1.9018, 1.9725]'''

if __name__ == '__main__':
    main()
