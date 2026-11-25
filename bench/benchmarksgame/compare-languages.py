#!/usr/bin/env python3
"""AI-authored, output-validated paired cross-language benchmark runner."""
import argparse
import importlib.util
import json
import math
import os
import platform
import random
import re
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
spec = importlib.util.spec_from_file_location('tuples', HERE/'compare-tuples.py')
t = importlib.util.module_from_spec(spec)
spec.loader.exec_module(t)
ARMS = ('bender-plain', 'bender-native', 'sbcl', 'sbcl-best', 'c', 'rust',
        'node', 'bun', 'deno', 'python', 'chez', 'lua', 'luajit', 'ruby')
INTERP = {'node': ('js', 'js'), 'bun': ('js', 'js'), 'deno': ('js', 'js'),
          'python': ('python', 'py'), 'chez': ('chez', 'ss'), 'lua': ('lua', 'lua'),
          'luajit': ('lua', 'lua'), 'ruby': ('ruby', 'rb')}
# This JSON is the default configuration; external JSON can override it.
DEFAULT_CONFIG = '{"perf": {}}'
HISTORY = REPO/'docs/internals/cross-language-history.md'


def executable(arm):
    names = {'python': ['python3.14', 'python3'], 'ruby': ['/opt/homebrew/opt/ruby/bin/ruby', 'ruby'],
             'sbcl': [t.SBCL], 'sbcl-best': [t.SBCL], 'c': [t.CC], 'rust': ['/opt/homebrew/bin/rustc', 'rustc']}.get(arm, [arm])
    for name in names:
        p = shutil.which(name)
        if p:
            return str(Path(p).resolve())
    raise RuntimeError(f'missing executable for {arm}')


def selection(value, allowed):
    result = value.split(',')
    if len(set(result)) != len(result) or any(x not in allowed for x in result):
        raise ValueError(f'invalid or duplicate selection: {value}')
    return result


def ref(case, size):
    if size == 'small':
        path = HERE/'expected'/t.CASES[case][2]
    else:
        n = t.CASES[case][1] or 400000
        base = HERE/'expected/perf'/f'{case}.{n}'
        path = Path(str(base)+'.out')
        if not path.is_file():
            path = Path(str(base)+'.sha256')
    if not path.is_file():
        raise RuntimeError(f'missing oracle: {path}')
    if path.suffix == '.sha256':
        digest = path.read_text().split()[0].lower()
        if not re.fullmatch('[0-9a-f]{64}', digest):
            raise RuntimeError(f'invalid oracle: {path}')
    else:
        digest = t.sha(path)
    return path, digest


def input_path(case, size):
    return HERE/'expected'/('input.1000.fa' if size == 'small' else 'input.400000.fa') if t.CASES[case][0] is None else None


def invoke(argv, **kwargs):
    subprocess.run([str(x) for x in argv], check=True, **kwargs)


def build(root, arms, cases):
    root.mkdir(parents=True, exist_ok=True)
    checkout = root/'checkout'
    if checkout.exists() and checkout.resolve() != REPO:
        raise RuntimeError('checkout path exists and is not this repository')
    if not checkout.exists():
        checkout.symlink_to(REPO, target_is_directory=True)
    tuple_arms = [a.removeprefix('bender-') for a in arms if a.startswith('bender-')]
    sbcl_arms = [a for a in arms if a in ('sbcl', 'sbcl-best')]
    for action, selected in [('build', tuple_arms), ('sbcl-build', sbcl_arms)]:
        if selected:
            invoke([sys.executable, HERE/'compare-tuples.py', action, root, '--arms', ','.join(selected), '--programs', ','.join(cases)])
    for arm in ('c', 'rust'):
        if arm in arms:
            invoke([HERE/'ports'/arm/'build.sh', root/arm])
    tools = {}
    for arm in arms:
        if arm.startswith('bender-'):
            exe = str(REPO/'build/bender')
        else:
            exe = executable(arm)
        p = subprocess.run([exe, '--version'], capture_output=True, text=True, env=t.ENV)
        tools[arm] = {'path': exe, 'version': (p.stdout or p.stderr).strip(), 'sha256': t.sha(exe)}
    files = {}
    for case in cases:
        for arm in arms:
            if arm.startswith('bender-'):
                p = root/'images'/case/arm.removeprefix('bender-')
            elif arm in ('sbcl', 'sbcl-best'):
                p = root/'sbcl'/arm/f'{case}.fasl'
            elif arm in ('c', 'rust'):
                p = root/arm/case
            else:
                folder, ext = INTERP[arm]
                p = HERE/'ports'/folder/f'{case}.{ext}'
                if not p.exists():
                    continue
            files[str(p)] = t.sha(p)
    t.save(root/'manifest.json', {'schema_version': 1, 'ai_authored': True, 'arms': arms,
           'programs': cases, 'toolchains': tools, 'files': files,
           'git_head': subprocess.check_output(['git', '-C', str(REPO), 'rev-parse', 'HEAD'], text=True).strip(),
           'platform': platform.platform(), 'measurement': None})


