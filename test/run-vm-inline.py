"""AI-authored inlining guard for run_vm (src/core/vm.c, docs/internals/code-layout.md).
Read-only: disassembles run_vm from a linked binary or object, never runs it.

usage: run-vm-inline.py BINARY [BUILD_CFLAGS [CC]]

Fails when run_vm contains a call to a symbol listed in
test/run-vm-inline-must-inline.txt (fnmatch patterns). Always prints run_vm's
size and its number of out-of-line calls as an informational line. Skipped
(exit 0, with a reason) for non-clang compilers, -O0 builds, targets whose
objdump cannot disassemble a symbol (e.g. MSVC/Windows), and stripped binaries.
"""
from fnmatch import fnmatchcase
from pathlib import Path
import re
import shutil
import subprocess
import sys

if not __debug__ or sys.flags.optimize:
    raise SystemExit('run_vm inline gate requires Python assertions; remove -O/PYTHONOPTIMIZE')


def skip(why):
    print(f'run_vm inline gate: skipped ({why})')
    raise SystemExit(0)


binary = sys.argv[1]
cflags = sys.argv[2] if len(sys.argv) > 2 else ''
cc = sys.argv[3] if len(sys.argv) > 3 else 'cc'
if re.search(r'(^|\s)-O0(\s|$)', cflags):
    skip('-O0 build')
if '-fno-inline' in cflags:
    skip('inlining disabled by flags')
if not shutil.which(cc.split()[0]):
    skip(f'compiler {cc!r} not found')
try:
    version = subprocess.run(cc.split() + ['--version'], capture_output=True, text=True).stdout
except OSError:
    version = ''
if 'clang' not in version.lower():
    skip('inlining expectation is clang-specific; compiler is not clang')

patterns = [l.strip() for l in (Path(__file__).resolve().parent / 'run-vm-inline-must-inline.txt').read_text().splitlines()
            if l.strip() and not l.lstrip().startswith('#')]
assert patterns, 'empty must-inline list'

tool = next((t for t in ('llvm-objdump', 'objdump') if shutil.which(t)), None)
if not tool:
    skip('no objdump')
text = None
for sym in ('_run_vm', 'run_vm'):
    for flag in (f'--disassemble-symbols={sym}', f'--disassemble={sym}'):
        r = subprocess.run([tool, '-d', '-r', flag, binary], capture_output=True, text=True)
        if r.returncode == 0 and re.search(r'^\s*[0-9a-f]+:\s', r.stdout, re.M):
            text = r.stdout
            break
    if text:
        break
if text is None:
    skip('objdump cannot disassemble run_vm (stripped binary or unsupported target)')

CALL = re.compile(r'^\s*[0-9a-f]+:\s+(?:[0-9a-f]{2,8}\s+)+\s*(?:bl|call|callq|jal|jalr)\s')
RELOC = re.compile(r'^\s+[0-9a-f]+:\s+\S*(?:RELOC|R_)\S*\s+(\S+)')
INSN = re.compile(r'^\s*([0-9a-f]+):\s+(?:[0-9a-f]{2,8}\s+)+')


def base(name):
    name = re.sub(r'[+-](?:0x)?[0-9a-f]+$', '', name)  # reloc addend
    name = name.split('.')[0]                          # .llvm.N / .constprop / .cold
    return name[1:] if name.startswith('_') else name


calls, insns, first, last = [], 0, None, None
lines = text.splitlines()
for i, line in enumerate(lines):
    m = INSN.match(line)
    if m:
        insns += 1
        addr = int(m.group(1), 16)
        first = addr if first is None else first
        last = addr
    if CALL.match(line):
        target = None
        if i + 1 < len(lines):
            r = RELOC.match(lines[i + 1])
            if r:
                target = r.group(1)
        if target is None:
            t = re.search(r'<([^>]+)>', line)
            target = t.group(1) if t else '?'
        calls.append(base(target))
assert insns > 100, f'run_vm disassembly has only {insns} instructions; parse failure?'

bad = sorted({c for c in calls if any(fnmatchcase(c, p) for p in patterns)})
size = (last - first) if first is not None else 0
print(f'run_vm inline gate: run_vm ~{size} bytes, {insns} instructions, {len(calls)} out-of-line calls ({len(set(calls))} distinct)')
if bad:
    counts = {b: calls.count(b) for b in bad}
    print(f'run_vm inline gate: FAIL: run_vm calls helpers that must be inlined: {counts}', file=sys.stderr)
    print('  (see test/run-vm-inline-must-inline.txt; a recent allocator/vm.c edit likely stopped clang inlining them)', file=sys.stderr)
    raise SystemExit(1)
print(f'run_vm inline gate: ok ({len(patterns)} must-inline patterns, none called)')
