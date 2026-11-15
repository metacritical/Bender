"""AI-authored layout gate for the hot text region (src/core/layout.h,
docs/internals/code-layout.md). Read-only: inspects the symbol table of a
linked binary, never runs it.

usage: layout-hot-text.py BINARY [BUILD_CFLAGS]

Checks that run_vm starts on a page boundary and, on Mach-O, that every
function marked BENDER_HOT in src/core/*.c that survives in the binary lives
in the __TEXT,__text_hot section. A build with -DBENDER_NO_HOT_TEXT, a target
other than Mach-O or ELF, or a binary without symbols is reported and
skipped, not failed.
"""
from pathlib import Path
import re
import subprocess
import sys

if not __debug__ or sys.flags.optimize:
    raise SystemExit('layout gate requires Python assertions; remove -O/PYTHONOPTIMIZE')

binary = sys.argv[1]
cflags = sys.argv[2] if len(sys.argv) > 2 else ''
if 'BENDER_NO_HOT_TEXT' in cflags:
    print('layout gate: skipped (BENDER_NO_HOT_TEXT build)')
    raise SystemExit(0)

core = Path(__file__).resolve().parent.parent / 'src' / 'core'
marked = set()
for path in sorted(core.glob('*.c')):
    for line in path.read_text().splitlines():
        if line.startswith('BENDER_HOT '):
            m = re.search(r'([A-Za-z_][A-Za-z0-9_]*)\s*\(', line)
            assert m, f'{path.name}: cannot parse hot definition: {line}'
            marked.add(m.group(1))
assert 'run_vm' in marked, 'run_vm must be marked BENDER_HOT'
# Removing a marker must fail, not shrink the checked set silently.
MIN_HOT = 35
assert len(marked) >= MIN_HOT, f'only {len(marked)} BENDER_HOT definitions (expected >= {MIN_HOT})'

# Pick the parser from the target binary's format, not the host platform.
with open(binary, 'rb') as fh:
    magic = fh.read(4)
MACHO = {b'\xcf\xfa\xed\xfe', b'\xce\xfa\xed\xfe', b'\xfe\xed\xfa\xcf', b'\xfe\xed\xfa\xce', b'\xca\xfe\xba\xbe'}

if magic in MACHO:
    out = subprocess.run(['nm', '-m', binary], capture_output=True, text=True, check=True).stdout
    where = {}
    for line in out.splitlines():
        m = re.match(r'([0-9a-f]+) \(([^)]*)\) .*?_([A-Za-z_][A-Za-z0-9_]*)((?:\.[A-Za-z0-9_.]+)?)$', line)
        if m:
            where.setdefault(m.group(3), (int(m.group(1), 16), m.group(2)))
    hot_section = '__TEXT,__text_hot'
elif magic == b'\x7fELF':
    out = subprocess.run(['nm', '--defined-only', binary], capture_output=True, text=True, check=True).stdout
    where = {}
    for line in out.splitlines():
        f = line.split()
        if len(f) == 3 and f[1] in 'tT':
            # LTO/IPA clones (run_vm.llvm.N, .constprop) map to their base name.
            where.setdefault(f[2].split('.')[0], (int(f[0], 16), None))
    hot_section = None
else:
    print(f'layout gate: skipped (binary format {magic!r} has no hot section)')
    raise SystemExit(0)

if 'run_vm' not in where:
    print('layout gate: skipped (no run_vm symbol; stripped binary?)')
    raise SystemExit(0)
addr = where['run_vm'][0]
assert addr % 4096 == 0, f'run_vm at {addr:#x} is not page-aligned'
found = sorted(n for n in marked if n in where)
if hot_section:
    stray = [n for n in found if where[n][1] != hot_section]
    assert not stray, f'BENDER_HOT functions outside {hot_section}: {stray}'
print(f'layout gate: ok (run_vm at {addr:#x}, {len(found)}/{len(marked)} hot functions checked)')
