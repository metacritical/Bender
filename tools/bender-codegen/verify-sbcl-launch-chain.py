#!/usr/bin/env python3
"""AI-authored read-only identity check for the current local SBCL launch chain.

Run before and after a future frozen panel. This does not retroactively attest
historical runs or identify every OS dependency (e.g. the dyld shared cache).
"""
import hashlib
import json
from pathlib import Path
import sys


CELLAR = Path('/opt/homebrew/Cellar/sbcl/2.6.11')
LAUNCHER = Path('/opt/homebrew/bin/sbcl')
FILES = {
    LAUNCHER: 'd075125686e98c1b105292eb186658840508de03314a512e1ab36ec3c46ec6b9',
    CELLAR/'libexec/bin/sbcl': 'fdbd410b9d3332c2a223eaff614030cb4f7d4bec227253687c2e4a62714eecac',
    CELLAR/'lib/sbcl/sbcl.core': 'fbf447b6e7f49fdf983650f964ea4a48cfbdbfbfbb1d07e7e3f04204e5526f4e',
    Path('/opt/homebrew/opt/zstd/lib/libzstd.1.dylib'): '881d3df22f418941f289dc289ddbb9f4b1799542e1862aa391b31d230d9f208c',
    Path('/bin/bash'): '16303dedab719ddb63efd9dd68092a0da37b397bfd4fcb856d5f1c86c5ee414b',
}


def verify(files, launcher=LAUNCHER, expected_launcher=CELLAR/'bin/sbcl'):
    if launcher.resolve(strict=True) != expected_launcher:
        raise ValueError(f'SBCL wrapper target changed: {launcher}')
    records = []
    for path, expected in files.items():
        resolved = path.resolve(strict=True)
        with path.open('rb') as f:
            got = hashlib.file_digest(f, 'sha256').hexdigest()
        if got != expected:
            raise ValueError(f'SBCL launch-chain SHA-256 mismatch: {path}')
        if path.resolve(strict=True) != resolved:
            raise ValueError(f'SBCL launch-chain path changed while hashing: {path}')
        records.append(dict(path=str(path), resolved=str(resolved), sha256=got))
    return records


def main():
    if len(sys.argv) != 1:
        print(f'usage: {sys.argv[0]}', file=sys.stderr)
        return 2
    try:
        records = verify(FILES)
    except (OSError, ValueError) as error:
        print(f'SBCL launch-chain evidence rejected: {error}', file=sys.stderr)
        return 1
    print(json.dumps(dict(authorship='AI-authored', scope='current local file identity only', files=records), indent=2))
    return 0


if __name__ == '__main__':
    sys.exit(main())
