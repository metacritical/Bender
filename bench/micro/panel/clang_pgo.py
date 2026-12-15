"""AI-authored offline Clang PGO experiment on the extended nsieve check case."""
import argparse
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
from types import SimpleNamespace

import clang_pgo_evidence as provenance
from clang_pgo_evidence import ProbeError, read, require, sha
from measure import SINGLE_THREAD_ENV
import pgo


REPO = Path(__file__).resolve().parents[3]
FIXTURE = Path('bench/micro/extended/nsieve/bender/nsieve.ben')
USE_DIAGNOSTICS = ['-Werror=unknown-warning-option', '-Werror=profile-instr-unprofiled',
                   '-Werror=profile-instr-out-of-date']


class Unsupported(Exception):
    pass


class Commands:
    def __init__(self, scratch, output, tools, receipt):
        self.scratch, self.output, self.receipt = scratch, output, receipt
        self.env = {
            'PATH': os.defpath, 'HOME': str(scratch), 'TMPDIR': str(scratch),
            **SINGLE_THREAD_ENV, 'XDG_CACHE_HOME': str(scratch / 'cache'), 'BENDER_TOOLS': str(tools),
            'BENDER_NO_PROFILE': '1', 'BENDER_JIT': 'off', 'BENDER_LANES': '0',
            'BENDER_ROOT_TURN_REUSE': '1',
        }
        self.empty = scratch / 'empty.stdin'
        self.empty.touch()

    def run(self, phase, argv, *, extra=None, check=True, text_stdout=True):
        argv = list(map(str, argv))
        extra = extra or {}
        start = time.monotonic()
        with self.empty.open('rb') as stdin:
            result = subprocess.run(argv, env={**self.env, **extra}, cwd=self.scratch,
                                    stdin=stdin, capture_output=True, timeout=90)
        elapsed = 1000 * (time.monotonic() - start)
        for kind in ('stdout', 'stderr'):
            if kind == 'stderr' or text_stdout:
                (self.output / f'{phase}.{kind}').write_bytes(getattr(result, kind))
        self.receipt['commands'].append({'phase': phase, 'argv': argv, 'cwd': str(self.scratch),
                                         'env_overrides': extra, 'bender_tools': self.env['BENDER_TOOLS'],
                                         'rc': result.returncode, 'wall_ms': elapsed})
        if check:
            require(result.returncode == 0, f'{phase} exited {result.returncode}; see {phase}.stderr')
        return result

    def output_is(self, phase, argv, expected, **kwargs):
        result = self.run(phase, argv, **kwargs)
        require(result.stdout == expected and not result.stderr, f'{phase} output differs from the oracle')


def discover(commands, name, override):
    if override:
        candidate = shutil.which(override)
    elif sys.platform == 'darwin':
        found = commands.run(f'find-{name}', ['/usr/bin/xcrun', '--find', name], check=False)
        candidate = found.stdout.decode().strip() if found.returncode == 0 else None
    else:
        candidate = shutil.which(name)
    return Path(candidate).resolve(strict=True) if candidate else None


def tool_pair(commands, clang, profdata):
    if not clang or not profdata:
        raise Unsupported('clang or llvm-profdata was not found')
    cc = commands.run('clang-version', [clang, '--version'], check=False)
    pd = commands.run('profdata-version', [profdata, '--version'], check=False)
    compiler = re.search(rb'(Apple )?clang version (\d+)', cc.stdout)
    profile = re.search(rb'(Apple )?LLVM version (\d+)', pd.stdout)
    if (cc.returncode or pd.returncode or not compiler or not profile
            or compiler.groups() != profile.groups() or clang.parent != profdata.parent):
        raise Unsupported('clang and llvm-profdata are not a matching sibling toolchain')


def qualification_workload(repo):
    manifest = json.loads((REPO / 'bench/micro/extended/manifest.json').read_bytes())
    entry = manifest['benchmarks']['nsieve']
    expected = read(REPO / 'bench/micro/extended' / entry['expected']['check'])
    source = repo / FIXTURE
    require(entry['cmp'] == 'exact' and entry['check'] == ['4']
            and read(source) == read(REPO / FIXTURE), 'nsieve check fixture changed or does not match this runner')
    return source, entry['check'], expected


