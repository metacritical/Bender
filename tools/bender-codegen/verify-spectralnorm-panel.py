#!/usr/bin/env python3
"""AI-authored read-only audit of a frozen Spectralnorm timing pilot.

Verifies manifest structure, frozen input bytes and retained stdout/stderr.
Does not execute workloads, authenticate execution, or certify that sampled
telemetry captures all contention.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
import re
import statistics
import sys


ARMS = ('vm', 'plain', 'native', 'sbcl', 'sbcl-best')
ORACLE = 'f9d5b5e3eb7657cf1bbba4cc856651864df9cd9fd9a6be9b9bc5fcbb67150deb'
ROOT = Path('/private/tmp/spectralnorm-clbg5500.I2xroz')
SOURCE_ROOT = Path('/private/tmp/tvec-inline-qualify.c0pzFz/checkout/bench/benchmarksgame')
FROZEN = '4dcb5c57efeda68b4c5269e6da527b5611309b6ea46464ad3aa49ad6630ee4e1'


def need(ok, why):
    if not ok:
        raise ValueError(why)


def design():
    rows = [tuple(ARMS[(i+j) % 5] for j in (0, 1, 4, 2, 3)) for i in range(5)]
    rows.extend(row[::-1] for row in rows[:])
    random.Random(47).shuffle(rows)
    return [list(row) for row in rows]


def positive(value):
    return type(value) in (float, int) and math.isfinite(value) and value > 0


def quiet(samples, minimum):
    need(len(samples) >= minimum, 'missing guard samples')
    for s in samples:
        load, cpu = s['load'][0], s['hottest_background'][2]
        need(s['ok'] is True and 0 <= load <= 4 and 0 <= cpu < 80,
             'quiet guard not satisfied')


def verify(m):
    need(m['status'] == 'complete guarded pilot', f'not a complete guarded pilot: {m["status"]}')
    need(m['target'] == 5500 and m['oracle'] == ORACLE, 'benchmark target/oracle drift')
    need((m['load_max'], m['background_cpu_strict_max'], m['sample_s']) == (4, 80, 2), 'guard policy drift')
    order = design()
    need(m['orders'] == order and m['warmup'] == list(reversed(ARMS)), 'order design drift')
    need(len(m['preflight']) == 4, 'wrong preflight sample count')
    quiet(m['preflight'], 4)
    blocks = m['blocks']
    need(len(blocks) == 11, 'wrong block count')
    for i, (b, expected) in enumerate(zip(blocks, [m['warmup'], *order]), -1):
        need(b['index'] == i and b['order'] == expected and b['accepted'] is True and 'veto' not in b,
             f'invalid block {i}')
        quiet(b['telemetry'], 6)
        need(set(b['arms']) == set(ARMS), f'incomplete arms in block {i}')
        for arm, sample in b['arms'].items():
            need(sample['returncode'] == 0 and sample['stdout_sha256'] == ORACLE,
                 f'output/exit mismatch in {i}/{arm}')
            need(positive(sample['process_wall_s']), f'nonpositive/nonfinite wall in {i}/{arm}')
            if arm.startswith('sbcl'):
                need(positive(sample['sbcl_kernel_s']), f'nonpositive/nonfinite SBCL kernel in {i}/{arm}')
    stats = m['wall_comparisons']
    need(set(stats) == {f'{a}/{b}' for a in ARMS[:3] for b in ARMS[3:]}, 'wrong comparisons')
    for a in ARMS[:3]:
        for b in ARMS[3:]:
            row = stats[f'{a}/{b}']
            d = [math.log(x['arms'][a]['process_wall_s']/x['arms'][b]['process_wall_s']) for x in blocks[1:]]
            mean = statistics.mean(d)
            margin = 2.262157 * statistics.stdev(d) / math.sqrt(len(d))
            intended = [math.exp(x) for x in (mean, mean-margin, mean+margin, *d)]
            actual = [row['wall_ratio'], *row['interval95'], *row['ratios']]
            need(len(row['interval95']) == 2 and len(row['ratios']) == 10 and
                 all(positive(s) and math.isclose(s, t, rel_tol=1e-12) for s, t in zip(actual, intended)),
                 f'wall comparison mismatch: {a}/{b}')


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def frozen_contract():
    path = ROOT/'verified.json'
    raw = path.read_bytes()
    need(hashlib.sha256(raw).hexdigest() == FROZEN, 'frozen exactness receipt drift')
    index = json.loads(raw)
    required = {str(path): FROZEN, str(ROOT/'upstream-5500.stdout'): ORACLE}
    required.update({str(SOURCE_ROOT/key): h for key, h in index['sources'].items()})
    commands = {a: index['runs']['5500'][a] for a in ARMS}
    for arm, r in commands.items():
        if arm.startswith('sbcl'):
            required[r['env']['BENCH_FASL']] = r['artifact_sha256']
            required[r['cmd'][0]] = index['sbcl_exe']
        else:
            required[r['cmd'][0]] = r['artifact_sha256']
    return commands, required


def verify_artifacts(m, folder):
    commands, required = frozen_contract()
    need(m['commands'] == commands and m['inputs'] == required, 'frozen inputs or commands drift')
    for path, digest in required.items():
        need(sha(Path(path)) == digest, f'input hash mismatch: {path}')
    for b in m['blocks']:
        for arm, r in b['arms'].items():
            stem = folder/f'{b["index"]}-{arm}'
            output = stem.with_suffix('.stdout')
            need(output.stat().st_size == 12 and output.read_bytes() == b'1.274224153\n',
                 f'output bytes changed: {output}')
            text = stem.with_suffix('.stderr').read_text()
            if arm == 'native':
                need(re.findall(r'^native_init: available (\d+) frame executors$', text, re.M) == ['3'],
                     f'wrong native registration: {stem}')
            if arm.startswith('sbcl'):
                match = re.findall(r'^kernel_s=(\d+\.\d+)$', text, re.M)
                need(len(match) == 1 and positive(float(match[0])) and float(match[0]) == r['sbcl_kernel_s'],
                     f'SBCL kernel receipt drift: {stem}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_bytes())
        verify(manifest)
        verify_artifacts(manifest, args.manifest.parent)
    except (OSError, KeyError, TypeError, IndexError, ValueError, OverflowError) as ex:
        print(f'panel rejected: {ex}', file=sys.stderr)
        return 1
    print('Spectralnorm pilot: frozen launch contract, 55 retained outputs, and six wall comparisons verified.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
