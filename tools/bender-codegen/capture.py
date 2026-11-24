#!/usr/bin/env python3
"""AI-authored, static and telemetry capture; all build outputs live in /private/tmp."""
import collections, datetime, hashlib, json, os, pathlib, shutil, subprocess, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / 'docs/internals/bender-codegen-evidence'
RUNTIME = pathlib.Path(os.environ['BENDER_CODEGEN_RUNTIME_ROOT']).resolve()
B = RUNTIME / 'build/bender'
CASES = {'binary-trees': ('10', 'binary-trees.10.out'), 'fannkuch': ('7', 'fannkuch.7.out'), 'fasta': ('1000', 'fasta.1000.out'), 'k-nucleotide': ('', 'knucleotide.1000.out'), 'mandelbrot': ('200', 'mandelbrot.200.out'), 'nbody': ('1000', 'nbody.1000.out'), 'regex-redux': ('', 'regexredux.1000.out'), 'revcomp': ('', 'revcomp.1000.out'), 'spectralnorm': ('100', 'spectralnorm.100.out')}
READERS = {'k-nucleotide', 'regex-redux', 'revcomp'}
def sha(p): return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def run(cmd, **kwargs): return subprocess.run([str(x) for x in cmd], cwd=ROOT, check=True, **kwargs)
def main():
    tmp = pathlib.Path(tempfile.mkdtemp(prefix='bender-codegen-', dir='/private/tmp'))
    head = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    cc = subprocess.check_output(['cc', '--version'], text=True).splitlines()[0]
    print('temporary root:', tmp, flush=True)
    for name, (arg, expected) in CASES.items():
        print(name, flush=True)
        dest = OUT / name; dest.mkdir(parents=True, exist_ok=True)
        src = pathlib.Path('bench/benchmarksgame') / (name + '.ben')
        plain, native = tmp / (name + '-plain'), tmp / (name + '-native-bin')
        commands = []
        def capture(label, cmd, env=None):
            commands.append({'label': label, 'argv': [str(x) for x in cmd], 'environment': env or {}})
            with open(dest / (label + '.txt'), 'wb') as o, open(dest / (label + '.stderr.txt'), 'wb') as e: run(cmd, stdout=o, stderr=e, env=dict(os.environ, BENDER_TOOLS=str(RUNTIME / 'tools'), **(env or {})))
        capture('disasm', [B, 'tools/bender-codegen/disasm.ben', src])
        capture('callgraph', [B, 'tools/callgraph.ben', src])
        capture('plain-build', [B, '--aot', src, '-o', plain])
        capture('native-build', [B, '--aot', src, '--native', '--no-auto-pgo', '-o', native], {'BENDER_NATIVE_EXECUTORS': '1'})
        native_dir = pathlib.Path(str(native) + '-native')
        for artifact in native_dir.iterdir():
            if artifact.is_file(): shutil.copy2(artifact, dest / artifact.name)
        profile = tmp / (name + '-profile.json')
        cmd = [native, '--work-profile', profile] + ([arg] if arg else [])
        stdin = ROOT / 'bench/benchmarksgame/expected/input.1000.fa' if name in READERS else None
        commands.append({'label': 'native-small', 'argv': [str(x) for x in cmd], 'stdin': str(stdin) if stdin else None, 'environment': {'BENDER_NO_PROFILE': '1'}})
        env = dict(os.environ, BENDER_NO_PROFILE='1')
        with open(stdin or os.devnull, 'rb') as i, open(tmp / (name + '.stdout'), 'wb') as o, open(dest / 'native-run.stderr.txt', 'wb') as e: run(cmd, stdin=i, stdout=o, stderr=e, env=env)
        expected_path = ROOT / 'bench/benchmarksgame/expected' / expected
        if sha(tmp / (name + '.stdout')) != sha(expected_path): raise RuntimeError(name + ': native output mismatch')
        shutil.copyfile(profile, dest / 'work-profile.json')
        if b'WITHOUT BENDER_NATIVE_EXECUTORS' in (dest / 'native-run.stderr.txt').read_bytes(): raise RuntimeError('runtime has inert telemetry')
        rows = []; current = None
        for line in (dest / 'disasm.txt').read_text().splitlines():
            if line.startswith('DEF\t'):
                parts = line.split('\t', 3); current = {'name': json.loads(parts[1]), 'source': json.loads(parts[2]), 'opcodes': {}}; rows.append(current)
            elif line.startswith('INS\t'):
                op = line.split('\t', 3)[2]; current['opcodes'][op] = current['opcodes'].get(op, 0) + 1
        (dest / 'census.json').write_text(json.dumps(rows, indent=2) + '\n')
        files = {p.name: sha(p) for p in sorted(dest.iterdir()) if p.is_file() and p.name != 'manifest.json'}
        manifest = {'authorship': 'AI-authored capture', 'git_head': head, 'cc_version': cc, 'captured_utc': datetime.datetime.now(datetime.timezone.utc).isoformat(), 'temporary_root': str(tmp), 'source': str(src), 'source_sha256': sha(ROOT / src), 'bender_sha256': sha(B), 'runtime_library_sha256': sha(RUNTIME / 'build/libbender.a'), 'runtime_root': str(RUNTIME), 'runtime_build_command': 'make -j4 NATIVE_EXECUTORS=1', 'aot_environment': {'BENDER_TOOLS': str(RUNTIME / 'tools')}, 'plain_binary_sha256': sha(plain), 'native_binary_sha256': sha(native), 'stdin_sha256': sha(stdin) if stdin else None, 'expected_sha256': sha(expected_path), 'stdout_sha256': sha(tmp / (name + '.stdout')), 'commands': commands, 'artifacts_sha256': files}
        (dest / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print('complete:', tmp, flush=True)
if __name__ == '__main__': main()
