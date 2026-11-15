"""AI-authored layout gate for the hot text region (src/core/layout.h,
docs/internals/code-layout.md). Read-only: inspects the symbol table of a
linked binary, never runs it.

usage: layout-hot-text.py BINARY [BUILD_CFLAGS]

Checks that run_vm starts at page offset BENDER_HOT_ENTRY_PHASE (the value
src/core/layout.h selects for the binary's target, or a
-DBENDER_HOT_ENTRY_PHASE=N override in BUILD_CFLAGS) and, on Mach-O, that every
function marked BENDER_HOT in src/core/*.c that survives in the binary lives
in the __TEXT,__text_hot section. On ELF, when readelf (or llvm-readelf) is
available, each such function must be in .text.hot (a relocatable object) or in
.text (a linked image, where the GNU default linker script folds .text.hot into
.text, so a .text.hot name is not preserved); placement in any other section,
e.g. .text.unlikely, fails. Without readelf the ELF section check is skipped
with a note. A build with -DBENDER_NO_HOT_TEXT, a target
other than Mach-O or ELF, or a binary without symbols is reported and
skipped, not failed.
"""
from pathlib import Path
import platform
import re
import shutil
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
    fh_head = fh.read(8)
magic = fh_head[:4]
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
    # AI-authored: section membership needs the section index of each
    # symbol, which nm does not print; ask readelf when the host has one.
    elf_sections = {}
    readelf = next((t for t in ('readelf', 'llvm-readelf') if shutil.which(t)), None)
    if readelf:
        secs = {}
        for line in subprocess.run([readelf, '-SW', binary], capture_output=True, text=True, check=True).stdout.splitlines():
            m = re.match(r'\s*\[\s*(\d+)\]\s+(\S+)', line)
            if m:
                secs[m.group(1)] = m.group(2)
        for line in subprocess.run([readelf, '-sW', binary], capture_output=True, text=True, check=True).stdout.splitlines():
            f = line.split()
            # Num: Value Size Type Bind Vis Ndx Name
            if len(f) >= 8 and f[3] == 'FUNC' and f[6] in secs:
                elf_sections.setdefault(f[7].split('.')[0].split('@')[0], secs[f[6]])
else:
    print(f'layout gate: skipped (binary format {magic!r} has no hot section)')
    raise SystemExit(0)

if 'run_vm' not in where:
    print('layout gate: skipped (no run_vm symbol; stripped binary?)')
    raise SystemExit(0)
# The entry phase the build must have: an explicit override, else the
# default layout.h picks for the target (the Apple arm64 tuned value, or 0).
m = re.search(r'-DBENDER_HOT_ENTRY_PHASE=(\d+)\b', cflags)
if m:
    phase = int(m.group(1))
else:
    header = (core / 'layout.h').read_text()
    m = re.search(r'#if defined\(__APPLE__\) && defined\(__aarch64__\)\n#define BENDER_HOT_ENTRY_PHASE (\d+)\b'
                  r'.*?\n#else\n#define BENDER_HOT_ENTRY_PHASE (\d+)\b', header, re.S)
    assert m, 'cannot find the BENDER_HOT_ENTRY_PHASE defaults in src/core/layout.h'
    if magic == b'\xca\xfe\xba\xbe':  # universal binary: nm reads the host slice
        arm64_macho = platform.machine() == 'arm64'
    else:  # thin Mach-O: cputype follows the magic, in the file's byte order
        order = 'little' if magic[0] in (0xcf, 0xce) else 'big'
        arm64_macho = magic in MACHO and int.from_bytes(fh_head[4:8], order) == 0x0100000C  # CPU_TYPE_ARM64
    phase = int(m.group(1) if arm64_macho else m.group(2))
addr = where['run_vm'][0]
assert addr % 4096 == phase, f'run_vm at {addr:#x} is at page offset {addr % 4096}, expected BENDER_HOT_ENTRY_PHASE {phase}'
found = sorted(n for n in marked if n in where)
if hot_section:
    stray = [n for n in found if where[n][1] != hot_section]
    assert not stray, f'BENDER_HOT functions outside {hot_section}: {stray}'
if magic == b'\x7fELF':
    if elf_sections:
        stray = sorted((n, elf_sections[n]) for n in found
                       if n in elf_sections and not (elf_sections[n] == '.text' or elf_sections[n].startswith('.text.hot')))
        assert not stray, f'BENDER_HOT functions outside .text/.text.hot: {stray}'
    else:
        print('layout gate: note: ELF section membership not checked (no readelf or no FUNC symbols)')
print(f'layout gate: ok (run_vm at {addr:#x}, page offset {phase}, {len(found)}/{len(marked)} hot functions checked)')
