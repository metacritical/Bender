#!/usr/bin/env python3
"""Sequential paired G0a comparisons. Count and normal timing runs are separate.
Run only after correctness jobs finish. Raw logs and load samples are kept.
"""
import argparse
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import time

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--pairs', type=int, default=5)
p.add_argument('--max-load', type=float, default=6.0)
p.add_argument('--ttfx', type=Path)
p.add_argument('--counts', action='store_true', help='require a BENDER_ALLOC_COUNT build')
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=False)
root = Path.cwd()
binary = root / 'build/bender'
env = {k: v for k, v in os.environ.items() if not k.startswith(('BENDER_', 'JANET_'))}
env.update(BENDER_NO_PROFILE='1', BENDER_LANES='0')
if a.counts:
    env['BENDER_ALLOC_COUNT'] = '1'
suites = 'array boot buffer compile corelib destructure ev fiber-capture gc-stress lazy marsh math multimethod parse peg pp proc specials string struct table tuple value vm'.split()
count = re.compile(r'alloc-count gc=(\d+) buffers=(\d+) bytes=(\d+)')
records = []

def gate():
    while os.getloadavg()[0] > a.max_load:
        print('waiting for load gate', flush=True)
        time.sleep(10)
    return os.getloadavg()

def run(kind, pair, mode):
    load = gate()
    e = env.copy()
    if mode == 0:
        e['BENDER_SCRATCH_BUFFERS'] = '0'
    # Enabled arm leaves the switch unset, exactly the shipping default.
    if kind == 'strings':
        commands = [[str(binary), 'bench/results/alloc-census-fb62f304/workloads/strings.ben', '20000']]
        cwd = root
        data = None
    elif kind == 'suites':
        commands = [[str(binary), 'test/suite-' + s + '.ben'] for s in suites]
        cwd = root
        data = None
    else:
        commands = [[str(binary), 'bin/ttfx-cli.ben', '--seed', '42', '--bench', 'decrypt']]
        cwd = a.ttfx
        data = ('The quick brown fox jumps over the lazy dog, again and again and again ok\n' * 22).encode()
    prefix = a.output / f'{kind}-{pair}-{mode}'
    totals = [0, 0, 0]
    probe_file = prefix.with_suffix('.alloc').resolve()
    if a.counts:
        e['BENDER_ALLOC_COUNT_OUT'] = str(probe_file)
    elapsed = 0.0
    codes = []
    details = []
    with prefix.with_suffix('.stdout').open('wb') as out, prefix.with_suffix('.stderr').open('wb') as err:
        for command in commands:
            before_probe = probe_file.stat().st_size if probe_file.exists() else 0
            start = time.perf_counter()
            r = subprocess.run(command, env=e, cwd=cwd, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            duration = time.perf_counter() - start
            elapsed += duration
            probe = probe_file.read_bytes()[before_probe:] if a.counts and probe_file.exists() else r.stderr
            own_counts = [tuple(map(int, m.groups())) for m in count.finditer(probe.decode(errors='replace'))]
            details.append(dict(command=command, seconds=duration, exit=r.returncode,
                                gc=sum(c[0] for c in own_counts), buffers=sum(c[1] for c in own_counts)))
            codes.append(r.returncode)
            out.write(r.stdout)
            err.write(r.stderr)
            for match in count.finditer(probe.decode(errors='replace')):
                totals = [x + int(y) for x, y in zip(totals, match.groups())]
    record = dict(kind=kind, pair=pair, scratch=mode, seconds=elapsed, gc=totals[0], buffers=totals[1], bytes=totals[2], exits=codes, load=load, commands=details)
    records.append(record)
    (a.output / 'runs.json').write_text(json.dumps(records, indent=2) + '\n')
    print(f'{kind} pair={pair} scratch={mode} s={elapsed:.6f} gc={totals[0]} buffers={totals[1]} exits={sorted(set(codes))}', flush=True)
    if any(codes) or (a.counts and totals[0] == 0):
        raise SystemExit('benchmark command failed or allocation probe missing')

for kind in ['strings', 'suites'] + (['ttfx'] if a.ttfx else []):
    for pair in range(a.pairs):
        for mode in ([0, 1] if pair % 2 == 0 else [1, 0]):
            run(kind, pair, mode)
summary = {}
for kind in sorted({r['kind'] for r in records}):
    rows = {mode: [r for r in records if r['kind'] == kind and r['scratch'] == mode] for mode in [0, 1]}
    off, on = [statistics.median(r['seconds'] for r in rows[mode]) for mode in [0, 1]]
    gc_off, gc_on = [statistics.median(r['gc'] for r in rows[mode]) for mode in [0, 1]]
    summary[kind] = dict(off_seconds=off, on_seconds=on, wall_percent=100 * (on / off - 1), off_gc=gc_off, on_gc=gc_on, gc_removed=gc_off - gc_on, gc_reduction_percent=100 * (1 - gc_on / gc_off) if gc_off else None, off_buffers=statistics.median(r['buffers'] for r in rows[0]), on_buffers=statistics.median(r['buffers'] for r in rows[1]))
(a.output / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
print(json.dumps(summary, indent=2))
