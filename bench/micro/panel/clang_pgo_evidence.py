"""AI-authored verifier for the published P8 nsieve check-size evidence."""
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import stat

import pgo


class ProbeError(Exception):
    pass


def require(condition, reason):
    if not condition:
        raise ProbeError(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read(path):
    require(path.resolve() == path and pgo.regular_file(path), f'missing or foreign file: {path}')
    return path.read_bytes()


@dataclass(frozen=True)
class Evidence:
    source: Path
    args: list
    oracle: bytes
    profiles: tuple
    published: bytes
    stamp: dict
    tracked_paths: dict
    installed: Path
    recorded_revision: str | None

    def unchanged(self):
        for path, digest in self.tracked_paths.items():
            current = None
            if path.exists() or path.is_symlink():
                require(path.resolve() == path and stat.S_ISREG(path.lstat().st_mode),
                        f'P8 input replaced during probe: {path}')
                current = sha(path.read_bytes())
            require(current == digest, f'P8 input changed during probe: {path}')


def from_panel(root, source, bender, args, expected):
    receipt = root / 'results.json'
    packet = read(receipt)
    panel = json.loads(packet)
    extended = panel['suites']['extended']
    entry = 'nsieve/bender-aot-native-pgo'
    require(panel['smoke'] is True and extended['size'] == 'check'
            and entry not in extended['failed_pgo'] and extended['status'][entry] == 'verified',
            'P8 receipt did not verify nsieve at check size')
    report = extended['pgo_training'][entry]
    require(report['size'] == 'check', 'wrong P8 training size')
    version = extended['versions']['bender-aot-native-pgo']
    revision = re.fullmatch(r'bender \(repo build\) ([a-f0-9]{7,40}) \[bender-aot-native-pgo\]', version)
    require(revision is not None, 'P8 receipt is missing the tools revision')
    return verify(root / 'extended' / entry, report['steps'], source, bender, args,
                  expected, {receipt: sha(packet)}, report['run']['argv'], revision[1])


def verify(root, steps, source, bender, args, expected, tracked=None, run_argv=None, revision=None):
    """Validate identities and snapshot the exact published payload before use."""
    tracked = dict(tracked or {})

    def capture(path):
        data = read(path)
        tracked[path] = sha(data)
        return data

    require([step['phase'] for step in steps] ==
            ['build-1', 'observe-1', 'build-2', 'observe-2', 'build-3'],
            'P8 receipt lacks the two-observation/third-build sequence')
    final = steps[-1]
    exe = Path(final['argv'][-1])
    work = exe.parent
    require(work.parent == root and work.name.startswith('training-') and exe.name == 'app'
            and work.resolve() == work,
            'P8 installation is outside the nsieve entry')
    cache = work / 'cache'
    profile_dir = cache / 'bender/pgo'
    empty = work / 'empty.stdin'
    require(empty.resolve() == empty and empty.is_file() and empty.stat().st_size == 0,
            'P8 stdin is not the recorded empty file')
    tracked[empty] = sha(b'')
    source_digest = pgo.fnv64(capture(source))
    source_tag = pgo.fnv64(f'fnv64:{source_digest}'.encode())[-12:]
    path_tag = pgo.fnv64(b'path:' + os.fsencode(source))[-12:]
    # The VM's stdout provenance hash has a different offset from the
    # compiler's source-tag hash.
    stdout_hash = 1469598103934665603
    for byte in expected:
        stdout_hash = ((stdout_hash ^ byte) * 1099511628211) & ((1 << 64) - 1)
    workload = [str(exe), *args]
    if run_argv is not None:
        require(run_argv == workload, 'P8 timing used a different workload')
    build_argv = [str(bender), '--aot', str(source), '--native', '--no-jit', '-o', str(exe)]
    profiles = []
    for step in steps:
        phase = step['phase']
        is_build = phase.startswith('build-')
        log = work / f'{phase}.log'
        require(step['argv'] == (build_argv if is_build else workload)
                and step['cwd'] == str(root)
                and step['env']['XDG_CACHE_HOME'] == str(cache)
                and step['env']['BENDER_JIT'] == 'off'
                and step['env']['BENDER_NO_PROFILE'] == ('1' if is_build else None)
                and step['stdin'] == str(empty) and step['log'] == str(log),
                'P8 command does not describe the selected workload, cache, or phase')
        output = capture(log)
        if is_build:
            continue
        name = 'app.jdn' if phase == 'observe-1' else f'app.jdn.run-{source_tag}-0.jdn'
        profile = profile_dir / name
        record = profile.with_name(name + '.workload')
        require(step['profile'] == str(profile) and step['workload'] == str(record)
                and step['stdout_sha256'] == sha(output) and output == expected,
                'P8 observation evidence path or output differs')
        profiles.append(capture(profile))
        capture(record)
        observation = pgo.read_metadata(record)
        has_stdin = pgo.check_observation(observation, exe, source_tag, path_tag, args, output)
        require(not has_stdin and observation.get(':stdout-hash') == f'{stdout_hash:016x}',
                'nsieve observation does not bind the verified stdout and empty input')

    args_text = ' '.join(args)
    required = {
        'bender --aot: --pgo-auto merging 2 auto profiles over 1 workloads',
        f'bender --aot: --pgo-auto workload 0 runs=2 argv="{args_text}"',
        'bender --aot: --pgo-auto published 1 gateable workloads',
        f'bender --aot: pgo parity ok, installed {exe}',
    }
    build_log = work / 'build-3.log'
    require(required.issubset(capture(build_log).decode().splitlines()), 'P8 did not publish and install on build three')
    require(re.fullmatch(r'[a-f0-9]{64}', final['installed_sha256']) is not None,
            'P8 receipt is missing the installed executable digest')
    if exe.exists() or exe.is_symlink():
        require(sha(capture(exe)) == final['installed_sha256'], 'retained P8 executable digest changed')
    else:
        # Panel cleanup may remove generated C/executables after a completed run.
        tracked[exe] = None
    manifest = profile_dir / 'app.meta'
    require(final['verified_manifest'] == str(manifest), 'foreign P8 manifest')
    capture(manifest)
    meta = pgo.read_metadata(manifest)
    require(meta.get(':version') == 3 and meta.get(':schema') == 1
            and meta.get(':sources') == [[str(source), f'fnv64:{source_digest}']],
            'stale or foreign P8 manifest source identity')
    records = meta[':workloads']
    require(isinstance(records, list) and len(records) == 1, 'P8 manifest must contain exactly one workload')
    record = records[0]
    require(record.get(':args') == args_text and record.get(':has-stdin') is False
            and record.get(':stdin-bytes') is None, 'P8 manifest workload does not match nsieve')
    aggregate = Path(meta[':aggregate'])
    generation = aggregate.parent
    require(generation.parent == profile_dir and generation.name.startswith('app.rev-')
            and aggregate.name == 'aggregate.jdn'
            and record[':profile'] == str(generation / 'profile.jdn')
            and record[':oracle'] == str(generation / 'oracle.out'),
            'P8 publication points outside its generation')
    oracle = capture(generation / 'oracle.out')
    published = capture(aggregate)
    require(oracle == expected and capture(generation / 'profile.jdn') == published,
            'published P8 oracle or aggregate differs from the verified workload')
    return Evidence(source, args, oracle, tuple(profiles), published, meta[':stamp'], tracked, exe, revision)
