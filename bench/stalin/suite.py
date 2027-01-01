"""AI-authored adapter for the local Stalin old and FDLCC benchmark suites."""
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor, as_completed
from tempfile import TemporaryDirectory
from time import perf_counter_ns
from micro.panel import chez
from . import takr


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OLD = (
    'boyer', 'browse', 'cpstak', 'ctak', 'dderiv', 'deriv', 'destruct', 'div-iter', 'div-rec',
    'fft', 'fprint', 'fread', 'puzzle', 'tak', 'takl', 'takr', 'tprint', 'traverse', 'traverse-init',
    'fannkuch', 'simplex', 'em-functional', 'em-functional-partial-split', 'em-functional-split',
    'em-functional-do-split', 'em-imperative', 'em-imperative-split', 'nfm', 'integ', 'integ2',
    'gold', 'gold2', 'sort', 'sort2', 'dfa', 'dfa2', 'graphs', 'lattice',
)
FDLCC = (
    'boyer', 'graphs', 'lattice', 'nucleic2', 'matrix', 'earley', 'scheme', 'conform',
    'nboyer', 'sboyer', 'dynamic', 'fannkuch', 'simplex', 'em-functional', 'em-imperative',
    'nfm', 'integ', 'gold', 'sort', 'rrr',
)
CASES = tuple(dict.fromkeys((*OLD, *FDLCC)))
INPUTS = {
    'fread': ('fprint.tst',), 'dfa': ('train2000.cform',), 'dfa2': ('train2000.cform',),
    'dynamic': ('dynamic-original.sc',), 'nfm': ('pick-up00-0.pgm', 'pick-up00-1.pgm'),
}
OUTPUTS = {'fprint': ('fprint.tst',), 'nfm': ('pick-up-flow.pgm',)}
KNOWN_STDOUT = {**dict.fromkeys(('tak', 'takr', 'ctak', 'cpstak'), b'7\n' * 1000),
                'takl': b'(7 6 5 4 3 2 1)\n' * 1000, 'fannkuch': b'38\n' * 10,
                'integ': b'0.0\n'}
NUMERIC_STDOUT = {'gold': 1e-10, 'gold2': 1e-10}
DIALECTS = ('Chez', 'Stalin', 'Scheme->C', 'Gambit-C', 'Bigloo', 'Chicken')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def port_path(case, arm):
    suffix = {'bender-aot-native': 'ben', 'bender-loop-jit': 'ben', 'c': 'c', 'python': 'py',
              'cruby': 'rb', 'cruby-yjit': 'rb', 'natalie': 'rb', 'clojurenative': 'jank',
              'rust': 'rs', 'julia': 'jl', 'go': 'go', 'sbcl': 'lisp',
              'node': 'js', 'bun': 'js', 'deno': 'js', 'lua': 'lua', 'luajit': 'lua'}.get(arm)
    if suffix is None:
        return None
    source = HERE / 'ports' / f'{case}.{suffix}'
    families = {'tak': 'tak', 'cpstak': 'tak', 'div-iter': 'div', 'div-rec': 'div',
                'gold': 'gold', 'gold2': 'gold'}
    if case in families:
        shared = HERE / 'ports' / f'{families[case]}-family.{suffix}'
        if shared.is_file():
            return shared
    return source if source.is_file() else None


def has_port(case, arm):
    return (arm in ('stalin', 'chez') or (case == 'takr' and arm in takr.TARGETS)
            or port_path(case, arm) is not None)


def source_directory(path):
    path = path.expanduser().resolve()
    return path / 'benchmarks' if (path / 'benchmarks').is_dir() else path


def select_dialect(text, dialect):
    """Apply the source's upstream compiler-specific blocks without editing it."""
    prefix = {'Chez': '(optimize-level 3)\n',
              'Stalin': '(define exit (foreign-procedure (int) no-return "exit"))\n'}
    result, active = [prefix[dialect]], None
    for line in text.splitlines(keepends=True):
        tag = line.strip().removeprefix(';;; begin ').removeprefix(';;; end ')
        if line.startswith(';;; begin ') and tag in DIALECTS:
            if active is not None:
                raise ValueError('nested Scheme dialect block')
            active = tag
        elif line.startswith(';;; end ') and tag in DIALECTS:
            if active != tag:
                raise ValueError('unmatched Scheme dialect block')
            active = None
        elif active in (None, dialect):
            result.append(line)
    if active is not None:
        raise ValueError(f'unterminated {active} dialect block')
    if dialect == 'Chez':
        result.append('\n(exit)\n')
    return ''.join(result)


def tool(name, override=None):
    executable = shutil.which(override or name)
    if not executable:
        raise FileNotFoundError(f'{override or name} unavailable')
    return str(Path(executable).absolute())


def capture(argv, cwd, env, timeout):
    start = perf_counter_ns()
    try:
        run = subprocess.run(argv, cwd=cwd, env=env, stdin=subprocess.DEVNULL, capture_output=True,
                             timeout=timeout, check=False)
        return {'rc': run.returncode, 'ms': (perf_counter_ns() - start) / 1e6,
                'stderr': run.stderr[-1500:].decode(errors='replace')}, run.stdout
    except subprocess.TimeoutExpired:
        return {'rc': 'timeout', 'ms': None, 'stderr': ''}, b''
    except OSError as exc:
        return {'rc': 'launch failed', 'ms': None, 'stderr': str(exc)}, b''


