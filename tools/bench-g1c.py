#!/usr/bin/env python3
"""Sequential paired lane-pages switch benchmark. Normal binary, load-gated."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import time

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--only', nargs='*', default=['churn', 'flat', 'wave', 'density'])
p.add_argument('--pairs', type=int, default=3)
p.add_argument('--wave-pairs', type=int, default=7)
p.add_argument('--max-load', type=float, default=6)
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=False)
root = Path.cwd()
binary = root / 'build/bender'
base_env = {k: v for k, v in os.environ.items() if not k.startswith(('BENDER', 'JANET'))}
base_env.update(BENDER_NO_PROFILE='1', BENDER_GC_ARENA='1')
(a.output / 'provenance.json').write_text(json.dumps(dict(
    revision=subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip(),
    binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
    arms='one normal binary: BENDER_LANE_PAGES=0 vs UNSET',
    environment=base_env, max_load=a.max_load), indent=2) + '\n')
cases = []
if 'churn' in a.only:
    cases += [(f'churn{n}', ['bench/results/g1b-trim/rss-after-churn.ben', str(n)], {}, a.pairs) for n in [100000, 200000, 400000]]
if 'flat' in a.only:
    cases += [(f'flat{n}', ['bench/results/pid-review-gates/rss-flat.ben', str(n)], {}, a.pairs) for n in [100000, 200000, 400000]]
if 'wave' in a.only:
    cases += [('wave1M', ['bench/cross-runtime/wave.ben', '1000000'], {'BENDER_LANES': '0'}, a.wave_pairs)]
if 'density' in a.only:
    cases += [(f'density{n}', ['bench/results/g1a-arena/density.ben', str(n)], {'BENDER_LANES': '0'}, a.pairs) for n in [100000, 300000]]
records = []
for label, command, extra, pairs in cases:
    for pair in range(pairs):
        for mode in ([0, 1] if pair % 2 == 0 else [1, 0]):
            while os.getloadavg()[0] > a.max_load:
                print('waiting for load gate', flush=True)
                time.sleep(10)
            env = dict(base_env, **extra)
            if mode == 0:
                env['BENDER_LANE_PAGES'] = '0'
            load = os.getloadavg()
            started = time.monotonic()
            r = subprocess.run(['/usr/bin/time', '-l', str(binary)] + command, env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=900)
            prefix = a.output / f'{label}-{pair}-{mode}'
            prefix.with_suffix('.stdout').write_text(r.stdout)
            prefix.with_suffix('.stderr').write_text(r.stderr)
            rec = dict(label=label, pair=pair, lane_pages=mode, exit=r.returncode,
                       wall_s=time.monotonic() - started, load=load)
            peak = re.search(r'(\d+)\s+maximum resident set size', r.stderr)
            if peak:
                rec['peak_rss'] = int(peak[1])
            if label.startswith('churn'):
                m = re.search(r'base_mib=([\d.]+) peak_mib=([\d.]+) after_mib=([\d.]+) after_over_base=([\d.]+)', r.stdout)
                if m:
                    rec.update(zip(['base_mib', 'peak_mib', 'after_mib', 'value'], map(float, m.groups())))
            elif label.startswith('flat'):
                m = re.search(r'registered=(\d+) pid_live=(\d+) lane_majors=(\d+)', r.stderr)
                if m:
                    rec.update(registered=int(m[1]), pid_live=int(m[2]), lane_majors=int(m[3]), value=rec['peak_rss'])
            elif label.startswith('wave'):
                m = re.search(r'result=(\d+) spawn_ms=(\d+) wave_ms=(\d+) total_ms=(\d+)', r.stderr)
                if m:
                    rec.update(result=int(m[1]), spawn_ms=int(m[2]), wave_ms=int(m[3]), value=int(m[4]))
            else:
                m = re.search(r'resident_before=(\d+) resident_after=(\d+)', r.stdout)
                if m:
                    rec.update(resident_before=int(m[1]), value=int(m[2]))
            records.append(rec)
            (a.output / 'runs.json').write_text(json.dumps(records, indent=2) + '\n')
            print(label, pair, mode, {k: rec.get(k) for k in ['exit', 'value', 'after_mib', 'peak_rss', 'load']}, flush=True)
            if rec['exit'] or 'value' not in rec:
                raise SystemExit('failed benchmark; inspect raw logs')
summary = {}
for label, *_ in cases:
    rows = {m: [r for r in records if r['label'] == label and r['lane_pages'] == m] for m in [0, 1]}
    values = {m: [r['value'] for r in rows[m]] for m in [0, 1]}
    summary[label] = dict(off_median=statistics.median(values[0]), on_median=statistics.median(values[1]),
                          off_range=[min(values[0]), max(values[0])], on_range=[min(values[1]), max(values[1])])
    summary[label]['ratio'] = summary[label]['on_median'] / summary[label]['off_median']
(a.output / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
print(json.dumps(summary, indent=2))
