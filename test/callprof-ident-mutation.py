#!/usr/bin/env python3
"""AI-authored negative control: fingerprint equality must be observable."""
import os
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent
src = (root / 'src/core/callprof_ident.c').read_text()
needle = ' && a->fingerprint == b->fingerprint'
assert src.count(needle) == 1
with tempfile.TemporaryDirectory() as tmp:
    mutated = pathlib.Path(tmp) / 'mutant.c'
    binary = pathlib.Path(tmp) / 'mutant'
    mutated.write_text(src.replace(needle, ''))
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-DBENDER_CALLPROF', '-UNDEBUG',
                    '-I' + str(root / 'src/core'), str(root / 'test/c/test-callprof-ident.c'),
                    str(mutated), '-o', str(binary)], check=True)
    result = subprocess.run([str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if result.returncode == 0:
        raise SystemExit('fingerprint mutant unexpectedly passed')
print('fingerprint comparison mutant rejected')
