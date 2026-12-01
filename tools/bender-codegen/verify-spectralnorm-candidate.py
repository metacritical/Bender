#!/usr/bin/env python3
"""AI-authored read-only audit of the frozen two-site Spectralnorm candidate.

This audits a complete native-vs-native diagnostic, not SBCL parity or
provenance of execution. It never loads a manifest's commands as code.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import statistics
import sys

ROOT = Path('/private/tmp/spectralnorm-clbg5500.I2xroz')
CHECKOUT = Path('/private/tmp/tvec-inline-qualify.c0pzFz/checkout')
ORACLE = 'f9d5b5e3eb7657cf1bbba4cc856651864df9cd9fd9a6be9b9bc5fcbb67150deb'
FROZEN = '4dcb5c57efeda68b4c5269e6da527b5611309b6ea46464ad3aa49ad6630ee4e1'
CANDIDATE = ROOT/'r50-order/candidate'
CANDIDATE_SHA = '65ec62b409c205f55eceb20fb806beaeb6664ba35ef09449bd05c7555080f861'
SOURCE_SHA = '314058a00d942ae4ca83a549472d872d266818c2c2ec73ede1975f71239a6a8c'
ORDERS = [['base', 'candidate'], ['candidate', 'base']]*3
WARMUP = ['candidate', 'base']


def need(ok, why):
    if not ok:
        raise ValueError(why)


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def expected_contract():
    manifest = ROOT/'verified.json'
    need(sha(manifest) == FROZEN, 'exactness receipt hash mismatch')
    data = json.loads(manifest.read_bytes())
    files = {str(manifest): FROZEN, str(ROOT/'upstream-5500.stdout'): ORACLE,
             str(CANDIDATE): CANDIDATE_SHA, str(CANDIDATE.with_suffix('.c')): SOURCE_SHA}
    files.update({str(CHECKOUT/'bench/benchmarksgame'/k): v for k, v in data['sources'].items()})
    runs = data['runs']['5500']
    for name in ('vm', 'plain', 'native', 'sbcl', 'sbcl-best'):
        r = runs[name]
        artifact = r['env'].get('BENCH_FASL', r['cmd'][0])
        files[artifact] = r['artifact_sha256']
        if name.startswith('sbcl'):
            files[r['cmd'][0]] = data['sbcl_exe']
    b = runs['native']
    commands = {'base': b, 'candidate': dict(b, cmd=[str(CANDIDATE), *b['cmd'][1:]])}
    return files, commands


def quiet(samples, count):
    need(len(samples) >= count, 'missing guard samples')
    for sample in samples:
        need(sample['ok'] is True and 0 <= sample['load'][0] <= 4 and
             0 <= sample['hottest_background'][2] < 80, 'quiet guard failure')


def positive(x):
    return type(x) in (int, float) and math.isfinite(x) and x > 0


def arm_wall(folder, i, name, arm):
    need(arm['returncode'] == 0 and arm['stdout_sha256'] == ORACLE, f'bad receipt: {i}/{name}')
    base = folder/f'{i}-{name}-native'
    need(base.with_suffix('.stdout').read_bytes() == b'1.274224153\n', f'output drift: {i}/{name}')
    text = base.with_suffix('.stderr').read_bytes()
    need(re.findall(rb'^native_init: available (\d+) frame executors$', text, re.M) == [b'3'],
         f'native registration drift: {i}/{name}')
    value = arm['process_wall_s']
    need(positive(value), f'nonfinite/nonpositive wall time: {i}/{name}')
    return value


def verify_blocks(m, folder):
    need(m['status'] == 'complete guarded diagnostic', f'not a complete candidate panel: {m["status"]}')
    need(m['target'] == 5500 and m['oracle'] == ORACLE and
         m['wall_boundary'] == 'spawn to observed exit', 'wrong target/oracle/wall policy')
    need((m['load_max'], m['background_cpu_strict_max']) == (4, 80), 'guard policy drift')
    need(m['orders'] == ORDERS and m['warmup'] == WARMUP, 'pair order changed')
    need(len(m['preflight']) == 4, 'wrong preflight sample count')
    quiet(m['preflight'], 4)
    need(len(m['blocks']) == 7, 'missing pairs or excluded warm-up')
    logs = []
    for i, (b, order) in enumerate(zip(m['blocks'], [WARMUP, *ORDERS]), -1):
        need(b['index'] == i and b['order'] == order and b['accepted'] is True and 'veto' not in b,
             f'invalid pair {i}')
        quiet(b['telemetry'], 3)
        need(set(b['arms']) == {'base', 'candidate'}, f'incomplete pair {i}')
        walls = {name: arm_wall(folder, i, name, arm) for name, arm in b['arms'].items()}
        if i >= 0:
            logs.append(math.log(walls['base']/walls['candidate']))
    point = statistics.mean(logs)
    margin = 2.570582*statistics.stdev(logs)/math.sqrt(6)
    intended = [math.exp(x) for x in (point, point-margin, point+margin, *logs)]
    actual = [m['speedup'], *m['interval95'], *m['raw_ratios']]
    need(len(m['interval95']) == 2 and len(m['raw_ratios']) == 6 and
         all(positive(a) and math.isclose(a, b, rel_tol=1e-12) for a, b in zip(actual, intended)),
         'paired statistics mismatch')
    return intended[:3]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    args = parser.parse_args()
    try:
        m = json.loads(args.manifest.read_bytes())
        stats = verify_blocks(m, args.manifest.parent)
        pins, commands = expected_contract()
        need(m['inputs'] == pins and m['commands'] == commands, 'frozen artifact or command bindings changed')
        for path, digest in pins.items():
            need(sha(Path(path)) == digest, f'input hash mismatch: {path}')
    except (OSError, KeyError, TypeError, ValueError, IndexError, OverflowError) as e:
        print(f'candidate panel rejected: {e}', file=sys.stderr)
        return 1
    ratio, lo, hi = stats
    verdict = 'interval above 1' if lo > 1 else 'interval below 1' if hi < 1 else 'interval includes 1'
    print(f'Native-only geometric base/candidate ratio {ratio:.6f}; exploratory 95% CI [{lo:.6f}, {hi:.6f}], {verdict}.')
    print('Not an SBCL parity result or a promotion decision.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
