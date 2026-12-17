"""AI-authored evidence gate shared by the eight-row and extended PGO arms."""
import ast
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import tempfile
import time

from measure import SINGLE_THREAD_ENV


class TrainingError(Exception):
    pass


# Only the data forms emitted by %j for auto-PGO records and manifests.
END = {'[': ']', '@[': ']', '(': ')', '{': '}', '@{': '}'}
TOKEN = re.compile(
    r'@?[\[\{]|[\]()\}]|"(?:[^"\\\r\n]|\\(?:[0abefnrtv"\\]|x[0-9a-fA-F]{2}))*"'
    r'|[^\s"@{}\[\]()]+|\S'
)


def regular_file(path):
    try:
        info = path.lstat()
    except FileNotFoundError:
        return False
    return stat.S_ISREG(info.st_mode) and info.st_size > 0


def read_metadata(path):
    """Read the driver's serialized data without executing Bender code."""
    def value():
        token = pending.pop()
        if token in END:
            items = []
            while pending and pending[-1] != END[token]:
                items.append(value())
            if not pending:
                raise ValueError('unclosed collection')
            pending.pop()
            if token.endswith('{'):
                keys = items[::2]
                if len(items) % 2 or len(set(keys)) != len(keys):
                    raise ValueError('invalid map')
                return dict(zip(keys, items[1::2]))
            return items
        if token.startswith('"'):
            spelling = re.sub(r'\\\\|\\e', lambda m: r'\x1b' if m.group() == r'\e' else m.group(), token)
            return os.fsdecode(ast.literal_eval('b' + spelling))
        if re.fullmatch(r':[a-z][a-z0-9-]*', token):
            return token
        if token in ('NaN', 'Infinity', '-Infinity'):
            raise ValueError('non-finite atom')
        return None if token == 'nil' else json.loads(token)

    try:
        if not regular_file(path):
            raise ValueError('not a nonempty regular file')
        pending = TOKEN.findall(path.read_text(encoding='ascii'))[::-1]
        result = value()
        if pending or not isinstance(result, dict):
            raise ValueError('expected one metadata map')
        return result
    except (OSError, ValueError, SyntaxError, TypeError, IndexError, RecursionError) as exc:
        raise TrainingError(f'missing or invalid PGO metadata: {path}') from exc


