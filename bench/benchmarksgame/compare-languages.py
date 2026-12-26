#!/usr/bin/env python3
"""AI-authored, output-validated paired cross-language benchmark runner."""
import argparse
from datetime import datetime, timezone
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
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO/'bench/micro/panel'))
from ruby_native import executable as native_executable
from langs import Skip

spec = importlib.util.spec_from_file_location('tuples', HERE/'compare-tuples.py')
t = importlib.util.module_from_spec(spec)
spec.loader.exec_module(t)
ARMS = ('bender-plain', 'bender-native', 'sbcl', 'sbcl-best', 'c', 'rust',
        'node', 'bun', 'deno', 'python', 'chez', 'lua', 'luajit', 'ruby', 'julia', 'julia-warm',
        'natalie', 'clojurenative')
NATIVE_PEERS = ('natalie', 'clojurenative')
SOURCE_ARMS = ('bender-jit', 'bender-loop-jit')
EXTRA_ARMS = ('ruby-yjit',)
INTERP = {'node': ('js', 'js'), 'bun': ('js', 'js'), 'deno': ('js', 'js'),
          'python': ('python', 'py'), 'chez': ('chez', 'ss'), 'lua': ('lua', 'lua'),
          'luajit': ('lua', 'lua'), 'ruby': ('ruby', 'rb'), 'ruby-yjit': ('ruby', 'rb'),
          'clojurenative': ('clojurenative', 'jank')}
# This JSON is the default configuration; external JSON can override it.
DEFAULT_CONFIG = '{"perf": {}}'
HISTORY = REPO/'docs/internals/cross-language-history.md'


