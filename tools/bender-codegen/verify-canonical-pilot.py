#!/usr/bin/env python3
"""AI-authored read-only audit of local N-body or Fannkuch canonical pilots."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import runpy
import statistics
import sys

TOOLS = Path(__file__).resolve().parent
CASES = {
    'nbody': (
        Path('/private/tmp/nbody-clbg50m.91eIwv/canonical-panel.py'),
        'e5992c30d1635131ed23a37c98ff269ecc7464ef99937b7f2be1888b9781d566',
        50000000, 'arm_timeout_s', 360, 5, b'-0.169075164\n-0.169059907\n'),
    'fannkuch-redux': (
        Path('/private/tmp/fannkuch-clbg12.FlNkzo/panel.py'),
        'b29a575cd02da8250e0e3c2afb335bdd850eaaef4124efd86af5a53fdb10b214',
        12, 'timeout_s', 2400, 2, b'3968050\nPfannkuchen(12) = 65\n'),
}


def need(ok, message):
    if not ok:
        raise ValueError(message)


def verify_design(m, common, oracle):
    order, arms = common['design'](), common['ARMS']
    warmup = list(reversed(arms))
    need((m['load_max'], m['background_cpu_strict_max'], m['sample_s']) == (4, 80, 2), 'guard policy drift')
    need(m['orders'] == order and m['warmup'] == warmup, 'planned order drift')
    need(len(m['preflight']) == 4 and len(m['blocks']) == 11, 'missing preflight or blocks')
    common['quiet'](m['preflight'], 4)
    positive = common['positive']
    for i, (b, expected) in enumerate(zip(m['blocks'], [warmup, *order]), -1):
        need(b['index'] == i and b['order'] == expected and b['accepted'] is True and
             'veto' not in b and set(b['arms']) == set(arms), f'invalid block {i}')
        common['quiet'](b['telemetry'], 6)
        for a, row in b['arms'].items():
            need(row['returncode'] == 0 and row['stdout_sha256'] == oracle and positive(row['process_wall_s']),
                 f'invalid run receipt: {i}/{a}')
            if a.startswith('sbcl'):
                need(positive(row['sbcl_kernel_s']), f'invalid SBCL kernel: {i}/{a}')
    stats = m['wall_comparisons']
    need(set(stats) == {f'{a}/{b}' for a in arms[:3] for b in arms[3:]}, 'comparison set drift')
    for a in arms[:3]:
        for b in arms[3:]:
            d = [math.log(x['arms'][a]['process_wall_s']/x['arms'][b]['process_wall_s']) for x in m['blocks'][1:]]
            center = statistics.mean(d)
            half = 2.262157*statistics.stdev(d)/math.sqrt(10)
            s = stats[f'{a}/{b}']
            expected = [math.exp(x) for x in (center, center-half, center+half, *d)]
            got = [s['wall_ratio'], *s['interval95'], *s['ratios']]
            need(len(s['interval95']) == 2 and len(s['ratios']) == 10 and
                 all(positive(v) and math.isclose(v, e, rel_tol=1e-12) for v,e in zip(got,expected)),
                 f'paired statistic drift: {a}/{b}')


def verify(m, folder, common, adapter, case):
    _, _, target, timeout_key, timeout, registration, expected = case
    oracle = hashlib.sha256(expected).hexdigest()
    need(m['status'] == 'complete guarded pilot', f'not a complete canonical pilot: {m["status"]}')
    need(m['target'] == target and m[timeout_key] == timeout and m['oracle'] == oracle,
         'target, timeout or oracle drift')
    verify_design(m, common, oracle)
    engine = adapter['load_engine']()
    contract = adapter['contract'] if m['benchmark'] == 'nbody' else adapter['provenance']
    commands, pins = contract(engine)
    required = {str(path): digest for path, digest in pins.items()}
    need(m['commands'] == commands and m['inputs'] == required, 'frozen command or input drift')
    engine.intact(pins)
    for block in m['blocks']:
        for arm, receipt in block['arms'].items():
            name = folder/f'{block["index"]}-{arm}'
            stdout = name.with_suffix('.stdout')
            need(stdout.stat().st_size == len(expected) and stdout.read_bytes() == expected,
                 f'output bytes changed: {stdout}')
            stderr = name.with_suffix('.stderr').read_text()
            if arm == 'native':
                markers = re.findall(r'^native_init: available (\d+) frame executors$', stderr, re.M)
                need(markers == [str(registration)], f'native registration drift: {name}')
            if arm.startswith('sbcl'):
                timer = re.findall(r'^kernel_s=(\d+\.\d+)$', stderr, re.M)
                need(len(timer) == 1 and common['positive'](float(timer[0])) and
                     float(timer[0]) == receipt['sbcl_kernel_s'], f'kernel receipt drift: {name}')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('manifest', type=Path)
    args = cli.parse_args()
    try:
        m = json.loads(args.manifest.read_bytes())
        need(m['status'] == 'complete guarded pilot', f'not a complete canonical pilot: {m["status"]}')
        case = CASES[m['benchmark']]
        path, sha, *_ = case
        need(hashlib.sha256(path.read_bytes()).hexdigest() == sha, 'timing adapter drift')
        sys.dont_write_bytecode = True
        common = runpy.run_path(str(TOOLS/'verify-spectralnorm-panel.py'))
        adapter = runpy.run_path(str(path))
        verify(m, args.manifest.parent, common, adapter, case)
    except (OSError, ValueError, TypeError, KeyError, IndexError, OverflowError) as error:
        print(f'canonical pilot rejected: {error}', file=sys.stderr)
        return 1
    print(f'{m["benchmark"]}: frozen input and command map, 55 output pairs, and six comparisons verified.')
    print('This is an evidence audit, not authentication of execution or a parity claim.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
