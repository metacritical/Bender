"""AI-authored matched-operand companion; never contributes to the stock score."""
import csv
import hashlib
import io
import math
import os
from pathlib import Path
import random
import struct
import subprocess


def run(ctx, wanted, ready, args, stock):
    n, reps = (16, 2) if args.smoke else (1000, 7)
    threads = getattr(args, 'matrix_threads', 1)
    julia_threads = getattr(args, 'matrix_julia_threads', None) or threads
    folder = Path(ctx.out) / 'apple-matrix'
    folder.mkdir(exist_ok=True)
    sources = Path(ctx.repo) / 'bench/micro/apple-matmul'
    inputs = folder / 'inputs.f32le'
    rng = random.Random(1776)
    data = bytearray(8 * n * n)
    for i in range(2 * n * n):
        struct.pack_into('<f', data, 4 * i, rng.random())
    inputs.write_bytes(data)
    env = dict(os.environ, **ctx.measure.SINGLE_THREAD_ENV)
    env.update(BENDER_LANES='0', BENDER_NO_PROFILE='1', BENDER_JIT='off', BENDER_NUM_THREADS=str(threads))
    results = {'n': n, 'reps': reps, 'threads': threads, 'julia_threads': julia_threads,
               'inputs_sha256': hashlib.sha256(data).hexdigest(), 'arms': {}}
    arms = results['arms']

    def execute(name, command, build=False):
        try:
            p = subprocess.run(command, env=env, cwd=folder, capture_output=True, text=True, timeout=120)
        except (OSError, subprocess.TimeoutExpired) as e:
            arms[name] = {'status': f'failed: {e}', 'command': command}
            return False
        (folder / f'{name}.log').write_text(p.stdout + p.stderr)
        rec = arms[name] = {'command': command, 'rc': p.returncode}
        if p.returncode:
            rec['status'] = (p.stdout.strip() if p.returncode == 77 else
                             f'failed (exit {p.returncode}; see {name}.log)')
            return False
        rec['status'] = 'ok'
        if not build:
            lines = p.stdout.splitlines()
            rec['rows'] = list(csv.DictReader(io.StringIO('\n'.join(line for line in lines if line.count(',') == 8))))
            expected = 2 if name in ('cpu', 'metal', 'mps') else 1
            try:
                valid = all(row['backend'] == name and int(row['n']) == n and int(row['reps']) == reps
                            and float(row['median_ms']) > 0
                            and all(math.isfinite(float(row[key])) and float(row[key]) >= 0
                                    for key in ('first_ms', 'median_ms', 'min_ms', 'max_ms', 'max_scaled_error'))
                            for row in rec['rows'])
            except (KeyError, ValueError, TypeError):
                valid = False
            if len(rec['rows']) != expected or not valid:
                rec.update(status='failed: missing or invalid timing rows', rows=[])
                return False
        return True

    suffix = [str(n), str(reps), str(inputs), str(threads)]
    if 'julia' in ready:
        execute('julia', [ready['julia'][0][0], '--startup-file=no', str(sources / 'julia.jl'),
                          *suffix[:-1], str(julia_threads)])
    else:
        arms['julia'] = {'status': 'not selected or Julia unavailable'}
    arms['julia-mps'] = {'status': 'not run: no verified Metal.jl MPS arm in this panel'}
    arms['julia-ane'] = {'status': 'not run: no verified Julia ANE arm'}
    if any(name.startswith('bender') for name in wanted):
        cli = Path(ctx.repo) / 'build/bender'
        image = folder / 'bender-native-matrix'
        cmd = [str(cli), '--aot', str(sources / 'bender.ben'), '--native', '--no-auto-pgo', '--no-jit', '-o', str(image)]
        if os.getenv('BENCH_OPTIMIZED_BACKEND'):
            import bender_modes
            # Bound untimed development profiling; the measured operands stay identical.
            cmd = bender_modes.optimized_command(str(cli), str(sources/'bender.ben'), str(image), ['cpu', '32', '2'])
        if cli.is_file() and any(name.startswith('bender') for name in ready) and execute('build-native', cmd, build=True):
            for mode in ('cpu', 'metal', 'mps'):
                execute(mode, [str(image), mode, *suffix])
        else:
            for mode in ('cpu', 'metal', 'mps'):
                arms[mode] = {'status': 'not run: native Bender build unavailable'}
        if args.ane_bender:
            execute('ane', [str(Path(args.ane_bender).resolve()), str(sources / 'bender.ben'), 'ane', *suffix])
        else:
            arms['ane'] = {'status': 'not run: private prototype requires --ane-bender PATH'}
    else:
        for mode in ('cpu', 'metal', 'mps', 'ane'):
            arms[mode] = {'status': 'not run: Bender not selected'}
    baseline = arms['julia'].get('rows', [])
    julia_ms = float(baseline[0]['median_ms']) if baseline else 0
    stock_julia = stock.get('analysis', {}).get('median_ms', {}).get('julia', {}).get('matrix_multiply')
    text = ['## Apple matrix multiplication companion', '',
            f'{n}×{n}, same Float32 operands; {reps} warm calls in one process per arm. '
            f'CPU arms request {threads} Bender worker(s) and {julia_threads} Julia BLAS worker(s). '
            'Ratios use Julia CPU Float32 prebuilt '
            '(not Julia GPU, and transfer boundaries differ).',
            'Julia stock Float64 generate + multiply: ' + (f'{stock_julia:.3f} ms (separate workload).' if stock_julia else 'not run.'), '',
            '| Backend | Boundary / status | Warm median ms | / Julia CPU f32 | Max scaled error |',
            '|---|---|---:|---:|---:|']
    for name, arm in arms.items():
        if name == 'build-native' and arm['status'] == 'ok':
            continue
        if not arm.get('rows'):
            status = arm['status'].replace('|', '/').replace('\n', ' ')
            text.append(f'| {name} | {status} | — | — | — |')
        for row in arm.get('rows', []):
            ms = float(row['median_ms'])
            ratio = f'{ms / julia_ms:.2f}×' if julia_ms else '—'
            text.append(f"| {name} | {row['boundary']} | {ms:.3f} | {ratio} | {row['max_scaled_error']} |")
    if args.smoke:
        text += ['', 'Smoke timings are diagnostic only; do not use them for performance comparisons.']
    text += ['', 'Private ANE: declared FP16, Float32 host I/O; physical hardware attribution is unknown.', '']
    return results, '\n'.join(text)
