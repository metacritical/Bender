#!/usr/bin/env python3
"""AI-authored Dot-product adapter; no modifications to the frozen Phase 6 runner."""
import importlib.util
import json
from pathlib import Path
import random
import struct
import sys

spec = importlib.util.spec_from_file_location('paired', Path(__file__).with_name('native-scalar-tail-bench-run.py'))
paired = importlib.util.module_from_spec(spec)
spec.loader.exec_module(paired)
paired.CASES = ('short', 'scan')
cases = {'short': (64, 12000), 'scan': (4096, 512)}
validate = paired.raw


def expected(case):
    n, reps = cases[case]
    # Closed-form sum of (j-7)*(j-5) for j=0..15 is 1240-12*120+35*16.
    value = (n//16) * (1240-12*120+35*16) / 32
    return tuple(struct.pack('>d', v).hex() for v in (value, value*reps))


def raw(stem, command, case, setting, stage):
    paired.REPS = cases[case][1]
    if stage != 'attribution':
        return validate(stem, command, case, setting, stage)
    assert stem.with_suffix('.status').read_text().strip() == '0'
    assert json.loads(stem.with_suffix('.command.json').read_text()) == command
    rows = [json.loads(line) for line in stem.with_suffix('.stdout').read_text().splitlines()
            if line.startswith('{')]
    assert len(rows) == 1
    row = rows[0]
    assert (row['case'], row['setting'], row['attribution'], row['preflight_only']) == (case, setting, 1, False)
    assert row['elapsed_ns'] is None and row['calls'] == paired.REPS+2
    assert (row['result_bits'],row['checksum_bits']) == expected(case)
    assert row['loop_hits'] == setting*paired.REPS
    return row


def command(root, case, setting, stage):
    attr = int(stage == 'attribution')
    return (['/usr/bin/time', '-l'] if stage == 'timed' else []) + [
        str(root / f'dot-{attr}-{setting}'), case, str(root/'source.ben')]


class SeededRandom:
    @staticmethod
    def Random(original_seed):
        assert original_seed == 20261127
        return random.Random(20261129)


paired.expected = expected
paired.raw = raw
paired.cmd_for = command
paired.random = SeededRandom
if __name__ == '__main__':
    raise SystemExit(paired.main(*sys.argv[1:]))
