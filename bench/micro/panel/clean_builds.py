"""AI-authored cleanup of generated C artifacts in a completed panel run."""
import argparse
from contextlib import contextmanager
import json
from pathlib import Path

import bender_modes


C_OUTPUT_SUFFIXES = {'.c', '.o', '.obj', '.a', '.so', '.dylib'}
BINARY_MAGIC = {bytes.fromhex(word) for word in (
    'feedface', 'cefaedfe', 'feedfacf', 'cffaedfe',  # Mach-O
    'cafebabe', 'bebafeca', 'cafebabf', 'bfbafeca',  # universal Mach-O
    '7f454c46',  # ELF
)}


class OutputBusy(Exception):
    pass


@contextmanager
def lock_output(out):
    try:
        import fcntl
    except ModuleNotFoundError:
        raise OutputBusy('benchmark output locking requires POSIX fcntl.flock') from None
    lock_path = Path(out) / '.panel.lock'
    if lock_path.is_symlink():
        raise OutputBusy(f'benchmark lock is a symlink: {lock_path}')
    with lock_path.open('a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise OutputBusy(f'benchmark output is in use: {out}') from None
        yield


def artifact_trees(out, suites):
    if 'eight-row' in suites:
        yield out / 'build' / 'bender'
        yield out / 'build' / 'c'
        yield out / 'build' / 'natalie'
    if 'apple-matrix' in suites:
        yield out / 'apple-matrix'
    if 'ruby-native' in suites:
        yield out / 'build' / 'ruby-native'
    for entry in suites.get('extended', {}).get('status', {}):
        parts = entry.split('/')
        if len(parts) != 2:
            continue
        benchmark, lang = parts
        kind = bender_modes.VARIANTS.get(lang, {}).get('kind', '')
        if benchmark not in ('', '.', '..') and (lang in ('c', 'natalie') or kind.startswith('aot')):
            yield out / 'extended' / benchmark / lang


def is_artifact(path):
    if path.suffix in C_OUTPUT_SUFFIXES:
        return True
    if not (path.stat().st_mode & 0o111) and 'DWARF' not in path.parts:
        return False
    with path.open('rb') as source:
        return source.read(4) in BINARY_MAGIC


def clean(out):
    """Return the removed paths relative to the panel output directory."""
    out = Path(out).resolve(strict=True)
    receipt = out / 'results.json'
    table = out / 'table.md'
    if (out / '.git').exists() or not all(
            p.is_file() and p.resolve() == p for p in (receipt, table)):
        raise ValueError(f'expected a completed benchmark output directory: {out}')

    removed = []
    with lock_output(out):
        data = json.loads(receipt.read_bytes())
        suites = data.get('suites') if isinstance(data, dict) else None
        if not isinstance(suites, dict) or not ({'eight-row', 'extended', 'ruby-native'} & suites.keys()):
            raise ValueError(f'not a micro panel receipt: {receipt}')
        candidates = [out / 'build' / 'spin']
        for tree in artifact_trees(out, suites):
            if tree.is_dir() and tree.resolve() == tree:
                candidates.extend(tree.rglob('*'))
        for path in sorted(set(candidates)):
            if path.is_file() and path.resolve() == path and is_artifact(path):
                path.unlink()
                removed.append(path.relative_to(out))
    return removed


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('out', help='completed panel directory from bench-all --out')
    args = ap.parse_args()
    try:
        removed = clean(args.out)
    except (OSError, OutputBusy, ValueError) as exc:
        ap.exit(1, f'{exc}\n')
    print(f'Removed {len(removed)} C build artifacts from {args.out}.')


if __name__ == '__main__':
    main()
