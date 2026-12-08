#!/usr/bin/env python3
"""AI-authored diagnostic adapter; see gc-pause-report.md."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
HASHES = {
    'binarytrees': '4384808507f69f330cf344812da831904b7bb8a1fd18d7ef2ff72bf73989845d',
    'merkletrees': '407074220e2d500789265ad4bad90478e35527eeb2d41daf040b2c79af2482ef',
    'lru': '196db963ca66fd172020dd2afb5b6b6b6d3b6f6203fb914825def429de08afb8',
    'json-serde': 'bb6e0c841e566f7a83dee4f699f2662c49c79b46ee358eb4de2900df7bbbbdf8',
}
FOOTER = b'(os/exit (do (main) 0))\n'
MARKER = b'BENDER_GC_PAUSE_DIAGNOSTIC_V1 '
# No JSON library dependency in the child: only numerical gcstats values are emitted.
WRAPPER = b'''(os/exit (do
  (main)
  (def diagnostic-gc-snapshot (gcstats))
  (eprintf "BENDER_GC_PAUSE_DIAGNOSTIC_V1 {\\"pauses\\":%v,\\"p50_ms\\":%v,\\"p99_ms\\":%v,\\"max_ms\\":%v,\\"histogram\\":[%s]}"
    (diagnostic-gc-snapshot :pauses)
    (diagnostic-gc-snapshot :pause-p50-ms)
    (diagnostic-gc-snapshot :pause-p99-ms)
    (diagnostic-gc-snapshot :pause-max-ms)
    (string/join (map string (diagnostic-gc-snapshot :pause-histogram)) ","))
  0))
'''


def transform(name, data):
    if name not in HASHES or hashlib.sha256(data).hexdigest() != HASHES[name]:
        raise ValueError('unrecognized workload or source hash; review and refresh metadata')
    if not data.endswith(FOOTER) or data.count(FOOTER) != 1 or MARKER in data:
        raise ValueError('unexpected footer or diagnostic sentinel')
    return data[:-len(FOOTER)] + WRAPPER


def _no_constant(value):
    raise ValueError('nonfinite JSON constant: ' + value)


def _unique_object(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError('duplicate JSON key: ' + key)
        obj[key] = value
    return obj


def validate(data):
    obj = json.loads(data, parse_constant=_no_constant, object_pairs_hook=_unique_object)
    if not isinstance(obj, dict) or set(obj) != {'pauses', 'p50_ms', 'p99_ms', 'max_ms', 'histogram'}:
        raise ValueError('wrong report schema')
    h, n = obj['histogram'], obj['pauses']
    # gcstats exposes uint64 counters as doubles. Refuse reports outside the
    # exact integer range rather than validating rounded counts or huge JSON ints.
    def count(x):
        if isinstance(x, bool) or not isinstance(x, (int, float)) or not 0 <= x <= 2**53 - 1:
            return False
        if isinstance(x, float):
            return math.isfinite(x) and x.is_integer()
        return True
    if not count(n) or not isinstance(h, list) or len(h) != 24 or not all(count(x) for x in h) or sum(h) != n:
        raise ValueError('invalid histogram or pause count')
    for k in ('p50_ms', 'p99_ms', 'max_ms'):
        x = obj[k]
        # Runtime durations originate in uint64 nanoseconds; compare the bound
        # before float conversion so arbitrary-size JSON integers fail cleanly.
        if (isinstance(x, bool) or not isinstance(x, (int, float))
                or not 0 <= x <= (2**64 - 1) / 1_000_000
                or not math.isfinite(x)):
            raise ValueError('invalid pause value')
    if n == 0 and obj['max_ms'] != 0:
        raise ValueError('zero pauses requires zero maximum')
    if n:
        last = max(i for i, value in enumerate(h) if value)
        lower = 0 if last == 0 else (1 << (last - 1)) / 1000
        upper = (1 << last) / 1000 if last < 23 else math.inf
        maximum = obj['max_ms']
        # Allow tiny serialization rounding at bucket boundaries only.
        if maximum < lower and not math.isclose(maximum, lower, rel_tol=1e-9, abs_tol=1e-12):
            raise ValueError('maximum below highest populated bucket')
        if maximum >= upper and not math.isclose(maximum, upper, rel_tol=1e-9, abs_tol=1e-12):
            raise ValueError('maximum above highest populated bucket')
    if not 0 <= obj['p50_ms'] <= obj['p99_ms'] <= obj['max_ms']:
        raise ValueError('unordered pause values')
    for k, q in (('p50_ms', .50), ('p99_ms', .99)):
        expected = 0.0
        if n:
            want = min(int(q * n), n - 1)
            seen = 0
            for i, v in enumerate(h):
                seen += v
                if seen > want:
                    expected = obj['max_ms'] if i == 23 else min((1 << i) / 1000, obj['max_ms'])
                    break
        if not math.isclose(obj[k], expected, rel_tol=1e-9, abs_tol=1e-12):
            raise ValueError('quantile inconsistent with histogram')
    return obj


def split_report(stderr):
    lines = stderr.splitlines(keepends=True)
    records = [line for line in lines if line.startswith(MARKER)]
    if len(records) != 1 or not records[0].endswith(b'\n'):
        raise ValueError('missing or duplicate diagnostic record')
    obj = validate(records[0][len(MARKER):])
    return obj, b''.join(line for line in lines if not line.startswith(MARKER))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--bender', required=True, help='absolute or relative interpreter executable')
    ap.add_argument('--report', required=True, help='new JSON output file; never overwritten')
    ap.add_argument('workload', choices=HASHES)
    ap.add_argument('args', nargs=argparse.REMAINDER)
    opts = ap.parse_args()
    args = opts.args[1:] if opts.args[:1] == ['--'] else opts.args
    binary = str(Path(opts.bender).resolve(strict=True))
    path = ROOT / opts.workload / 'bender' / (opts.workload + '.ben')
    data = path.read_bytes()
    generated = transform(opts.workload, data)
    # Reserve exclusively before launching: existing user data is never overwritten.
    with open(opts.report, 'x', encoding='utf-8') as report:
        with tempfile.TemporaryDirectory(prefix='bender-gc-report-') as temp:
            scratch = Path(temp) / path.name
            scratch.write_bytes(generated)
            proc = subprocess.run([binary, '--no-jit', str(scratch), *args], stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE, cwd=os.getcwd(), env=os.environ.copy())
        sys.stdout.buffer.write(proc.stdout)
        if proc.returncode:
            sys.stderr.buffer.write(proc.stderr)
            print(f'gc-pause-report: child failed with status {proc.returncode}; no report', file=sys.stderr)
            return proc.returncode if proc.returncode > 0 else 128 - proc.returncode
        try:
            stats, stderr = split_report(proc.stderr)
        except (ValueError, UnicodeError) as exc:
            sys.stderr.buffer.write(proc.stderr)
            raise RuntimeError(f'invalid child report: {exc}') from exc
        sys.stderr.buffer.write(stderr)
        json.dump({'schema': 'bender-gc-pause-diagnostic-v1', 'workload': opts.workload,
                   'source_sha256': HASHES[opts.workload],
                   'generated_sha256': hashlib.sha256(generated).hexdigest(),
                   'interpreter_sha256': hashlib.sha256(Path(binary).read_bytes()).hexdigest(),
                   'args': args, 'cwd': os.getcwd(),
                   'mode': 'interpreter-no-jit',
                   'scope': 'calling VM thread; cumulative from startup through post-main snapshot',
                   'quantiles': 'histogram bucket upper bounds capped at measured maximum',
                   'argv_note': 'script argv[0] is a temporary path; remaining arguments unchanged',
                   'stats': stats}, report, allow_nan=False, indent=2)
        report.write('\n')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError, ValueError) as exc:
        print(f'gc-pause-report: {exc}', file=sys.stderr)
        sys.exit(1)