def quiet_check():
    readings = []
    for window in range(2):
        rows = []
        samples = []
        for _ in range(60):
            time.sleep(1)
            samples.extend(subprocess.check_output(['ps', '-axo', 'pid=,pcpu=,command='], text=True).splitlines())
        for line in samples:
            fields = line.strip().split(None, 2)
            if len(fields) != 3:
                continue
            pid, cpu, cmd = fields
            cpu = float(cpu)
            if cpu <= 15:
                continue
            webkit = 'webkit' in cmd.lower() and ('content' in cmd.lower() or 'gpu' in cmd.lower())
            excluded = not webkit and any(x in cmd.lower() for x in ('anton', 'blueant', 'c0ntext', 'windowserver'))
            if webkit:
                p = subprocess.run(['lsof', '-p', pid], capture_output=True, text=True)
                excluded = 'dev.antoncode.anton' in p.stdout
            rows.append({'pid': int(pid), 'cpu_percent': cpu, 'command': cmd, 'excluded': excluded})
        readings.append({'window': window + 1, 'processes_over_15_percent': rows})
    return readings


def command(root, manifest, case, arm, size):
    n = t.CASES[case][0 if size == 'small' else 1]
    arg = [] if n is None else [str(n)]
    env = dict(t.ENV)
    if arm.startswith('bender-'):
        if arm == 'bender-native':
            env['BENDER_NATIVE_EXECUTORS'] = '1'
        cmd = [root/'images'/case/arm.removeprefix('bender-'), *arg]
    elif arm in ('sbcl', 'sbcl-best'):
        env['BENCH_FASL'] = str(root/'sbcl'/arm/f'{case}.fasl')
        if n is not None:
            env['BENCH_ARGUMENT'] = str(n)
        cmd = [manifest['toolchains'][arm]['path'], *t.SBCL_FLAGS, '--load', HERE/'harness/sbcl-timed-main.lisp']
    elif arm in ('c', 'rust'):
        cmd = [root/arm/case, *arg]
    else:
        folder, ext = INTERP[arm]
        src = HERE/'ports'/folder/f'{case}.{ext}'
        if not src.is_file():
            return None, env
        prefix = ['run'] if arm == 'deno' else ['--script'] if arm == 'chez' else []
        cmd = [manifest['toolchains'][arm]['path'], *prefix, src, *arg]
    return [str(x) for x in cmd], env


def measure(root, args, arms, cases):
    manifest = json.loads((root/'manifest.json').read_text())
    if any(a not in manifest['arms'] for a in arms) or any(c not in manifest['programs'] for c in cases):
        raise RuntimeError('selection was not built')
    if (root/'results.json').exists() or (root/'trials').exists():
        raise RuntimeError('measurement already exists; use a fresh root')
    for path, digest in manifest['files'].items():
        if t.sha(path) != digest:
            raise RuntimeError(f'built artifact changed: {path}')
    config = json.loads(Path(args.skip_config).read_text()) if args.skip_config else json.loads(DEFAULT_CONFIG)
    skip = config.get(args.size, {})
    manifest['measurement'] = {'size': args.size, 'arms': arms, 'programs': cases, 'pairs': args.pairs,
        'warmups': 1, 'timeout_seconds': args.per_language_timeout, 'quiet_check_skipped': args.skip_quiet_check,
        'quiet_readings': [], 'skip_config': config, 'pair_loads': {}}
    t.save(root/'manifest.json', manifest)
    if not args.skip_quiet_check:
        readings = quiet_check()
        manifest['measurement']['quiet_readings'] = readings
        t.save(root/'manifest.json', manifest)
        if any(not row['excluded'] for w in readings for row in w['processes_over_15_percent']):
            raise RuntimeError('quiet check failed; readings recorded in manifest')
    results = {}
    for case in cases:
        path, digest = ref(case, args.size)
        inp = input_path(case, args.size)
        if inp and not inp.is_file():
            raise RuntimeError(f'missing input {inp}')
        manifest['files'][str(path)] = t.sha(path)
        if inp:
            manifest['files'][str(inp)] = t.sha(inp)
        t.save(root/'manifest.json', manifest)
        rows, skips = [], {}
        for arm in arms:
            cmd, _ = command(root, manifest, case, arm, args.size)
            if cmd is None:
                skips[arm] = 'port unavailable'
            elif arm in skip.get(case, []):
                skips[arm] = 'configured skip'
        print(case, 'skips:', skips, flush=True)
        active = [a for a in arms if a not in skips]
        for pair in range(-1, args.pairs):
            load = {'pair': pair, 'before': os.getloadavg(), 'after': None}
            order = active[pair % len(active):] + active[:pair % len(active)] if active else []
            for arm in order:
                cmd, env = command(root, manifest, case, arm, args.size)
                t.TIMEOUT = args.per_language_timeout
                stem = root/'trials'/case/f'{pair:03d}-{arm}'
                row = t.run(stem, cmd, env, inp, timed=True)
                out = stem.with_suffix('.stdout')
                valid = row['status'] == 0 and row['stdout_sha256'] == digest
                if path.suffix == '.out':
                    valid = valid and out.read_bytes() == path.read_bytes()
                if arm in ('sbcl', 'sbcl-best'):
                    valid = valid and row['kernel_s'] is not None
                if not valid:
                    raise RuntimeError(f'output, exit, timeout or kernel timer check failed: {stem} (status {row["status"]})')
                rows.append({'pair': pair, 'arm': arm, **row})
            load['after'] = os.getloadavg()
            manifest['measurement']['pair_loads'].setdefault(case, []).append(load)
            t.save(root/'manifest.json', manifest)
        results[case] = {'runs': rows, 'skips': skips, 'oracle': str(path), 'oracle_sha256': digest}
        t.save(root/'results.json', results)


