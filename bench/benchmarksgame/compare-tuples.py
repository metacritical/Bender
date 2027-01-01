#!/usr/bin/env python3
"""AI-authored paired Benchmarks Game runner; artifacts stay in result root."""
import argparse
import hashlib
import json
import math
import os
import platform
import random
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path

CASES = {
    'fasta': (1000, 700000, 'fasta.1000.out'),
    'binary-trees': (10, 16, 'binary-trees.10.out'),
    'mandelbrot': (200, 1600, 'mandelbrot.200.out'),
    'revcomp': (None, None, 'revcomp.1000.out'),
    'k-nucleotide': (None, None, 'knucleotide.1000.out'),
    'regex-redux': (None, None, 'regexredux.1000.out'),
    'nbody': (1000, 5000000, 'nbody.1000.out'),
    'spectralnorm': (100, 5500, 'spectralnorm.100.out'),
    'fannkuch': (7, 10, 'fannkuch.7.out'),
}
ARMS = ('source', 'plain', 'native', 'off', 'default', 'sbcl', 'sbcl-core', 'sbcl-best')
HERE = Path(__file__).resolve().parent
ENV = {k: v for k, v in os.environ.items() if not k.startswith(('BENDER_', 'DYLD_', 'SBCL_', 'BENCH_'))}
ENV.update(BENDER_NO_PROFILE='1', LC_ALL='C')
CC = os.environ.get('CC', '/usr/bin/clang')
SBCL = os.environ.get('SBCL', '/opt/homebrew/bin/sbcl')
SBCL_FLAGS = ['--dynamic-space-size', '2048', '--control-stack-size', '8',
              '--noinform', '--no-sysinit', '--no-userinit', '--non-interactive']
SEED = 20261130
TIMEOUT = 240


def sha(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as f:
        for chunk in iter(lambda: f.read(1048576), b''):
            h.update(chunk)
    return h.hexdigest()


def save(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2) + '\n')


def run(stem, argv, env=ENV, stdin=None, timed=False):
    stem.parent.mkdir(parents=True, exist_ok=True)
    argv = [str(x) for x in argv]
    out, err = stem.with_suffix('.stdout'), stem.with_suffix('.stderr')
    start = time.perf_counter_ns()
    try:
        with (stdin or Path('/dev/null')).open('rb') as fin, out.open('wb') as fo, err.open('wb') as fe:
            p = subprocess.run(argv, env=env, stdin=fin, stdout=fo, stderr=fe, timeout=TIMEOUT)
        status = p.returncode
    except subprocess.TimeoutExpired:
        status = 'timeout'
    elapsed = time.perf_counter_ns() - start if timed else None
    text = err.read_text(errors='replace')
    matches = re.findall(r'^kernel_s=([0-9]+\.[0-9]+)$', text, re.M)
    row = dict(argv=argv, stdin=str(stdin) if stdin else None, status=status,
               elapsed_ns=elapsed, kernel_s=float(matches[0]) if len(matches) == 1 else None,
               stdout_sha256=sha(out), stdout_bytes=out.stat().st_size,
               environment={k: v for k, v in env.items() if k.startswith(('BENCH_', 'BENDER_')) or k in ('LC_ALL', 'CC')})
    save(stem.with_suffix('.json'), row)
    return row


