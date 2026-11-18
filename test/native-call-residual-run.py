#!/usr/bin/env python3
"""AI-authored Phase 4 runner: exact oracles, sealed inputs and raw transcripts."""
import hashlib
import json
import math
import os
from pathlib import Path
import random
import re
import signal
import statistics
import struct
import subprocess
import sys
from fractions import Fraction as F

CASES = ('light', 'rich', 'direct')
MODES = ('public', 'private', 'interpreter')
N, REPS, PAIRS = 4096, 32, 8


def bits(value):
    return struct.pack('>d', value).hex()


def oracles(n, reps):
    carry = accum = F(0)
    for i in range(n):
        lane = i % 8
        x = F(9, 8) + F(lane, 4)
        y = x + carry + F(7, 2) + (F(1, 2) if lane < 4 else -F(1, 4))
        second = F(5, 2) + y / 4
        carry = F(1, 4) if second < 4 else F(1, 2)
        accum += second + x
    light = n * (n + F(19, 4))
    return {name: {'result_bits': bits(value), 'checksum_bits': bits(value * reps)}
            for name, value in zip(CASES, (light, accum, light))}


def clean_env():
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('BENDER_', 'PREFLIGHT_', 'DYLD_'))}
    env.update(BENDER_NO_PROFILE='1', BENDER_NATIVE_PRIVATE_CALLS='1', BENDER_NATIVE_S4='0')
    return env


def invoke(binary, case, mode, reps, source, stage, stem):
    stem.parent.mkdir(exist_ok=True, parents=True)
    env = clean_env()
    command = [str(binary), case, mode, str(N), str(reps), str(source)]
    if stage == 'preflight':
        env['PREFLIGHT_ONLY'] = '1'
    if stage == 'timed':
        command = ['/usr/bin/time', '-l', *command]
    p = subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         start_new_session=True)
    try:
        out, err = p.communicate(timeout=120)
        status = p.returncode
    except subprocess.TimeoutExpired:
        os.killpg(p.pid, signal.SIGKILL)
        out, err = p.communicate()
        status = 'timeout'
    for name, data in [('stdout', out), ('stderr', err), ('command.json', json.dumps(command).encode()),
                       ('status', str(status).encode())]:
        Path(f'{stem}.{name}').write_bytes(data)
    if status != 0:
        raise RuntimeError(f'{stem}: status {status}')
    records = [json.loads(line) for line in out.splitlines() if line.startswith(b'{')]
    if len(records) != 1:
        raise RuntimeError(f'{stem}: expected exactly one JSON object')
    row = records[0]
    validate(row, case, mode, reps, stage)
    if stage == 'timed':
        for key, pattern in [('instructions', rb'(\d+)\s+instructions retired'),
                             ('cycles', rb'(\d+)\s+cycles elapsed')]:
            match = re.search(pattern, err)
            row[key] = int(match[1]) if match else None
    return row


def validate(row, case, mode, reps, stage):
    expected = oracles(N, reps)[case]
    assert all(row[k] == v for k, v in expected.items()), (row, expected)
    assert (row['case'], row['mode'], row['n'], row['reps']) == (case, mode, N, reps), row
    assert row['attribution'] == int(stage == 'attribution'), row
    assert row['preflight_only'] == (stage == 'preflight'), row
    assert row['calls'] == (2 if stage == 'preflight' else reps + 2), row
    assert row['registry_count'] == (0 if mode == 'interpreter' else 6), row
    assert row['private_enabled'] == int(mode == 'private'), row
    assert row['attached_mask'] == (0 if mode == 'interpreter' else dict(light=13, rich=23, direct=33)[case]), row
    assert row['fpcr'] == '0000000000000000', row
    if stage == 'timed':
        assert isinstance(row['elapsed_ns'], int) and row['elapsed_ns'] > 0, row
    else:
        assert row['elapsed_ns'] is None, row
    if stage == 'attribution':
        count = N * reps * (2 if case == 'rich' else 1) if mode == 'private' and case != 'direct' else 0
        assert all(row[k] == count for k in ('prepare', 'args', 'take')), row


def summarize(pairs, key, rng):
    if any(not pair[mode][key] for pair in pairs for mode in MODES[:2]):
        return {'status': 'unavailable'}
    logs = [math.log(p['private'][key] / p['public'][key]) for p in pairs]
    sample = sorted(math.exp(statistics.mean(rng.choices(logs, k=PAIRS))) for _ in range(10000))
    return {'public_median': statistics.median(p['public'][key] for p in pairs),
            'private_median': statistics.median(p['private'][key] for p in pairs),
            'ratio': math.exp(statistics.mean(logs)), 'interval': [sample[249], sample[9749]]}


def main(stage, artifact, dest):
    artifact, dest = Path(artifact).resolve(), Path(dest).resolve()
    dest.mkdir(exist_ok=False)
    if stage in ('preflight', 'attribution'):
        binary = artifact / ('timed' if stage == 'preflight' else 'attribution')
        records = [invoke(binary, case, mode, REPS, artifact/'source.ben', stage, dest/f'{case}-{mode}')
                   for case in CASES for mode in MODES]
        (dest/'records.json').write_text(json.dumps(records, indent=2)+'\n')
        return 0
    if stage != 'timed':
        raise SystemExit('usage: runner.py preflight|attribution BUILDDIR DEST or timed MANIFEST DEST')
    m = json.loads(artifact.read_text())
    for name, digest in m['files'].items():
        if hashlib.sha256(Path(name).read_bytes()).hexdigest() != digest:
            raise RuntimeError(f'changed sealed input: {name}')
    (dest/'manifest.json').write_bytes(artifact.read_bytes())
    rng, records = random.Random(20261125), []
    for case in CASES:
        pairs = []
        record = {'case': case, 'pairs': pairs, 'status': 'pending'}
        records.append(record)
        try:
            for mode in MODES[:2]:
                invoke(m['binary'], case, mode, REPS, m['source'], stage, dest/f'{case}-warm-{mode}')
            for i in range(PAIRS):
                order = MODES[:2] if i % 2 == 0 else tuple(reversed(MODES[:2]))
                pairs.append({mode: invoke(m['binary'], case, mode, REPS, m['source'], stage,
                                           dest/f'{case}-{i:02d}-{mode}') for mode in order})
            record['summary'] = {k: summarize(pairs, k, rng) for k in ('elapsed_ns', 'instructions', 'cycles')}
            record['status'] = 'complete'
        except Exception as e:
            record.update(status='failed-no-comparison', error=str(e))
            print(e, file=sys.stderr)
        (dest/'records.json').write_text(json.dumps(records, indent=2)+'\n')
    return int(any(r['status'] != 'complete' for r in records))


if __name__ == '__main__':
    raise SystemExit(main(*sys.argv[1:]))
