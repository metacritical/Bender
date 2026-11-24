#!/usr/bin/env python3
"""AI-authored isolated SBCL evidence capture; pass optional source paths."""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
DEFAULT = [*sorted((ROOT / 'bench/benchmarksgame/sbcl').glob('*.lisp')),
           ROOT / 'study/bench-study-sbcl.lisp', ROOT / 'study/bench-weighted-sbcl.lisp',
           ROOT / 'bench/ttfx-kernels/p1.lisp',
           *sorted((ROOT / 'bench/benchmarksgame/sbcl-best').glob('*.lisp'))]

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', default='docs/internals/sbcl-codegen-evidence')
    parser.add_argument('--sbcl', default=os.environ.get('SBCL', 'sbcl'))
    parser.add_argument('sources', nargs='*')
    args = parser.parse_args()
    sources = [Path(p).resolve() for p in args.sources] if args.sources else DEFAULT
    out = Path(args.out).resolve()
    stems = [p.stem for p in sources]
    # Distinguish sbcl-best variants without changing ordinary source-stem layout.
    names = [p.stem if stems.count(p.stem) == 1 else p.parent.name + '-' + p.stem for p in sources]
    if len(set(names)) != len(names):
        parser.error('source directory names and stems must uniquely identify sources')
    out.mkdir(parents=True, exist_ok=True)
    manifests = []
    for source, name in zip(sources, names):
        directory = out / name
        directory.mkdir(parents=True, exist_ok=True)
        print(f'Capturing {source}', flush=True)
        source_hash = digest(source)
        subprocess.run([args.sbcl, '--non-interactive', '--no-userinit', '--no-sysinit',
                        '--load', str(HERE / 'driver.lisp'), str(source), str(directory) + '/', '1'],
                       check=True, timeout=120, cwd=ROOT)
        if digest(source) != source_hash:
            raise RuntimeError(f'source changed while capturing: {source}; rerun capture')
        meta = {'functions': [], 'policy_seen': ['(OPTIMIZE (SPEED 3))']}
        for line in (directory / 'capture.tsv').read_text().splitlines():
            fields = line.split('\t')
            key = fields[0]
            if key == 'function':
                meta['functions'].append({'name': fields[1], 'disassembly': fields[2],
                                          'inline_declared': fields[3] == 'true', 'notes': 'notes.txt'})
            elif key == 'policy':
                meta['policy_seen'].append(fields[1])
            elif key in ('warnings_p', 'failure_p'):
                meta[key] = fields[1] == 'true'
            else:
                meta[key] = fields[1]
        meta.update(source=str(source), source_sha256=source_hash, fasl_sha256=digest(directory / 'compiled.fasl'),
                    timestamp=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                    notes='notes.txt', architecture=os.uname().machine)
        live = {f['disassembly'] for f in meta['functions']}
        for old in directory.glob('*.disasm.txt'):
            if old.name not in live:
                old.unlink()
        (directory / 'manifest.json').write_text(json.dumps(meta, indent=2) + '\n')
        (directory / 'capture.tsv').unlink()
        manifests.append(str(directory / 'manifest.json'))
    subprocess.run([sys.executable, str(HERE / 'classify.py'), '--out', str(out), *manifests], check=True)

if __name__ == '__main__':
    main()
