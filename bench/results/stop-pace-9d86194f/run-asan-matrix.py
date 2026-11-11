#!/usr/bin/env python3
"""AI-authored serial ASan gate, stops on first new failure (no retries)."""
import json
from pathlib import Path
import subprocess

out = Path('bench/results/stop-pace-9d86194f')
suites = [
    # Original API matrix expanded to all six current map suites.
    'proc-map', 'proc-map-liveness', 'proc-map-lifecycle', 'proc-map-resources',
    'proc-map-saturated', 'proc-map-yield-contract', 'proc', 'ev', 'lane-code-cache',
    'p2-stop-pace', 'p2-stop-busy',
    # Same relevant GC/heap/lane coverage as asan-arena, plus stop-specific gates.
    'gc-arena', 'gc-stress', 'gc-minor', 'gc-slab-pages', 'gc-owner0-barrier',
    'gc-queued-fiber-mark', 'gc-lazy-attach', 'process-heaps', 'fiber-capture',
    'marsh', 'lazy', 'lanes', 'lane-stop-wake', 'ev-deinit-uaf',
    'p2-drain-build-bound', 'p2-runnext-fair', 'proc-spawn-return', 'proc-uniform',
    'gc-proc-chain-depth', 'gc-shallow-mark-order', 'lane-pool-owner', 'pid-directory']
rows = []
for arena in ('0', '1'):
    for suite in suites + ['straggler']:
        name = 'full-asan-a' + arena + '-' + suite
        argv = (['sh', 'test/suite-lane-stop-straggler.sh'] if suite == 'straggler'
                else ['./build/bender', 'test/suite-' + suite + '.ben'])
        code = subprocess.call(['python3', str(out / 'run-case.py'), name, arena] + argv)
        record = json.loads((out / (name + '.json')).read_text())
        log = (out / (name + '.stderr')).read_text(errors='replace') + (out / (name + '.stdout')).read_text(errors='replace')
        ok = code == 0 and 'ERROR: AddressSanitizer' not in log
        rows.append(dict(name=name, exit=code, ok=ok, wall_s=record['wall_s']))
        (out / 'full-asan-summary.json').write_text(json.dumps(dict(
            planned=2 * (len(suites) + 1), executed=len(rows), passed=sum(r['ok'] for r in rows),
            cases=rows, complete=len(rows) == 2 * (len(suites) + 1)), indent=2) + '\n')
        if not ok:
            raise SystemExit(1)
