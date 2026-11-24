#!/usr/bin/env python3
"""AI-authored source-only check; does not establish GC liveness."""
from pathlib import Path
import hashlib
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = Path(__file__).with_name('fixture.c')
text = source.read_text()
assert hashlib.sha256(source.read_bytes()).hexdigest() == 'f8e0e63405268e70205dfbf9c2bf54681c00c33c9f2eb3ada5ec69297830d573'
markers = ['Bender input = slots[0];', 'BenderArray *resident =',
           'slots[0] = nil;', 'published.pointer = resident;',
           'slots[1] = published;']
assert [text.index(m) for m in markers] == sorted(text.index(m) for m in markers)
with tempfile.TemporaryDirectory(prefix='stage0-pointer-') as td:
    subprocess.run(['cc', '-std=c99', '-O2', '-I', str(root / 'build'), '-c',
                    str(source), '-o', str(Path(td) / 'fixture.o')], check=True)
print('PASS: frozen source shape and compilation only; no execution or GC claim')