def interval(numerator, denominator):
    pairs = sorted(set(numerator) & set(denominator))
    if not pairs:
        return None
    ratios = [numerator[i]/denominator[i] for i in pairs]
    rng = random.Random(t.SEED)
    draws = sorted(statistics.median(rng.choices(ratios, k=len(ratios))) for _ in range(10000))
    return statistics.median(ratios), draws[249], draws[9749]


def report(root, append):
    m = json.loads((root/'manifest.json').read_text())
    data = json.loads((root/'results.json').read_text())
    arms = m['measurement']['arms']
    summaries = {a: {'sbcl-best': [], 'c': []} for a in arms}
    history = []
    print('# Cross-language comparison (AI-authored)\n')
    for case, record in data.items():
        times = {a: {r['pair']: r['elapsed_ns']/1e9 for r in record['runs'] if r['arm'] == a and r['pair'] >= 0} for a in arms}
        best = min((a for a in ('bender-plain', 'bender-native') if times.get(a)), key=lambda a: statistics.median(times[a].values()), default=None)
        print(f'## {case}\n\nBest Bender: {best or "unavailable"}\n')
        print('| Arm | Median wall (s) | / sbcl-best (95% CI) | / c (95% CI) |\n|---|---:|---:|---:|')
        all_ran = all(times[a] for a in arms)
        for arm in arms:
            def cell(base):
                result = interval(times[arm], times.get(base, {}))
                if result and all_ran:
                    summaries[arm][base].append(result[0])
                return f'{result[0]:.3f} [{result[1]:.3f}, {result[2]:.3f}]' if result else '—'
            med = f'{statistics.median(times[arm].values()):.6f}' if times[arm] else f'skipped: {record["skips"].get(arm, "no data")}'
            print(f'| {arm} | {med} | {cell("sbcl-best")} | {cell("c")} |')
        print()
        vals = [interval(times.get(best, {}), times.get(a, {})) for a in ('sbcl-best', 'c', 'rust')]
        history.append((case, best, vals))
    print('## Summary (geometric mean; programs where all selected arms ran)\n')
    print('| Arm | / sbcl-best | / c |\n|---|---:|---:|')
    for arm in arms:
        def gm(base):
            v = summaries[arm][base]
            return f'{statistics.geometric_mean(v):.3f} (n={len(v)})' if v else '—'
        print(f'| {arm} | {gm("sbcl-best")} | {gm("c")} |')
    if append:
        from datetime import date
        with HISTORY.open('a') as f:
            for case, best, vals in history:
                numbers = [f'{x[0]:.6f}' if x else '—' for x in vals]
                f.write(f'| {date.today().isoformat()} | {m["git_head"]} | {case} | {m["measurement"]["size"]} | {best or "—"} | {" | ".join(numbers)} |\n')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('action', choices=('build', 'measure', 'report'))
    p.add_argument('root', type=Path)
    p.add_argument('--arms', default=','.join(ARMS))
    p.add_argument('--programs', default=','.join(t.CASES))
    p.add_argument('--size', choices=('small', 'perf'), default='perf')
    p.add_argument('--pairs', type=int, default=5)
    p.add_argument('--per-language-timeout', type=int, default=600)
    p.add_argument('--skip-config', help='JSON mapping size -> program -> list of arms')
    p.add_argument('--skip-quiet-check', action='store_true')
    p.add_argument('--append-history', action='store_true')
    a = p.parse_args()
    if a.pairs < 1 or a.per_language_timeout < 1:
        p.error('pairs and timeout must be positive')
    arms, cases = selection(a.arms, ARMS), selection(a.programs, t.CASES)
    root = a.root.resolve()
    if a.action == 'build':
        build(root, arms, cases)
    elif a.action == 'measure':
        measure(root, a, arms, cases)
    else:
        report(root, a.append_history)


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