def compile_program(argv, dest, env, builds):
    result, stdout = capture(argv, dest, env, 600)
    builds.append(dict(result, argv=list(map(str, argv)), stdout_tail=stdout[-1500:].decode(errors='replace')))
    if result['rc'] != 0:
        raise ValueError(f'build rejected ({result["rc"]}): {result["stderr"]}')
    binary = dest / 'app'
    if not os.access(binary, os.X_OK):
        raise ValueError('build did not emit an executable')
    return binary


def prepare(case, arm, source, dest, env, builds):
    if arm in ('chez', 'stalin'):
        original = source / f'{case}.sc'
        dialect = 'Chez' if arm == 'chez' else 'Stalin'
        staged = dest / ('app.ss' if arm == 'chez' else 'app.sc')
        staged.write_text(select_dialect(original.read_text(encoding='utf-8'), dialect), encoding='utf-8')
        if arm == 'chez':
            return [chez.executable(), '--script', staged]
        stalin = tool('stalin', os.environ.get('STALIN_BIN'))
        # Keep architecture/compiler selection with the installed toolchain;
        # the upstream 0.11 wrapper hard-codes obsolete target architectures.
        flags = ['-Ob', '-Om', '-On', '-Or', '-Ot']
        if case in ('nucleic2', 'simplex', 'em-functional', 'em-imperative', 'nfm', 'integ', 'gold', 'sort'):
            flags.append('-d')
        if case == 'dynamic':
            flags.append('-do-not-index-allocated-structure-types-by-expression')
        if case == 'scheme':
            flags.extend(('-clone-size-limit', '0', '-do-not-index-allocated-structure-types-by-expression',
                          '-do-not-index-constant-structure-types-by-expression', '-treat-all-symbols-as-external'))
        return [compile_program([stalin, *flags, 'app'], dest, env, builds)]

    if case == 'takr' and arm in takr.TARGETS:
        program = takr.stage(source / 'takr.sc', dest, arm)
    else:
        program = port_path(case, arm)
    args = [case] if program.stem.endswith('-family') else []
    if arm.startswith('bender-'):
        bender = ROOT / 'build/bender'
        if arm == 'bender-aot-native':
            cmd = [bender, '--aot', program, '--native', '--no-jit', '--no-auto-pgo', '-o', dest / 'app']
            if env.get('BENCH_OPTIMIZED_BACKEND'):
                for name in INPUTS.get(case, ()):
                    shutil.copyfile(source / name, dest / name)
                cmd = [sys.executable, ROOT/'bench/optimized_build.py', env['BENCH_OPTIMIZED_BACKEND'],
                       bender, program, dest/'app', '', *args]
            exe = compile_program(cmd, dest, env, builds)
            return [exe, *args]
        return [bender, program, *args]
    if arm in ('c', 'rust', 'go'):
        compiler, flags = {'c': ('cc', ['-O2']), 'rust': ('rustc', ['-O']),
                           'go': ('go', ['build'])}[arm]
        return [compile_program([tool(compiler), *flags, '-o', dest / 'app', program],
                                dest, env, builds), *args]
    scripts = {
        'python': ('python3', []), 'julia': ('julia', ['--startup-file=no', '-t', '1']),
        'sbcl': ('sbcl', ['--noinform', '--no-sysinit', '--no-userinit', '--script']),
        'node': ('node', []), 'bun': ('bun', ['run']), 'deno': ('deno', ['run', '--no-prompt']),
        'lua': ('lua', []), 'luajit': ('luajit', []),
    }
    if arm in scripts:
        interpreter, flags = scripts[arm]
        return [tool(interpreter), *flags, program, *args]
    if arm == 'clojurenative':
        return [tool('jank', os.environ.get('CLOJURENATIVE_BIN') or shutil.which('clojurenative')),
                'run', program, '--', *args]
    if arm == 'natalie':
        natalie = tool('natalie', os.environ.get('NATALIE_BIN'))
        return [compile_program([natalie, '-c', dest / 'app', program], dest, env, builds), *args]
    return [tool('ruby', os.environ.get('RUBY_BIN')),
            '--yjit' if arm == 'cruby-yjit' else '--disable-yjit', program, *args]


def launch(case, argv, source, dest, env, timeout):
    with TemporaryDirectory(prefix='trial-', dir=dest) as attempt:
        work = Path(attempt)
        for name in INPUTS.get(case, ()):
            shutil.copyfile(source / name, work / name)
        result, stdout = capture(argv, work, env, timeout)
        files = {}
        for name in OUTPUTS.get(case, ()):
            output = work / name
            if output.is_file():
                files[name] = digest(output.read_bytes())
        result.update(stdout_sha256=digest(stdout), stdout_bytes=len(stdout), files=files)
        if case in NUMERIC_STDOUT:
            result['numeric_stdout'] = finite_number(stdout)
        return result


