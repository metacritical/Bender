#!/usr/bin/env python3
"""AI-authored emitter-only census. Never builds or executes benchmark programs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import tarfile
import io


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, env, directory):
    (directory / 'command.json').write_text(json.dumps({'argv': command, 'env_overrides': env}, indent=2) + '\n')
    effective = dict(os.environ)
    for key in list(effective):
        if key.startswith('BENDER_'):
            del effective[key]
    effective.update(env)
    with (directory / 'stdout.txt').open('wb') as out, (directory / 'stderr.txt').open('wb') as err:
        proc = subprocess.Popen(command, env=effective, stdout=out, stderr=err, start_new_session=True)
        timeout = False
        try:
            proc.wait(timeout=60)
        except subprocess.TimeoutExpired:
            timeout = True
            os.killpg(proc.pid, signal.SIGKILL)
            proc.wait()
    return {'returncode': proc.returncode, 'timeout': timeout}


def census(directory):
    def lines(name):
        p = directory / name
        return p.read_text().splitlines() if p.exists() else None
    tiers = lines('native-names.txt')
    executors = lines('native-executors.txt')
    code = (directory / 'native.c').read_text() if (directory / 'native.c').exists() else ''
    # Each executor definition has one signature; do not count #ifdef macro mentions.
    starts = list(re.finditer(r'(?m)^static BenderNativeStep nx_(\d+)\s*\([^;\n]*\)\s*\{', code))
    weighted, sums = [], []
    for i, match in enumerate(starts):
        body = code[match.end():starts[i + 1].start() if i + 1 < len(starts) else len(code)]
        if re.search(r'^\s*BENDER_NATIVE_NUMERIC_LOOP_HOOK\(2\);', body, re.M):
            weighted.append(match.group(1))
        if 'nxsum_ += nxi_; NX_RETIRE(4);' in body:
            sums.append(match.group(1))
    logs = '\n'.join((directory / n).read_text() for n in ('stdout.txt', 'stderr.txt'))
    names = [s for s in (tiers or []) if s and not s.startswith('!')]
    return {'tier_a_count': len(names), 'tier_a_names': names, 'tier_a_manifest_present': tiers is not None,
            'executor_count': len(executors or []), 'executor_names': executors, 'executor_manifest_present': executors is not None,
            'executor_definition_ids': [m.group(1) for m in starts],
            'weighted_definition_ids': weighted, 'weighted_count': len(weighted),
            'sum_definition_ids': sums, 'sum_count': len(sums),
            'weighted_hook_call_occurrences': len(re.findall(r'^\s*BENDER_NATIVE_NUMERIC_LOOP_HOOK\(2\);', code, re.M)),
            'skip_reason_lines': [s for s in logs.splitlines() if re.search(r'skip|refus|uncompiled|error', s, re.I)],
            'generated_sha256': {str(p.relative_to(directory)): digest(p) for p in directory.rglob('*') if p.is_file()}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', required=True, type=Path)
    parser.add_argument('--source', action='append', help='Override default sources; repeatable')
    args = parser.parse_args()
    repo = Path(__file__).resolve().parent.parent
    root = args.root.resolve()
    root.mkdir(parents=True, exist_ok=True)
    archive_root = root / 'baseline'
    archive_root.mkdir(exist_ok=False)
    archive = subprocess.check_output(['git', 'archive', '74c7ed76', 'tools'], cwd=repo)
    (root / 'baseline-tools.tar').write_bytes(archive)
    with tarfile.open(fileobj=io.BytesIO(archive)) as tf:
        # Only tracked tools from the fixed local revision; validate paths on older Python.
        for member in tf.getmembers():
            target = (archive_root / member.name).resolve()
            if archive_root not in target.parents or member.issym() or member.islnk():
                raise ValueError('unsafe archive member: ' + member.name)
        tf.extractall(archive_root)
    sources = args.source or ['bench/benchmarksgame/' + n + '.ben' for n in ['spectralnorm', 'nbody', 'mandelbrot', 'binary-trees', 'fannkuch']] + ['test/fixtures/native-weighted-loop.ben']
    binary = repo / 'build/bender'
    summary = {'authorship': 'AI-authored census, user-directed', 'mode': 'same-current-binary tools-only emission; no benchmark execution or PGO',
               'baseline_revision': subprocess.check_output(['git', 'rev-parse', '74c7ed76'], cwd=repo, text=True).strip(),
               'current_revision': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=repo, text=True).strip(),
               'binary': str(binary), 'binary_sha256': digest(binary), 'runs': []}
    for label, tools, switch in [('baseline', archive_root / 'tools', '0'), ('current', repo / 'tools', '1')]:
        for index, source in enumerate(sources):
            source = (repo / source).resolve()
            directory = root / label / (str(index) + '-' + source.stem)
            directory.mkdir(parents=True)
            env = {'BENDER_CODEGEN_TYPED_NUM': '0', 'BENDER_NATIVE_EXECUTORS': '1', 'BENDER_NATIVE_NUMERIC_LOOP': switch, 'BENDER_NO_PROFILE': '1'}
            command = [str(binary), str(tools / 'callgraph.ben'), str(source), '--emit-native-lib', str(directory)]
            status = run(command, env, directory)
            result = {'variant': label, 'source': str(source), 'source_sha256': digest(source), 'directory': str(directory), **status, **census(directory)}
            (directory / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
            summary['runs'].append(result)
    (root / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps(summary, indent=2))


if __name__ == '__main__':
    main()