def fnv64(data):
    """Source identity used by aot-source-identity in src/boot/boot.ben."""
    result = 14695981039346656037
    for byte in data:
        result = ((result ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return str(result)


def profile_snapshot(cache):
    """Check each observation appears as a new profile/record pair."""
    profiles = {}
    if cache.resolve() != cache:
        raise TrainingError(f'foreign PGO cache path: {cache}')
    if cache.exists():
        for profile in cache.glob('*.jdn'):
            record = profile.with_name(profile.name + '.workload')
            if not regular_file(profile) or not regular_file(record):
                raise TrainingError(f'incomplete PGO observation: {profile}')
            profiles[profile] = tuple(
                hashlib.sha256(path.read_bytes()).hexdigest() for path in (profile, record)
            )
        if set(cache.glob('*.workload')) != {
            path.with_name(path.name + '.workload') for path in profiles
        }:
            raise TrainingError(f'orphaned PGO workload record: {cache}')
    return profiles


def check_observation(record, exe, source_hash, path_tag, args, stdout):
    if record.get(':source-hash') != source_hash:
        raise TrainingError('stale PGO observation: source content changed')
    if record.get(':path-tag') != path_tag or record.get(':binary') != str(exe):
        raise TrainingError('cross-entry PGO observation: source path or executable differs')
    has_stdin = record.get(':has-stdin')
    if not (
        record.get(':version') == 1
        and record.get(':source') == ':auto-pgo'
        and record.get(':replayable') is True
        and isinstance(has_stdin, bool)
        and record.get(':stdin-bytes') == ('' if has_stdin else None)
    ):
        raise TrainingError(f'PGO observation is not replayable with empty stdin: {record.get(":reason")}')
    if (record.get(':argv') != list(args) or record.get(':args') != ' '.join(args)
            or record.get(':stdout-bytes') != len(stdout)):
        raise TrainingError('PGO observation does not describe the observed workload')
    return has_stdin


def check_install(log, exe, manifest, source, source_digest, args, has_stdin, stdout):
    workload_args = ' '.join(args)
    required = {
        'bender --aot: --pgo-auto merging 2 auto profiles over 1 workloads',
        f'bender --aot: --pgo-auto workload 0 runs=2 argv="{workload_args}"',
        'bender --aot: --pgo-auto published 1 gateable workloads',
        f'bender --aot: pgo parity ok, installed {exe}',
    }
    if not required.issubset(log.splitlines()) or not regular_file(exe) or not os.access(exe, os.X_OK):
        raise TrainingError('third build did not install a verified PGO image')
    meta = read_metadata(manifest)
    workloads = meta.get(':workloads')
    if (meta.get(':version') != 3 or meta.get(':schema') != 1
            or meta.get(':sources') != [[str(source), f'fnv64:{source_digest}']]
            or not isinstance(workloads, list) or len(workloads) != 1
            or not isinstance(workloads[0], dict)):
        raise TrainingError('published PGO manifest does not describe this entry')
    workload = workloads[0]
    if (workload.get(':args') != workload_args or workload.get(':has-stdin') is not has_stdin
            or workload.get(':stdin-bytes') != ('' if has_stdin else None)):
        raise TrainingError('published PGO manifest describes a different workload')
    generation = None
    artifacts = ((meta.get(':aggregate'), 'aggregate.jdn'),
                 (workload.get(':profile'), 'profile.jdn'),
                 (workload.get(':oracle'), 'oracle.out'))
    for location, name in artifacts:
        if not isinstance(location, str):
            raise TrainingError(f'published PGO manifest is missing {name}')
        path = Path(location)
        if (path.parent.parent != manifest.parent or path.resolve() != path
                or not path.parent.name.startswith(exe.name + '.rev-')
                or (generation is not None and generation != path.parent)
                or path.name != name or not regular_file(path)):
            raise TrainingError(f'published PGO manifest has a missing or foreign {name}: {path}')
        generation = path.parent
    if (generation / 'oracle.out').read_bytes() != stdout:
        raise TrainingError('compiler replay output differs from the two verified observations')


def train(ctx, *, bender, source, out, executable, args, cwd, env, flags, verify, smoke=False):
    """Build/observe/build/observe/build in a fresh cache; return only a gated image."""
    work = Path(tempfile.mkdtemp(prefix='training-', dir=out)).resolve()
    cache = work / 'cache'
    profile_dir = cache / 'bender/pgo'
    exe = work / executable
    manifest = profile_dir / (executable + '.meta')
    empty_input = work / 'empty.stdin'
    empty_input.touch()
    source = Path(source).resolve()
    source_bytes = source.read_bytes()
    source_digest = fnv64(source_bytes)
    source_hash = fnv64(f'fnv64:{source_digest}'.encode())[-12:]
    path_tag = fnv64(b'path:' + os.fsencode(source))[-12:]
    workflow = []
    build_env = {**SINGLE_THREAD_ENV, **env,
                 'XDG_CACHE_HOME': str(cache), 'BENDER_NO_PROFILE': '1', 'BENDER_JIT': 'off',
                 'BENDER_AUTO_PGO': None, 'BENDER_AUTO_PGO_ACTIVE': None,
                 'BENDER_AUTO_PGO_MIN_CALLS': None, 'BENDER_AUTO_PGO_MIN_MS': None,
                 'BENDER_AUTO_PGO_REPLAY_MIN_SEC': None,
                 'BENDER_PROFILE': None, 'BENDER_PROFILE_OUT': None}
    collect_env = {**build_env, 'BENDER_NO_PROFILE': None}
    if smoke:
        collect_env['BENDER_AUTO_PGO_MIN_CALLS'] = '0'
    build = [bender, '--aot', str(source), *flags, '-o', str(exe)]
    observe = [str(exe), *args]

    def run(phase, argv, overrides):
        log = work / f'{phase}.log'
        ctx.log(f'  $ {" ".join(argv)} ({log})')
        child_env = {**os.environ, **overrides}
        with empty_input.open('rb') as stdin:
            start = time.perf_counter_ns()
            result = subprocess.run(argv, cwd=cwd, env={
                key: val for key, val in child_env.items() if val is not None
            }, stdin=stdin, capture_output=True, timeout=1800)
            elapsed_ms = (time.perf_counter_ns() - start) / 1e6
        log.write_bytes(result.stdout + result.stderr)
        workflow.append({'phase': phase, 'argv': argv, 'cwd': cwd, 'env': overrides,
                         'stdin': str(empty_input), 'log': str(log), 'process_ms': elapsed_ms})
        if result.returncode:
            raise TrainingError(f'{phase} failed (rc={result.returncode}; log: {log})')
        return result

    try:
        profiles = {}
        stdout = None
        has_stdin = None
        for index in range(1, 4):
            if source.read_bytes() != source_bytes or manifest.exists() or manifest.is_symlink():
                raise TrainingError('stale source or preexisting PGO manifest')
            if profile_snapshot(profile_dir) != profiles:
                raise TrainingError('PGO evidence changed between observations and builds')
            exe.unlink(missing_ok=True)  # ensure every build really produces its own output
            result = run(f'build-{index}', build, build_env)
            if index == 3:
                check_install(result.stderr.decode(errors='replace'), exe, manifest,
                              source, source_digest, args, has_stdin, stdout)
                if source.read_bytes() != source_bytes or profile_snapshot(profile_dir) != profiles:
                    raise TrainingError('source or PGO observations changed during training')
                break
            if not regular_file(exe) or manifest.exists() or profile_snapshot(profile_dir) != profiles:
                raise TrainingError('collection build did not produce an untrained image')
            observed = run(f'observe-{index}', observe, collect_env).stdout
            if not observed or not verify(observed) or (stdout is not None and observed != stdout):
                raise TrainingError(f'wrong or inconsistent output from PGO observation {index}')
            stdout = observed
            current = profile_snapshot(profile_dir)
            new = current.keys() - profiles.keys()
            expected = f'{executable}.jdn' if index == 1 else f'{executable}.jdn.run-{source_hash}-0.jdn'
            profile = profile_dir / expected
            if new != {profile} or any(current.get(path) != digest for path, digest in profiles.items()):
                raise TrainingError(f'PGO observation {index} did not record exactly one new profile')
            record = profile.with_name(profile.name + '.workload')
            captured_stdin = check_observation(read_metadata(record), exe, source_hash, path_tag, args, stdout)
            if has_stdin is not None and has_stdin != captured_stdin:
                raise TrainingError('PGO observations used different stdin identities')
            has_stdin = captured_stdin
            workflow[-1].update(profile=str(profile), workload=str(record),
                                stdout_sha256=hashlib.sha256(stdout).hexdigest())
            profiles = current
    except (OSError, UnicodeError, subprocess.TimeoutExpired, TrainingError) as exc:
        raise TrainingError(f'{exc} (PGO work: {work})') from exc
    workflow[-1].update(verified_manifest=str(manifest),
                        installed_sha256=hashlib.sha256(exe.read_bytes()).hexdigest())
    return str(exe), workflow