def check_stamp(commands, bender, evidence):
    stamp = commands.run('bender-stamp', [bender, '--no-jit', '-e',
        '(print bender/version ":" (os/stat (dyn *executable* "") :size)) '
        '(print (os/arch) "-" (os/which)) (print ((linalg/ane-info false) :built))',
    ]).stdout.decode().splitlines()
    require(len(stamp) == 3 and evidence.stamp == {
        ':schema': 1, ':compiler': stamp[0], ':target': stamp[1],
    }, 'prebuilt Bender compiler/target stamp differs from P8')
    return stamp[2] == 'true'


def matching_tools(commands, repo, revision):
    """Use the recorded tools/headers even if the donor checkout moved on."""
    if not revision:
        return repo
    archive_data = commands.run('snapshot-p8-tools', ['git', '-C', repo, 'archive', '--format=tar',
        revision, 'tools', 'src/include',
    ], text_stdout=False).stdout
    tools_repo = commands.scratch / 'toolchain'
    tools_repo.mkdir()
    with tarfile.open(fileobj=io.BytesIO(archive_data), mode='r:') as archive:
        for member in archive:
            dest = tools_repo / member.name
            require(tools_repo in dest.resolve().parents and (member.isdir() or member.isfile()),
                    'unexpected path or link in the P8 tools archive')
            if member.isdir():
                dest.mkdir(parents=True, exist_ok=True)
            else:
                dest.parent.mkdir(parents=True, exist_ok=True)
                with archive.extractfile(member) as entry:
                    dest.write_bytes(entry.read())
    # The stock AOT driver locates its build relative to BENDER_TOOLS.
    (tools_repo / 'build').symlink_to(repo / 'build', target_is_directory=True)
    commands.env['BENDER_TOOLS'] = str(tools_repo / 'tools')
    commands.receipt['p8_tools_archive_sha256'] = sha(archive_data)
    return tools_repo


def consume_profiles(commands, repo, bender, evidence):
    inputs = []
    for index, data in enumerate(evidence.profiles, 1):
        path = commands.scratch / f'obs-{index}.jdn'
        path.write_bytes(data)
        inputs.append(f'home={path}')
    merged = commands.scratch / 'merged.jdn'
    commands.run('remerge-p8', [bender, '--no-jit', repo / 'tools/profile-merge.ben',
                               '--accumulate', '--out', merged, *inputs])
    require(read(merged) == evidence.published, 'published P8 profile differs from remerged observations')
    published = commands.scratch / 'published.jdn'
    published.write_bytes(evidence.published)
    return published


def generate(commands, repo, bender, source, profile):
    cold, trained = [commands.scratch / name for name in ('cold', 'trained')]
    cold.mkdir()
    trained.mkdir()
    commands.run('emit-cold', [bender, '--aot', source, '--native', '--no-auto-pgo', '--no-jit',
                                '-c', '-o', cold / 'app'])
    native = trained / 'app-native'
    native.mkdir()
    emission = commands.run('emit-trained-native', [bender, '--no-jit', repo / 'tools/callgraph.ben',
        source, '--profile', profile, '--emit-native-lib', native,
    ]).stdout.decode().splitlines()
    require(any(line.startswith('profile-seed nsieve ') for line in emission),
            'Bender callgraph did not admit a profile seed for nsieve')
    executors = read(native / 'native-executors.txt').decode().splitlines()
    matches = [line.split()[0] for line in executors if line.endswith(' nsieve')]
    require(len(matches) == 1 and matches[0].isdigit(), 'expected one generated nsieve executor')
    commands.run('emit-trained-image', [bender, '--no-jit', repo / 'tools/mkimage.ben',
        source, '--native', native / 'native-names.txt', '--no-jit', trained / 'app.c',
    ])
    return [(root / 'app.c', root / 'app-native/native.c') for root in (cold, trained)], f'nx_{matches[0]}'


def native_count(text, symbol):
    counts = re.findall(rf'^  (?:native\.c:)?{re.escape(symbol)}:\n'
                        r'(?:    [^\n]+\n)*?    Function count: (\d+)$', text, re.MULTILINE)
    require(len(counts) == 1 and int(counts[0]) > 0,
            f'LLVM profile has no unique positive count for generated executor {symbol}')
    return int(counts[0])


