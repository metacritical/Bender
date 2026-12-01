#!/usr/bin/env python3
"""AI-authored read-only audit of the frozen local CLBG exactness index.

The index's source/command provenance is historical. This checks retained file
identity and completeness, not reruns, performance parity, or portability of
absolute artifact paths. Uses only the Python standard library.
"""

import argparse
import hashlib
import json
from pathlib import Path
import sys


INDEX_SHA256 = '2e71e238b17f65c3c15391a6954b325c1aecc918bfeae59a3d9dc693a804337e'
SUPPORT_SHA256 = 'e4cf828358ca87c008437ca3f254136b962b1b2c4589a5378c29493adb2552c0'
ARMS = {'vm', 'plain', 'native', 'sbcl', 'sbcl-best', 'c', 'rust'}
EXTRAS = {'tvec-bounds-off', 'tvec-bounds-on'}
SIZES = {
    'binary-trees': 21, 'fannkuch': 12, 'fasta': 25000000,
    'k-nucleotide': {'stdin_fasta_n': 25000000}, 'mandelbrot': 16000,
    'nbody': 50000000, 'regex-redux': {'stdin_fasta_n': 5000000},
    'revcomp': {'stdin_fasta_n': 25000000}, 'spectralnorm': 5500,
}
HASHES = {
    '25000000': '3fcf4f78104c8a65ef210fe1d469f4e473456c791225f2f1f9114f4986aa09fa',
    '5000000': '97197f5957a12f8a859ba7edff6d97994daa18afacd77db21fa68c6f2e447e38',
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(file):
    h = hashlib.sha256()
    with file.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()


def references(value):
    if isinstance(value, dict):
        if {'path', 'resolved', 'bytes', 'sha256'} <= value.keys():
            yield value
            return
        for item in value.values():
            yield from references(item)
    elif isinstance(value, list):
        for item in value:
            yield from references(item)


def matrix(index):
    require(index['exactness_only'] is True and not index['pending'], 'index is not a complete exactness audit')
    require(index['canonical_exact'] == index['canonical_required'] == 63, 'canonical row total changed')
    programs = index['workloads']
    require(set(programs) == set(SIZES), 'workload set changed')
    require(set(index['inputs_fasta']) == set(HASHES), 'downstream input set changed')
    for arg, sha in HASHES.items():
        pair = index['inputs_fasta'][arg]
        require(set(pair) == {'c', 'rust'} and all(row['sha256'] == sha for row in pair.values()), f'FASTA {arg} provenance changed')
    for name, size in SIZES.items():
        case = programs[name]
        require(case['workload'] == size, f'{name}: argument changed')
        required = ARMS | EXTRAS if name == 'nbody' else ARMS
        require(set(case['arms']) == required, f'{name}: wrong arm set')
        for arm, result in case['arms'].items():
            require(result['status'] == 'exact' and all(result['stdout'][k] == case['oracle'][k] for k in ('bytes', 'sha256')), f'{name}/{arm}: output does not match reference')
        if isinstance(size, dict):
            require(case['stdin'] == index['inputs_fasta'][str(size['stdin_fasta_n'])]['c'], f'{name}: stdin drift')
        if name == 'k-nucleotide':
            require(all(case['arms'][a]['sbcl_heap_mib'] == 4096 for a in ('sbcl', 'sbcl-best')), 'K-nucleotide heap settings differ')
            require('resource_failure' in case and 'matched_heap_evidence' in case, 'K-nucleotide prior failure or rerun evidence missing')


def load_pinned(path, sha):
    raw = path.read_bytes()
    require(hashlib.sha256(raw).hexdigest() == sha, f'manifest SHA-256 mismatch: {path}')
    return json.loads(raw)


def check_files(records):
    checked = {}
    for row in records:
        path = Path(row['path'])
        require(path.resolve(strict=True) == Path(row['resolved']), f'symlink target drift: {path}')
        require(path.is_file() and path.stat().st_size == row['bytes'], f'file size or type drift: {path}')
        if path not in checked:
            checked[path] = digest(path)
        require(checked[path] == row['sha256'], f'file hash drift: {path}')
    return len(checked)


def verify(index_path):
    index = load_pinned(index_path, INDEX_SHA256)
    matrix(index)
    return check_files(references(index))


def verify_support(path):
    support = load_pinned(path, SUPPORT_SHA256)
    require(support['schema'] == 1, 'unrecognized support inventory schema')
    files = check_files(references(support))
    vetoes = support['timing_vetoes']
    for row in vetoes:
        veto = load_pinned(Path(row['path']), row['sha256'])
        require(veto['status'].startswith('withheld by ') and veto['blocks'] == [],
                f'expected a preflight veto with no accepted blocks: {row["path"]}')
    return files, len(vetoes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('index', type=Path, help='path to the exact final-index.json recorded in the baseline ledger')
    parser.add_argument('--support', type=Path, help='also check the pinned support inventory and retained timing vetoes')
    args = parser.parse_args()
    try:
        support = verify_support(args.support) if args.support else None
        files = verify(args.index)
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f'parity evidence rejected: {error}', file=sys.stderr)
        return 1
    print(f'{files} retained files verified; 63/63 canonical exact rows; 2 optional N-body rows; no timing conclusion')
    if support:
        count, vetoes = support
        print(f'{count} support files verified; {vetoes} retained timing vetoes with zero blocks')
    return 0


if __name__ == '__main__':
    sys.exit(main())
