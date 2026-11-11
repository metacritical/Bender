#!/usr/bin/env python3
"""AI-authored actual POSIX runner failure-propagation regression.

Use verified real generated inputs, with a dedicated copied fixture root. A
compiler wrapper creates an exit-37 off-mode executable. The fixture manifest
truthfully names that wrapper as its compiler; generated files/source hashes
are still verified by the ACTUAL unchanged runner. This is runner testing,
not native execution evidence. No production hook or source file is changed.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

source = Path(sys.argv[1]).resolve()
project = Path(__file__).resolve().parents[1]
subprocess.run([sys.executable, 'test/c0-fixture-source.py', 'verify', str(source)],
               cwd=project, check=True)
root = Path(tempfile.mkdtemp(prefix='runner-negative-', dir=source.parent))
for name in ('bootstrap', 'bender.c', 'runtime.o', 'bender', 'provenance.json'):
    shutil.copy2(source / name, root / name)
wrapper = root / 'compiler-wrapper'
wrapper.write_text('''#!/usr/bin/env python3
import pathlib, sys
root = pathlib.Path(__file__).resolve().parent
if sys.argv[1:] == ['--version']:
    print('AI-authored negative-test compiler wrapper; not a real compiler')
    sys.exit(0)
args = sys.argv[1:]
out = pathlib.Path(args[args.index('-o') + 1])
with (root / 'compile-modes.log').open('a') as log:
    log.write(out.name + '\\n')
if out.name != 'native-off':
    (root / 'unexpected-later-mode').write_text(out.name)
    sys.exit(91)
out.write_text('#!/bin/sh\\nprintf "intentional runner failure\\\\n"\\nexit 37\\n')
out.chmod(0o700)
''')
wrapper.chmod(0o700)
manifest = json.loads((root / 'provenance.json').read_text())
manifest['compiler'] = [str(wrapper)]
manifest['purpose'] = 'NEGATIVE RUNNER TEST ONLY: compiler wrapper creates failing executable'
(root / 'provenance.json').write_text(json.dumps(manifest, indent=2, sort_keys=True) + '\n')
env = dict(os.environ, C0_FIXTURE_SOURCE=str(root), CC=str(wrapper))
env['C0_TEST_CFLAGS'] = ' '.join(manifest['fixture_flags'])
with (root / 'runner.log').open('wb') as log:
    result = subprocess.run(['sh', 'test/suite-compile-escape-report-native.sh'],
                            cwd=project, env=env, stdout=log, stderr=log)
assert result.returncode == 37, (result.returncode, (root / 'runner.log').read_text())
assert (root / 'compile-modes.log').read_text().splitlines() == ['native-off']
assert not (root / 'unexpected-later-mode').exists()
assert not (root / 'native-on').exists()
assert not (root / 'native-on-provenance.json').exists()
assert 'intentional runner failure' in (root / 'native-off.log').read_text()
(root / 'negative-result.json').write_text(json.dumps({
    'actual_runner': 'test/suite-compile-escape-report-native.sh',
    'exit_status': result.returncode, 'later_mode_ran': False,
    'scope': 'Failure propagation only; no native correctness claim',
}, indent=2) + '\n')
print('C0 actual native runner propagated exit37; later mode not run:', root)