def observable(sample):
    return sample['stdout_bytes'] > 0 or bool(sample['files'])


def finite_number(stdout):
    try:
        number = float(stdout)
    except ValueError:
        return None
    return number if math.isfinite(number) else None


def signature(case, sample):
    value = sample['numeric_stdout'] if case in NUMERIC_STDOUT else sample['stdout_sha256']
    return value, sample['files']


def matches(case, sample, expected):
    value, files = signature(case, sample)
    reference, expected_files = expected
    if files != expected_files or value is None or reference is None:
        return False
    if case in NUMERIC_STDOUT:
        return math.isclose(value, reference, rel_tol=NUMERIC_STDOUT[case])
    return value == reference


def run_case(case, arms, source, out, blocks, timeout, env, cached=None):
    rows, commands = {}, {}
    # Chez supplies a reference for Scheme workloads without a tracked stdout
    # oracle. Its launch is untimed and can be used even if not being ranked.
    ready_order = list(arms)
    if cached is None and case not in KNOWN_STDOUT and 'chez' not in arms and any(has_port(case, arm) for arm in arms):
        ready_order.insert(0, 'chez')
    for arm in ready_order:
        if not has_port(case, arm):
            rows[arm] = {'status': 'no port'}
            continue
        dest = out / case / arm
        dest.mkdir(parents=True)
        row = rows[arm] = {'status': 'ready', 'builds': [], 'samples': []}
        try:
            commands[arm] = prepare(case, arm, source, dest, env, row['builds'])
            row['argv'] = list(map(str, commands[arm]))
            row['check'] = launch(case, commands[arm], source, dest, env, timeout)
            if row['check']['rc'] != 0:
                raise ValueError(f'check rejected ({row["check"]["rc"]})')
        except (OSError, ValueError, UnicodeError) as exc:
            row['status'] = str(exc)

    reference = (cached if cached is not None else rows).get('chez', {}).get('check')
    expected = None
    if case in KNOWN_STDOUT:
        expected = digest(KNOWN_STDOUT[case]), {}
    elif reference and reference['rc'] == 0:
        expected = signature(case, reference)
        if expected[0] is None:
            expected = None

    for arm in arms:
        row = rows[arm]
        if row['status'] != 'ready':
            continue
        if expected is None:
            row['status'] = 'no output reference'
        elif not matches(case, row['check'], expected) or set(row['check']['files']) != set(OUTPUTS.get(case, ())):
            row['status'] = 'reference output mismatch'
        elif not observable(row['check']):
            row['status'] = 'exit only (no output oracle)'

    for block in range(blocks):
        order = arms[block % len(arms):] + arms[:block % len(arms)] if arms else []
        for arm in order:
            row = rows[arm]
            if row['status'] not in ('ready', 'exit only (no output oracle)'):
                continue
            sample = launch(case, commands[arm], source, out / case / arm, env, timeout)
            row['samples'].append(sample)
            if sample['rc'] != 0 or not matches(case, sample, expected):
                row['status'] = f'timed result rejected ({sample["rc"]})'
    for row in rows.values():
        if row['status'] == 'ready':
            row['status'] = 'verified'
    return {arm: rows[arm] for arm in arms}


def run(source, out, arms, blocks, timeout, base_env, jobs=1, oracle=None):
    source = source_directory(source)
    out.mkdir(parents=True, exist_ok=False)
    env = {**base_env, 'BENDER_NO_PROFILE': '1', 'BENDER_JIT_LOOPS': '1'}
    for variable in ('RUBYOPT', 'RUBYLIB', 'BENDER_PROFILE', 'BENDER_AUTO_PGO'):
        env.pop(variable, None)
    results = {}
    receipt = {'source': str(source), 'blocks': blocks, 'arms': arms, 'results': results, 'inputs': {}, 'jobs': jobs}
    sources = {f'{case}.sc' for case in CASES}
    fixtures = {item for names in INPUTS.values() for item in names}
    for name in sorted(sources | fixtures):
        path = source / name
        if path.is_file():
            receipt['inputs'][name] = digest(path.read_bytes())
    previous = None
    if oracle:
        previous = json.loads(oracle.read_text())
        if previous.get('inputs') != receipt['inputs']:
            raise ValueError('Scheme oracle input hashes differ')
        receipt['oracle_sha256'] = digest(oracle.read_bytes())
    def one(case):
        print(f'[stalin] {case}', flush=True)
        return run_case(case, arms, source, out, blocks, timeout, env,
                        **({'cached': previous['results'].get(case, {})} if previous else {}))

    def publish(case, result):
        results[case] = result
        receipt['results'] = {k: results[k] for k in CASES if k in results}
        temporary = out / 'results.tmp'
        temporary.write_text(json.dumps(receipt, indent=2) + '\n')
        temporary.replace(out / 'results.json')

    if jobs == 1:
        for case in CASES:
            publish(case, one(case))
    else:
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            pending = {pool.submit(one, case): case for case in CASES}
            for future in as_completed(pending):
                publish(pending[future], future.result())
    return receipt