def ir_profile(text, symbol):
    function = re.search(rf'(^define [^\n]*@{re.escape(symbol)}\([^\n]*)\n([\s\S]*?)^}}',
                         text, re.MULTILINE)
    require(function is not None, f'generated IR is missing {symbol}')
    metadata = dict(re.findall(r'^!(\d+) = (!\{.*\})$', text, re.MULTILINE))
    header_refs = re.findall(r'!prof !(\d+)', function[1])
    branch_refs = re.findall(r'!prof !(\d+)', function[2])
    return {
        'entry': [metadata[ref] for ref in header_refs],
        'branches': sorted({metadata[ref] for ref in branch_refs if 'branch_weights' in metadata[ref]}),
    }


def qualified_tools(commands, clang, profdata):
    """Probe optional tool support before instrumenting generated AOT C."""
    root = commands.scratch
    source, exe, raw, indexed = [root / name for name in
                                  ('control.c', 'control', 'control.profraw', 'control.profdata')]
    source.write_text('int main(void) { return 0; }\n')
    try:
        commands.run('tool-control-instrument', [clang, '-fprofile-instr-generate', source, '-o', exe])
        commands.run('tool-control-run', [exe], extra={'LLVM_PROFILE_FILE': str(raw)})
        commands.run('tool-control-merge', [profdata, 'merge', raw, '-o', indexed])
        commands.run('tool-control-use', [clang, f'-fprofile-instr-use={indexed}',
                                           *USE_DIAGNOSTICS, source, '-o', exe])
    except ProbeError as exc:
        raise Unsupported(f'Clang instrumentation capability check failed: {exc}') from exc
    return indexed


def clang_trial(commands, clang, profdata, control, units, flags, link, symbol, evidence, candidate):
    base = [clang, *flags]
    root = commands.scratch
    instrumented = root / 'instrumented'
    inputs = {unit: sha(read(unit)) for unit in units}
    commands.run('build-instrumented', [*base, '-fprofile-instr-generate', *units, *link, '-o', instrumented])
    counts, raw_files = [], []
    for index in (1, 2):
        raw = root / f'observation-{index}.profraw'
        require(not raw.exists(), 'preexisting LLVM raw profile')
        commands.output_is(f'run-instrumented-{index}', [instrumented, *evidence.args], evidence.oracle,
                           extra={'LLVM_PROFILE_FILE': str(raw)})
        read(raw)
        raw_files.append(raw)
        text = commands.run(f'inspect-raw-{index}', [profdata, 'show', '--all-functions', '--counts', raw]).stdout
        counts.append(native_count(text.decode(), symbol))
    merged = root / 'workload.profdata'
    commands.run('merge-clang', [profdata, 'merge', '--failure-mode=any', *raw_files, '-o', merged])
    show = commands.run('inspect-merged', [profdata, 'show', '--all-functions', '--counts', merged]).stdout
    count = native_count(show.decode(), symbol)
    require(counts[0] == counts[1] and count == sum(counts), 'LLVM counts did not reproduce and merge')
    profile_hash = sha(read(merged))
    native = units[1]
    control_result = commands.run('reject-foreign-llvm-profile', [
        *base, f'-fprofile-instr-use={control}', *USE_DIAGNOSTICS, '-S', '-emit-llvm',
        native, '-o', root / 'foreign.ll',
    ], check=False)
    require(control_result.returncode != 0 and b'profile-instr-unprofiled' in control_result.stderr,
            'Clang did not reject an unrelated valid indexed profile')
    require(all(sha(read(unit)) == digest for unit, digest in inputs.items())
            and sha(read(merged)) == profile_hash, 'LLVM inputs changed after collection')
    use_flags = [f'-fprofile-instr-use={merged}', *USE_DIAGNOSTICS]
    # Inspect front-end metadata before LLVM can inline, clone or rewrite
    # the executor. The candidate below still uses normal -O3 optimization.
    profiles = {}
    for name, options in (('plain', []), ('use', use_flags)):
        ir = root / f'{name}.ll'
        commands.run(f'inspect-{name}-ir', [*base, *options, '-Xclang', '-disable-llvm-passes',
                                             '-S', '-emit-llvm', native, '-o', ir])
        profiles[name] = ir_profile(read(ir).decode(), symbol)
    (commands.output / 'native-ir-profile.json').write_text(json.dumps(profiles, indent=2) + '\n')
    require(not profiles['plain']['entry'] and
            (f'!{{!"function_entry_count", i64 {count}}}' in profiles['use']['entry']
             or set(profiles['use']['branches']) - set(profiles['plain']['branches'])),
            f'profile-use did not annotate generated executor {symbol}')
    require(all(sha(read(unit)) == digest for unit, digest in inputs.items())
            and sha(read(merged)) == profile_hash, 'LLVM inputs changed before the profile-use build')
    commands.run('build-clang-use', [*base, *use_flags, *units, *link, '-o', candidate])
    commands.output_is('run-clang-use', [candidate, *evidence.args], evidence.oracle)
    return {'symbol': symbol, 'raw_entry_counts': counts, 'merged_entry_count': count,
            'indexed_sha256': profile_hash, 'candidate_sha256': sha(read(candidate))}


