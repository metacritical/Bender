#!/usr/bin/env python3
"""AI-authored static-only near-candidate check; does not compile or run C."""
import hashlib
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
here = Path(__file__).resolve().parent
expected = 'f4b4cdbb51b5969f0e82158b0fdfe664690c67d16adfdf9e5cbf2efd3624138e'
frozen = (here / 'generated.c').read_bytes()
assert hashlib.sha256(frozen).hexdigest() == expected
with tempfile.TemporaryDirectory(prefix='stage0-shape-') as td:
    output = Path(td) / 'generated.c'
    subprocess.run([str(root / 'build/bender'), str(here / 'generate.ben'), str(output)], cwd=root, check=True)
    assert output.read_bytes() == frozen, 'generator output changed'
s = frozen.decode()
assert 'nx_970_words[] = {337,259,28}' in s
assert 'nx_970_mask[] = {0x0000000000000007}' in s
segment = s.split('L0:;', 1)[1].split('L1:;', 1)[0]
parts = ['Bender nxsc_ = s[0];', 'BenderArray *nxa_ = bender_unwrap_array(nxsc_);',
         'nxa_->count = nxn_;', 's[1] = nxsc_;', 'f->stacktop = f->stackstart;']
assert all(p in segment for p in parts)
assert [segment.index(p) for p in parts] == sorted(segment.index(p) for p in parts)
assert 'NX_BOUNDARY(1);' in s.split('L1:;', 1)[1].split('L2:;', 1)[0]
assert 'static const BenderNativeCode nx_970_code' in s
print('PASS: exact generated near-candidate and source shape; no C execution')