def executable(arm):
    if arm == 'natalie':
        return native_executable('NATALIE_BIN', 'natalie')
    if arm == 'clojurenative':
        return native_executable('CLOJURENATIVE_BIN', 'clojurenative', 'jank')
    if arm in ('ruby', 'ruby-yjit') and os.environ.get('RUBY_BIN'):
        return native_executable('RUBY_BIN', 'ruby')
    if arm == 'ruby-yjit':
        arm = 'ruby'
    names = {'julia': ['/opt/homebrew/bin/julia', 'julia'], 'julia-warm': ['/opt/homebrew/bin/julia', 'julia'], 'python': ['python3.14', 'python3'], 'ruby': ['/opt/homebrew/opt/ruby/bin/ruby', 'ruby'],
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


def input_path(case, size, root=None):
    if t.CASES[case][0] is not None:
        return None
    if size == 'perf' and root is not None and (root/'input.400000.fa').is_file():
        return root/'input.400000.fa'
    return HERE/'expected'/('input.1000.fa' if size == 'small' else 'input.400000.fa')


def invoke(argv, **kwargs):
    subprocess.run([str(x) for x in argv], check=True, **kwargs)


def build(root, arms, cases, keep_going=False):
    root.mkdir(parents=True, exist_ok=True)
    checkout = root/'checkout'
    if checkout.exists() and checkout.resolve() != REPO:
        raise RuntimeError('checkout path exists and is not this repository')
    if not checkout.exists():
        checkout.symlink_to(REPO, target_is_directory=True)
    tuple_arms = [a.removeprefix('bender-') for a in arms
                  if a.startswith('bender-') and a not in SOURCE_ARMS]
    sbcl_arms = [a for a in arms if a in ('sbcl', 'sbcl-best')]
    tools = {}

    def build_group(names, argv):
        try:
            invoke(argv)
        except (RuntimeError, OSError, subprocess.CalledProcessError) as exc:
            if not keep_going:
                raise
            tools.update({name: {'skip': f'build failed: {exc}'} for name in names})

    for action, selected in [('build', tuple_arms), ('sbcl-build', sbcl_arms)]:
        groups = [[arm] for arm in selected] if keep_going else [selected]
        for group in groups:
            if not group:
                continue
            names = [f'bender-{arm}' for arm in group] if action == 'build' else group
            build_group(names, [sys.executable, HERE/'compare-tuples.py', action, root,
                                '--arms', ','.join(group), '--programs', ','.join(cases)])
            if keep_going and names[0] not in tools:
                receipt = root/('builds.json' if action == 'build' else 'sbcl-builds.json')
                if receipt.is_file():
                    receipt.rename(root/f'builds-{names[0]}.json')
    for arm in ('c', 'rust'):
        if arm in arms:
            build_group([arm], [HERE/'ports'/arm/'build.sh', root/arm])
    for arm in arms:
        if arm in tools:
            continue
        if arm.startswith('bender-'):
            exe = str(REPO/'build/bender')
        else:
            try:
                exe = executable(arm)
            except (Skip, RuntimeError) as exc:
                if not keep_going and not isinstance(exc, Skip):
                    raise
                tools[arm] = {'skip': str(exc)}
                continue
        option = 'print-binary-version' if arm == 'clojurenative' else '--version'
        probe = [exe, option]
        probe_env = dict(t.ENV)
        if arm in ('ruby', 'ruby-yjit'):
            yjit = arm == 'ruby-yjit'
            option = '--yjit' if yjit else '--disable-yjit'
            expected = 'true' if yjit else 'false'
            probe = [exe, option, '-e',
                     f'abort unless !!(defined?(RubyVM::YJIT) && RubyVM::YJIT.enabled?) == {expected}; puts RUBY_DESCRIPTION']
            for variable in ('RUBYOPT', 'RUBYLIB'):
                probe_env.pop(variable, None)
        p = subprocess.run(probe, capture_output=True, text=True, env=probe_env)
        if arm in ('ruby', 'ruby-yjit') and p.returncode:
            tools[arm] = {'skip': 'Ruby execution-mode probe failed'}
            continue
        tools[arm] = {'path': exe, 'version': (p.stdout or p.stderr).strip(), 'sha256': t.sha(exe)}
    files = {}
    native_builds = {}
    for case in cases:
        for arm in arms:
            if 'skip' in tools[arm]:
                continue
            if arm in SOURCE_ARMS:
                p = HERE/f'{case}.ben'
            elif arm.startswith('bender-'):
                p = root/'images'/case/arm.removeprefix('bender-')
            elif arm in ('sbcl', 'sbcl-best'):
                p = root/'sbcl'/arm/f'{case}.fasl'
            elif arm in ('c', 'rust'):
                p = root/arm/case
            elif arm in ('julia', 'julia-warm'):
                p = HERE/'ports/julia'/f'{case}.jl'
            elif arm == 'natalie':
                src = HERE/'ports/ruby'/f'{case}.rb'
                if not src.is_file():
                    continue
                files[str(src)] = t.sha(src)
                directory = root/'natalie'
                directory.mkdir(exist_ok=True)
                p = directory/case
                log = directory/f'{case}.log'
                argv = [tools[arm]['path'], '-c', str(p), str(src)]
                start = time.perf_counter_ns()
                with log.open('wb') as output:
                    try:
                        proc = subprocess.run(argv, cwd=directory, env=t.ENV, stdout=output,
                                              stderr=subprocess.STDOUT, timeout=600)
                        rc = proc.returncode
                    except subprocess.TimeoutExpired:
                        rc = None
                ok = rc == 0 and os.access(p, os.X_OK)
                native_builds[case] = {'rc': rc, 'ok': ok, 'log': str(log), 'argv': argv,
                                       'ms': (time.perf_counter_ns() - start) / 1e6}
                if not ok:
                    continue
            else:
                folder, ext = INTERP[arm]
                p = HERE/'ports'/folder/f'{case}.{ext}'
                if not p.exists():
                    continue
            files[str(p)] = t.sha(p)
    if 'julia-warm' in arms:
        p = HERE/'harness/julia-timed-main.jl'
        files[str(p)] = t.sha(p)
    t.save(root/'manifest.json', {'schema_version': 1, 'ai_authored': True, 'arms': arms,
           'programs': cases, 'toolchains': tools, 'files': files,
           'git_head': subprocess.check_output(['git', '-C', str(REPO), 'rev-parse', 'HEAD'], text=True).strip(),
           'platform': platform.platform(), 'measurement': None, 'natalie_builds': native_builds})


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



class PairSampler:
    """Sample external CPU activity; benchmark descendants are not contamination."""
    def __init__(self):
        self.stop_event = threading.Event()
        self.samples = []
        self.error = None
        self.thread = threading.Thread(target=self._run, daemon=True)

    def _run(self):
        try:
            while not self.stop_event.is_set():
                output = subprocess.check_output(['ps', '-axo', 'pid=,ppid=,pcpu=,command='], text=True)
                processes = []
                for line in output.splitlines():
                    fields = line.strip().split(None, 3)
                    if len(fields) == 4:
                        processes.append((int(fields[0]), int(fields[1]), float(fields[2]), fields[3]))
                descendants = {os.getpid()}
                while True:
                    expanded = descendants | {pid for pid, ppid, _, _ in processes if ppid in descendants}
                    if expanded == descendants:
                        break
                    descendants = expanded
                rows = []
                for pid, _, cpu, cmd in processes:
                    if cpu <= 15 or pid in descendants:
                        continue
                    lower = cmd.lower()
                    webkit = 'webkit' in lower and ('content' in lower or 'gpu' in lower)
                    exempt = not webkit and any(x in lower for x in ('anton', 'blueant', 'c0ntext', 'windowserver'))
                    if webkit:
                        result = subprocess.run(['lsof', '-p', str(pid)], capture_output=True, text=True)
                        exempt = 'dev.antoncode.anton' in result.stdout
                    rows.append({'pid': pid, 'cpu_percent': cpu, 'command': cmd, 'exempt': exempt})
                self.samples.append({'time_ns': time.time_ns(), 'processes_over_15_percent': rows})
                self.stop_event.wait(1)
        except Exception as exc:
            self.error = str(exc)

    def start(self):
        self.thread.start()

    def finish(self):
        self.stop_event.set()
        self.thread.join()
        if self.error or not self.samples:
            raise RuntimeError(f'pair CPU sampling failed: {self.error or "no samples"}')
        return self.samples


def command(root, manifest, case, arm, size):
    n = t.CASES[case][0 if size == 'small' else 1]
    arg = [] if n is None else [str(n)]
    env = dict(t.ENV)
    if 'skip' in manifest['toolchains'][arm]:
        return None, env
    if arm in ('ruby', 'ruby-yjit', 'natalie'):
        for variable in ('RUBYOPT', 'RUBYLIB'):
            env.pop(variable, None)
    if arm in SOURCE_ARMS:
        env.update(BENDER_LANES='0', BENDER_NUM_THREADS='1',
                   BENDER_JIT_LOOPS=str(int(arm == 'bender-loop-jit')))
        cmd = [manifest['toolchains'][arm]['path'], HERE/f'{case}.ben', *arg]
    elif arm.startswith('bender-'):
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
    elif arm == 'natalie':
        if not manifest.get('natalie_builds', {}).get(case, {}).get('ok'):
            return None, env
        cmd = [root/arm/case, *arg]
    elif arm in ('julia', 'julia-warm'):
        src = HERE/'ports/julia'/f'{case}.jl'
        if arm == 'julia-warm':
            env['BENCH_JULIA_SOURCE'] = str(src)
            env['BENCH_INPUT'] = str(input_path(case, size, root) or '/dev/null')
            if n is not None:
                env['BENCH_ARGUMENT'] = str(n)
            src = HERE/'harness/julia-timed-main.jl'
        cmd = [manifest['toolchains'][arm]['path'], '-t', '1', '--startup-file=no', src, *arg]
    else:
        folder, ext = INTERP[arm]
        src = HERE/'ports'/folder/f'{case}.{ext}'
        if not src.is_file():
            return None, env
        prefix = {'deno': ['run'], 'chez': ['--script'],
                  'ruby': ['--disable-yjit'], 'ruby-yjit': ['--yjit']}.get(arm, [])
        cmd = [manifest['toolchains'][arm]['path'], *prefix, src, *arg]
        if arm == 'clojurenative':
            cmd = [manifest['toolchains'][arm]['path'], 'run', src, *(['--', *arg] if arg else [])]
    return [str(x) for x in cmd], env


def measure(root, args, arms, cases):
    manifest = json.loads((root/'manifest.json').read_text())
    if any(a not in manifest['arms'] for a in arms) or any(c not in manifest['programs'] for c in cases):
        raise RuntimeError('selection was not built')
    results_file = root/'results.json'
    if args.resume:
        for arm, tool in manifest['toolchains'].items():
            if arm in ('c', 'rust') or 'skip' in tool:
                continue  # Compiled binaries are verified separately.
            path = Path(tool['path'])
            if not path.is_file() or t.sha(path) != tool['sha256']:
                raise RuntimeError(f'toolchain changed or missing for {arm}: {path}')
        if not results_file.is_file() or not manifest.get('measurement'):
            raise RuntimeError('resume requires an existing measurement')
        measurement = manifest['measurement']
        if (measurement['size'] != args.size or measurement['pairs'] != args.pairs or
                measurement['arms'] != arms or measurement['programs'] != cases or
                measurement['timeout_seconds'] != args.per_language_timeout or
                measurement['preflight_mode'] != ('pair-guarded' if args.skip_quiet_check else 'quiet-and-pair-guarded')):
            raise RuntimeError('resume settings differ from original measurement')
        results = json.loads(results_file.read_text())
        original_head = manifest['git_head']
        changed = subprocess.check_output(['git', '-C', str(REPO), 'diff', '--name-only', original_head, 'HEAD', '--', 'bench/benchmarksgame', 'build/bender', 'tools'], text=True).strip()
        if changed:
            raise RuntimeError(f'benchmark sources changed since build: {changed}')
        stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
        manifest['measurement'].setdefault('resumptions', []).append({
            'at_utc': stamp, 'git_head': subprocess.check_output(['git', '-C', str(REPO), 'rev-parse', 'HEAD'], text=True).strip(),
            'runner_sha256': t.sha(Path(__file__)), 'discarded_partial_programs': []})
    else:
        if results_file.exists() or (root/'trials').exists():
            raise RuntimeError('measurement already exists; use a fresh root')
        results = {}
        stamp = None
    for path, digest in manifest['files'].items():
        if t.sha(path) != digest:
            raise RuntimeError(f'built artifact changed: {path}')
    config = json.loads(Path(args.skip_config).read_text()) if args.skip_config else json.loads(DEFAULT_CONFIG)
    skip = config.get(args.size, {})
    if args.resume:
        if config != manifest['measurement']['skip_config']:
            raise RuntimeError('resume skip configuration differs')
    else:
        manifest['measurement'] = {'size': args.size, 'arms': arms, 'programs': cases, 'pairs': args.pairs,
            'warmups': 1, 'timeout_seconds': args.per_language_timeout,
            'preflight_mode': 'pair-guarded' if args.skip_quiet_check else 'quiet-and-pair-guarded',
            'quiet_readings': [], 'skip_config': config, 'pair_loads': {}}
    t.save(root/'manifest.json', manifest)
    if not args.skip_quiet_check:
        readings = quiet_check()
        manifest['measurement']['quiet_readings'].extend(readings)
        t.save(root/'manifest.json', manifest)
        if any(not row['excluded'] for w in readings for row in w['processes_over_15_percent']):
            raise RuntimeError('quiet check failed; readings recorded in manifest')
    for case in cases:
        if args.resume and case in results:
            attempts = results[case].get('pair_attempts', [])
            complete = all(any(a['pair'] == pair and (not a['flagged'] or a['attempt'] == 1)
                               for a in attempts) for pair in range(-1, args.pairs))
            if complete:
                print(case, 'already complete; preserving', flush=True)
                continue
            manifest['measurement']['resumptions'][-1]['discarded_partial_programs'].append(case)
            manifest['measurement'].setdefault('interrupted_pair_loads', {})[case] = manifest['measurement']['pair_loads'].pop(case, [])
            t.save(root/'interrupted'/f'{stamp}-{case}.json', results[case])
            t.save(root/'manifest.json', manifest)
        path, digest = ref(case, args.size)
        inp = input_path(case, args.size, root)
        if inp and not inp.is_file():
            raise RuntimeError(f'missing input {inp}')
        if inp and args.size == 'perf' and inp.parent == root:
            expected = (HERE/'expected/perf/input.400000.fa.sha256').read_text().strip()
            if t.sha(inp) != expected:
                raise RuntimeError(f'input digest mismatch: {inp}')
        manifest['files'][str(path)] = t.sha(path)
        if inp:
            manifest['files'][str(inp)] = t.sha(inp)
        t.save(root/'manifest.json', manifest)
        rows, skips, failures = [], {}, {}
        for arm in arms:
            cmd, _ = command(root, manifest, case, arm, args.size)
            if cmd is None:
                build = manifest.get('natalie_builds', {}).get(case) if arm == 'natalie' else None
                skips[arm] = manifest['toolchains'][arm].get('skip') or (
                    f'build failed; see {build["log"]}' if build else 'port unavailable')
            elif arm in skip.get(case, []):
                skips[arm] = 'configured skip'
        print(case, 'skips:', skips, flush=True)
        active = [a for a in arms if a not in skips]
        attempts = []
        for pair in range(-1, args.pairs):
            for attempt in range(2):
                load = {'pair': pair, 'attempt': attempt, 'before': os.getloadavg(), 'after': None}
                sampler = PairSampler()
                sampler.start()
                try:
                    order = active[pair % len(active):] + active[:pair % len(active)] if active else []
                    for arm in order:
                        if arm in failures:
                            continue
                        cmd, env = command(root, manifest, case, arm, args.size)
                        t.TIMEOUT = args.per_language_timeout
                        stem = root/'trials'/case/(f'{stamp}-' if stamp else '') / f'{pair:03d}-{attempt}-{arm}' if stamp else root/'trials'/case/f'{pair:03d}-{attempt}-{arm}'
                        row = t.run(stem, cmd, env, inp, timed=True)
                        out = stem.with_suffix('.stdout')
                        valid = row['status'] == 0 and row['stdout_sha256'] == digest
                        if path.suffix == '.out':
                            valid = valid and out.read_bytes() == path.read_bytes()
                        if arm in ('sbcl', 'sbcl-best', 'julia-warm'):
                            valid = valid and row['kernel_s'] is not None
                        if not valid:
                            if arm in NATIVE_PEERS or getattr(args, 'keep_going', False):
                                failures[arm] = {'pair': pair, 'attempt': attempt, **row}
                                skips[arm] = f'output/exit rejected (status {row["status"]}); see {stem}'
                                continue
                            raise RuntimeError(f'output, exit, timeout or kernel timer check failed: {stem} (status {row["status"]})')
                        rows.append({'pair': pair, 'attempt': attempt, 'arm': arm, **row})
                finally:
                    samples = sampler.finish()
                load['after'] = os.getloadavg()
                load['samples'] = samples
                load['flagged'] = any(not process['exempt'] for sample in samples
                                      for process in sample['processes_over_15_percent'])
                attempts.append(load)
                manifest['measurement']['pair_loads'].setdefault(case, []).append(load)
                results[case] = {'runs': [r for r in rows if r['arm'] not in failures], 'skips': skips,
                                 'oracle': str(path),
                                 'oracle_sha256': digest, 'pair_attempts': attempts}
                if failures:
                    results[case]['failures'] = failures
                t.save(root/'manifest.json', manifest)
                t.save(root/'results.json', results)
                if not load['flagged']:
                    break
                if attempt == 0:
                    print(f'{case} pair {pair} flagged; repeating once', flush=True)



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
    print('Absolute times are load-caveated. Original attempts are used for statistics; retries are retained for inspection. Julia-warm uses in-process kernel time; other arms use whole-process wall time.\n')
    for arm in ('julia', 'julia-warm', *NATIVE_PEERS):
        if arm in m['toolchains']:
            tool = m['toolchains'][arm]
            print(f"{arm}: {tool.get('version') or tool.get('skip')}\n")
    for case, record in data.items():
        times = {a: {r['pair']: (r['kernel_s'] if a == 'julia-warm' else r['elapsed_ns']/1e9) for r in record['runs'] if r['arm'] == a and r['pair'] >= 0 and r.get('attempt', 0) == 0} for a in arms}
        best = min((a for a in arms if a.startswith('bender-') and times.get(a)),
                   key=lambda a: statistics.median(times[a].values()), default=None)
        print(f'## {case}\n\nBest Bender: {best or "unavailable"}\n')
        build = m.get('natalie_builds', {}).get(case)
        if build and build['ok']:
            print(f"Natalie offline build: {build['ms']:.3f} ms.\n")
        separate = record.get('separate_session_arms', [])
        if separate:
            print(f'Separate-session arms: {", ".join(separate)}; ratios involving them are unpaired median ratios without CI.\n')
        attempts = record.get('pair_attempts', [])
        flagged = sum(1 for x in attempts if x['flagged'])
        print(f'Flagged attempts: {flagged}/{len(attempts)} (including warmups and retries).')
        for item in attempts:
            print(f"- Pair {item['pair']}, attempt {item['attempt']}: load before {item['before']}, after {item['after']}; flagged={item['flagged']}")
        replacement = record.get('separate_session_pair_attempts', [])
        if replacement:
            print(f'Separate-session flagged attempts: {sum(1 for x in replacement if x["flagged"])}/{len(replacement)}.')
            for item in replacement:
                print(f"- Separate pair {item['pair']}, attempt {item['attempt']}: load before {item['before']}, after {item['after']}; flagged={item['flagged']}")
        print()
        print('| Arm | Median wall (s) | / sbcl-best (95% CI) | / c (95% CI) |\n|---|---:|---:|---:|')
        all_ran = all(times[a] for a in arms)
        for arm in arms:
            def cell(base):
                if arm in separate or base in separate:
                    if times[arm] and times.get(base):
                        ratio = statistics.median(times[arm].values()) / statistics.median(times[base].values())
                        if all_ran:
                            summaries[arm][base].append(ratio)
                        return f'{ratio:.3f} (unpaired; no CI)'
                    return '—'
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
    p.add_argument('--resume', action='store_true', help='preserve completed programs and rerun incomplete ones')
    p.add_argument('--keep-going', action='store_true', help='retain per-arm failures and run the remaining arms')
    a = p.parse_args()
    if a.pairs < 1 or a.per_language_timeout < 1:
        p.error('pairs and timeout must be positive')
    arms, cases = selection(a.arms, ARMS + SOURCE_ARMS + EXTRA_ARMS), selection(a.programs, t.CASES)
    root = a.root.resolve()
    if a.action == 'build':
        build(root, arms, cases, a.keep_going)
    elif a.action == 'measure':
        measure(root, a, arms, cases)
    else:
        report(root, a.append_history)


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