def experiment(commands, repo, retained, clang_override, profdata_override):
    root = commands.scratch
    receipt = commands.receipt
    source, args, expected = qualification_workload(repo)
    bender, runtime = repo / 'build/bender', repo / 'build/libbender.a'
    require(os.access(bender, os.X_OK) and pgo.regular_file(runtime), 'matching prebuilt Bender and libbender.a required')
    if retained:
        evidence = provenance.from_panel(retained, source, bender, args, expected)
    else:
        work = root / 'fresh-p8'
        work.mkdir()
        start = time.monotonic()
        def retain(path):
            text = commands.output / 'fresh-p8' / path.relative_to(work)
            text.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, text)

        try:
            _, steps = pgo.train(SimpleNamespace(log=lambda line: print(line, file=sys.stderr)),
                bender=str(bender), source=source, out=work, executable='app', args=args,
                cwd=str(work), env={**dict.fromkeys(os.environ), **commands.env}, flags=['--native', '--no-jit'],
                verify=lambda stdout: stdout == expected, smoke=True)
        finally:
            receipt['fresh_p8_wall_ms'] = 1000 * (time.monotonic() - start)
            for log in work.glob('training-*/*.log'):
                retain(log)
        evidence = provenance.verify(work, steps, source, bender, args, expected)
        for path, digest in evidence.tracked_paths.items():
            if digest is not None and path != evidence.installed and work in path.parents and path.suffix != '.log':
                retain(path)
        receipt['fresh_p8_steps'] = steps

    receipt.update(p8_inputs={str(path): digest for path, digest in evidence.tracked_paths.items()},
                   p8_stamp=evidence.stamp, p8_revision=evidence.recorded_revision, workload=args,
                   oracle_sha256=sha(evidence.oracle),
                   published_profile_sha256=sha(evidence.published),
                   bender_sha256=sha(read(bender)), runtime_sha256=sha(read(runtime)))
    ane = check_stamp(commands, bender, evidence)
    tools_repo = matching_tools(commands, repo, evidence.recorded_revision)
    profile = consume_profiles(commands, tools_repo, bender, evidence)
    commands.output_is('run-vm-oracle', [bender, '--no-jit', source, *args], evidence.oracle)
    if evidence.installed.exists():
        commands.output_is('run-retained-p8', [evidence.installed, *args], evidence.oracle)
    (cold_units, trained_units), symbol = generate(commands, tools_repo, bender, source, profile)
    receipt['emitted_c_sha256'] = {str(unit): sha(read(unit)) for unit in (*cold_units, *trained_units)}
    clang = discover(commands, 'clang', clang_override)
    profdata = discover(commands, 'llvm-profdata', profdata_override)
    cc = discover(commands, 'clang', None) if clang_override or not clang else clang
    cc = cc or shutil.which('cc')
    require(cc is not None, 'cannot build the cold and Bender-trained references: no C compiler')
    flags = ['-O3', '-fwrapv', '-fno-math-errno', '-fno-trapping-math', '-ffp-contract=off',
             '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_AOT_TRAINED=1', '-DBENDER_NATIVE_TELEMETRY=0',
             f'-I{repo / "build"}', f'-I{tools_repo / "src/include"}']
    link = [runtime, '-lm', '-lpthread']
    if sys.platform == 'darwin':
        for framework in ('Metal', 'Foundation', 'MetalPerformanceShaders', 'MetalPerformanceShadersGraph'):
            link += ['-framework', framework]
        if ane:
            link += ['-framework', 'IOSurface']
    elif sys.platform == 'linux':
        link += ['-ldl']

    def references(compiler):
        cold, installed = root / 'cold-reference', root / 'installed-bender-pgo'
        for label, units, exe in (('cold', cold_units, cold), ('trained', trained_units, installed)):
            commands.run(f'build-{label}-reference', [compiler, *flags, *units, *link, '-o', exe])
            commands.output_is(f'run-{label}-reference', [exe, *args], evidence.oracle)
        return installed

    try:
        tool_pair(commands, clang, profdata)
    except Unsupported as exc:
        receipt['unsupported_reason'] = str(exc)
    installed = references(cc if 'unsupported_reason' in receipt else clang)
    before = (installed.stat(), sha(read(installed)))
    evidence.unchanged()
    control = None
    if 'unsupported_reason' not in receipt:
        try:
            control = qualified_tools(commands, clang, profdata)
        except Unsupported as exc:
            receipt['unsupported_reason'] = str(exc)
    if control is None:
        commands.output_is('run-fallback', [installed, *args], evidence.oracle)
        status, selection = 'unsupported', 'bender-pgo'
    else:
        receipt['clang_profile'] = clang_trial(commands, clang, profdata, control, trained_units,
                                             flags, link, symbol, evidence, root / 'clang-pgo')
        status, selection = 'verified', 'clang-pgo'
    after = (installed.stat(), sha(read(installed)))
    # The atime can change on read/execute. The installed inode and contents cannot.
    require((before[0].st_ino, before[0].st_mtime_ns, before[1]) ==
            (after[0].st_ino, after[0].st_mtime_ns, after[1]), 'installed Bender-trained reference was modified')
    evidence.unchanged()
    require(sha(read(bender)) == receipt['bender_sha256'] and sha(read(runtime)) == receipt['runtime_sha256'],
            'prebuilt Bender or runtime changed during the probe')
    receipt.update(status=status, selected=selection, installed_reference_sha256=after[1],
                   installed_reference_unchanged=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True, help='new directory for text receipts')
    parser.add_argument('--repo', type=Path, default=REPO, help='checkout with matching prebuilt Bender and tools')
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--p8', type=Path, help='retained extended P8 smoke output directory')
    mode.add_argument('--fresh-p8', action='store_true', help='make a private nsieve-only P8 training run')
    parser.add_argument('--clang', help='override Clang tool discovery')
    parser.add_argument('--profdata', help='override llvm-profdata tool discovery')
    args = parser.parse_args()
    out = args.out.resolve()
    retained = args.p8.resolve() if args.p8 else None
    if retained and retained in out.parents:
        parser.error('--out must be outside retained P8 evidence')
    out.mkdir(parents=True)
    receipt = {'authorship': 'AI-authored offline probe', 'status': 'failed', 'commands': []}
    try:
        with tempfile.TemporaryDirectory(prefix='clang-pgo-') as temp:
            scratch = Path(temp).resolve()
            repo = args.repo.resolve()
            commands = Commands(scratch, out, repo / 'tools', receipt)
            if sys.platform == 'darwin':
                sdk = commands.run('find-sdk', ['/usr/bin/xcrun', '--sdk', 'macosx', '--show-sdk-path'])
                commands.env['SDKROOT'] = sdk.stdout.decode().strip()
            receipt['environment'] = commands.env
            experiment(commands, repo, retained, args.clang, args.profdata)
    except (OSError, ValueError, TypeError, KeyError, AttributeError, IndexError, subprocess.TimeoutExpired,
            tarfile.TarError, pgo.TrainingError, ProbeError) as exc:
        receipt['error'] = str(exc)
        print(f'Clang PGO refused: {exc}', file=sys.stderr)
    finally:
        (out / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(f'Clang PGO: {receipt["status"]}; {out / "receipt.json"}')
    return int(receipt['status'] == 'failed')


if __name__ == '__main__':
    sys.exit(main())