def require(row, what):
    if row['status'] != 0:
        raise RuntimeError(f"{what} failed: {row['status']} (see recorded stderr)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['build', 'sbcl-build', 'check', 'measure'])
    parser.add_argument('root', type=Path, help='result root with checkout/{bench,build,tools}')
    parser.add_argument('--programs', default=','.join(CASES), help='comma-separated program names')
    parser.add_argument('--arms', default='off,default,sbcl', help='comma-separated: ' + ','.join(ARMS))
    parser.add_argument('--size', choices=['small', 'perf'], default='perf')
    parser.add_argument('--pairs', type=int, default=10)
    parser.add_argument('--timeout', type=int, default=240, help='per-run timeout in seconds')
    args = parser.parse_args()
    global TIMEOUT
    if args.timeout < 1:
        parser.error('--timeout must be positive')
    TIMEOUT = args.timeout
    cases, arms = args.programs.split(','), args.arms.split(',')
    if not cases or len(set(cases)) != len(cases) or any(x not in CASES for x in cases):
        parser.error('invalid or duplicate programs')
    if not arms or len(set(arms)) != len(arms) or any(x not in ARMS for x in arms):
        parser.error('invalid or duplicate arms')
    if args.pairs < 1:
        parser.error('--pairs must be positive')
    root = args.root.resolve()
    src = root/'checkout/bench/benchmarksgame'
    bender = root/'checkout/build/bender'
    driver = HERE/'harness/sbcl-timed-main.lisp'

    def image(case, arm):
        return root/'images'/case/arm

    def sbcl_source(case, arm):
        path = src/('sbcl-best' if arm == 'sbcl-best' else 'sbcl')/f'{case}.lisp'
        if not path.is_file() and arm == 'sbcl-best':
            print(f'warning: {path} missing; falling back to sbcl/', file=sys.stderr)
            path = src/'sbcl'/f'{case}.lisp'
        return path

    def fasl(case, arm):
        return root/'sbcl'/('sbcl-best' if arm == 'sbcl-best' else 'sbcl')/f'{case}.fasl'

    def command(case, arm, n):
        env = dict(ENV)
        if arm.startswith('sbcl'):
            cmd = [SBCL]
            if arm == 'sbcl-core':
                cmd += ['--core', root/'sbcl'/f'{case}.core']
            else:
                env['BENCH_FASL'] = str(fasl(case, arm))
            if n is not None:
                env['BENCH_ARGUMENT'] = str(n)
            return cmd + SBCL_FLAGS + ['--load', driver], env
        if arm == 'source':
            return [bender, src/f'{case}.ben'] + ([] if n is None else [n]), env
        if arm == 'native':
            env['BENDER_NATIVE_EXECUTORS'] = '1'
        return [image(case, arm)] + ([] if n is None else [n]), env

    def reference(case):
        if args.size == 'small':
            p = src/'expected'/CASES[case][2]
            return sha(p), p
        n = CASES[case][1] if CASES[case][1] is not None else 400000
        base = src/'expected/perf'/f'{case}.{n}'
        p = Path(str(base) + '.sha256')
        if not p.is_file() and Path(str(base) + '.out').is_file():
            p = Path(str(base) + '.out')
            return sha(p), p
        if not p.is_file():
            raise RuntimeError(f'missing independent performance reference {p}')
        text = p.read_text().split()
        if not text or not re.fullmatch(r'[a-fA-F0-9]{64}', text[0]):
            raise RuntimeError(f'invalid SHA256 reference {p}')
        return text[0].lower(), p

    def input_file(case):
        if CASES[case][0] is not None:
            return None
        return src/'expected/input.1000.fa' if args.size == 'small' else src/'expected/input.400000.fa'

    if args.action == 'build':
        records = {}
        for case in cases:
            records[case] = {}
            for arm in [a for a in arms if a in ('off', 'default', 'plain', 'native')]:
                dst = image(case, arm)
                dst.parent.mkdir(parents=True, exist_ok=True)
                env = dict(ENV, CC=CC, BENDER_TOOLS=str(root/'checkout/tools'), BENDER_NATIVE_EXECUTORS='1')
                if arm == 'native' and os.environ.get('BENCH_NATIVE_WPO') == '1':
                    env.update({k: v for k, v in os.environ.items() if k.startswith('BENDER_WPO_') and v == '1'})
                if arm == 'off':
                    env.update(BENDER_NATIVE_TUPLE_READ='0', BENDER_NATIVE_TUPLE_DOT='0')
                flags = [] if arm == 'plain' else ['--native', '--no-auto-pgo']
                cmd = [bender, '--aot', src/f'{case}.ben', *flags, '-o', dst]
                if arm == 'native' and os.getenv('BENCH_OPTIMIZED_BACKEND'):
                    n = CASES[case][1]
                    cmd = [sys.executable, HERE.parent/'optimized_build.py', os.environ['BENCH_OPTIMIZED_BACKEND'],
                           bender, src/f'{case}.ben', dst, root/'input.400000.fa' if n is None else '',
                           *([] if n is None else [str(n)])]
                row = run(root/'builds'/case/arm, cmd, env)
                require(row, f'{case} {arm} build')
                c = Path(str(dst)+'-native')/'native.c'
                row['native_sha256'] = sha(c) if c.is_file() else None
                row['tuple_emitted'] = [k for k in ('READ', 'DOT') if c.is_file() and f'BENDER_NATIVE_TUPLE_{k}_HOOK' in c.read_text()]
                records[case][arm] = row
        save(root/'builds.json', records)
        return
    if args.action == 'sbcl-build':
        records = {}
        for case in cases:
            for arm in [a for a in arms if a.startswith('sbcl') and a != 'sbcl-core'] + (['sbcl'] if 'sbcl-core' in arms and 'sbcl' not in arms else []):
                dst = fasl(case, arm)
                dst.parent.mkdir(parents=True, exist_ok=True)
                source = sbcl_source(case, arm)
                expr = f'(multiple-value-bind (out warnings failure) (compile-file {json.dumps(str(source))} :output-file {json.dumps(str(dst))}) (declare (ignore out warnings)) (when failure (sb-ext:exit :code 1)))'
                row = run(root/'sbcl-builds'/case/arm, [SBCL, *SBCL_FLAGS, '--eval', expr])
                require(row, f'{case} {arm} compile')
                records[f'{case}/{arm}'] = row
            if 'sbcl-core' in arms:
                core = root/'sbcl'/f'{case}.core'
                expr = f'(progn (load {json.dumps(str(fasl(case, "sbcl")))}) (sb-ext:save-lisp-and-die {json.dumps(str(core))}))'
                row = run(root/'sbcl-builds'/case/'sbcl-core', [SBCL, *SBCL_FLAGS, '--eval', expr])
                require(row, f'{case} core build')
                records[f'{case}/sbcl-core'] = row
        save(root/'sbcl-builds.json', records)
        return

    files = {str(p): sha(p) for p in (bender, Path(__file__).resolve(), driver, Path(SBCL), *sorted((root/'checkout/tools').glob('*.ben')))}
    case_data = {}
    for case in cases:
        expected, ref = reference(case)
        files[str(ref)] = sha(ref)
        source = src/f'{case}.ben'
        files[str(source)] = sha(source)
        inp = input_file(case)
        if inp:
            files[str(inp)] = sha(inp)
        for arm in arms:
            paths = ([] if arm == 'source' else [image(case, arm)] if not arm.startswith('sbcl') else
                     [sbcl_source(case, arm), fasl(case, arm)] + ([root/'sbcl'/f'{case}.core'] if arm == 'sbcl-core' else []))
            for p in paths:
                files[str(p)] = sha(p)
        case_data[case] = {'oracle': expected, 'reference': str(ref), 'valid': arms}

    def execute(case, arm, stem, timed):
        n = CASES[case][0 if args.size == 'small' else 1]
        cmd, env = command(case, arm, n)
        row = run(stem, cmd, env, input_file(case), timed)
        valid = row['status'] == 0 and row['stdout_sha256'] == case_data[case]['oracle']
        if args.size == 'small':
            valid = valid and stem.with_suffix('.stdout').read_bytes() == Path(case_data[case]['reference']).read_bytes()
        if arm.startswith('sbcl'):
            valid = valid and row['kernel_s'] is not None
        if not valid:
            raise RuntimeError(f'output, exit or timer check failed: {stem}')
        return row

    if args.action == 'check':
        for case in cases:
            for arm in arms:
                execute(case, arm, root/'preflight'/case/arm, False)
            print(case, 'validated:', ', '.join(arms), flush=True)
        save(root/'preflight.json', case_data)
        return

    def version(cmd):
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=ENV)
        return p.stdout.strip()

    if (root/'trials').exists():
        raise RuntimeError('trials already exist; use a fresh result root')
    cpu = version(['sysctl', '-n', 'machdep.cpu.brand_string']) if platform.system() == 'Darwin' else platform.processor() or platform.machine()
    manifest = dict(schema_version=2, command_line=sys.argv, cwd=os.getcwd(), pairs=args.pairs,
                    warmups=1, seed=SEED, size=args.size, arms=arms, cases=case_data, files=files,
                    provenance=dict(cc_version=version([CC, '--version']), sbcl_version=version([SBCL, '--version']),
                                    git_head=version(['git', '-C', str(src), 'rev-parse', 'HEAD']),
                                    cpu=cpu, os=platform.platform()),
                    sbcl_options=SBCL_FLAGS, pair_loads={})
    save(root/'manifest.json', manifest)
    rng = random.Random(SEED)
    results = {}
    for case in cases:
        times = {arm: [] for arm in arms}
        kernels = {arm: [] for arm in arms if arm.startswith('sbcl')}
        manifest['pair_loads'][case] = []
        for i in range(-1, args.pairs):
            load_before = version(['sysctl', '-n', 'vm.loadavg']) if platform.system() == 'Darwin' else None
            order = arms if i % 2 == 0 else arms[::-1]
            for arm in order:
                row = execute(case, arm, root/'trials'/case/f'{i:02d}-{arm}', True)
                if i >= 0:
                    times[arm].append(row['elapsed_ns'])
                    if arm in kernels:
                        kernels[arm].append(row['kernel_s'])
            load_after = version(['sysctl', '-n', 'vm.loadavg']) if platform.system() == 'Darwin' else None
            manifest['pair_loads'][case].append(dict(pair=i, before=load_before, after=load_after))
            save(root/'manifest.json', manifest)
        comparisons = {}
        if 'default' in arms:
            for arm in arms:
                if arm == 'default':
                    continue
                logs = [math.log(y/x) for x, y in zip(times[arm], times['default'])]
                bootstrap = sorted(math.exp(statistics.mean(rng.choices(logs, k=args.pairs))) for _ in range(10000))
                comparisons[f'default/{arm}'] = dict(control_ns=statistics.median(times[arm]), comparison_ns=statistics.median(times['default']), comparison_over_control=math.exp(statistics.mean(logs)), interval=[bootstrap[249], bootstrap[9749]])
        results[case] = dict(failures=[], times=times, kernel_s=kernels, comparisons=comparisons)
        print(case, comparisons, flush=True)
        save(root/'results.json', results)


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError) as exc:
        sys.exit(str(exc))
