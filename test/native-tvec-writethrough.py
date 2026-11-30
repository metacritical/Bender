#!/usr/bin/env python3
"""AI-authored REGION differential and conditional-publication mutant gate."""
import os, pathlib, re, subprocess
root = pathlib.Path(os.environ['BENDER_AOT_TEST_ROOT']) / 'writethrough'
root.mkdir(parents=True, exist_ok=True)
def run(args, **kw):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, **kw).stdout
fixture = 'test/fixtures/native-tvec-writethrough.ben'
print(run(['./build/bender', 'test/native-tvec-writethrough-census.ben']).decode(), end='')
vm = run(['./build/bender', fixture])
env = dict(os.environ, BENDER_NATIVE_TVEC='1', BENDER_NATIVE_TVEC_REGION='1', BENDER_NATIVE_EXECUTORS='1')
out = root / 'paths'
subprocess.run(['./build/bender', '--aot', fixture, '--native', '--no-auto-pgo', '-o', str(out)], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
native = root / 'paths-native/native.c'
text = native.read_text()
pcs = sorted(set(map(int, re.findall(r'NRTV_F64_(\d+):;', text))))
assert pcs, 'no resident regions generated'
def check(extra, source=native, sanitize=False):
    exe = root / 'run'
    flags = ['-O1', '-g', '-ffp-contract=off']
    if sanitize: flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    run(['cc', *flags, '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_NATIVE_EXECUTORS', '-Isrc/include', '-Isrc/conf', *extra, str(out)+'.c', str(source), 'build/libbender.a', '-lm', '-ldl', '-lpthread', '-o', str(exe)])
    actual = run([str(exe)])
    actual = b'\n'.join(x for x in actual.splitlines() if not x.startswith((b'image-executor ', b'native_init: '))) + b'\n'
    return actual == vm
assert check([])
for pc in pcs:
    assert check(['-DBENDER_NATIVE_TVEC_REGION_DEOPT_PC='+str(pc)]), pc
print('every resident PC differential passed:', pcs)
# Runtime quantum is compiled into the amalgamation, not the generated unit.
for budget in (2, 3, 7):
    runtime = root / ('runtime'+str(budget)+'.o')
    run(['cc', '-O1', '-g', '-ffp-contract=off', '-DBENDER_NATIVE_EXECUTORS', '-DBENDER_QUANTUM_BUDGET='+str(budget), '-Isrc/include', '-Isrc/conf', '-c', 'build/c/bender.c', '-o', str(runtime)])
    # Direct linking overrides the normal archive runtime for this check.
    exe = root / ('quantum'+str(budget))
    for pc in [None, *pcs]:
        deopt = [] if pc is None else ['-DBENDER_NATIVE_TVEC_REGION_DEOPT_PC='+str(pc)]
        run(['cc', '-O1', '-ffp-contract=off', '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_NATIVE_EXECUTORS', '-Isrc/include', '-Isrc/conf', *deopt, str(out)+'.c', str(native), str(runtime), '-lm', '-ldl', '-lpthread', '-o', str(exe)])
        actual = run([str(exe)])
        actual = b'\n'.join(x for x in actual.splitlines() if not x.startswith((b'image-executor ', b'native_init: '))) + b'\n'
        assert actual == vm, (budget, pc)
print('quantum 2/3/7 differential passed')
assert check([], sanitize=True)
print('generated resident ASan/UBSan passed')
# Skip publication at the conditional load in overwrite (PC8); later PC10
# overwrites the same slot, so a latch-only repair cannot save PC9 deopt.
mutant = root / 'mutant.c'
parts = re.split(r'(NRTV_(?:F64|S32)_\d+:;)', text)
removed = 0
for i in range(1, len(parts), 2):
    if parts[i].endswith('_8:;'):
        parts[i+1], n = re.subn(r's\[3\] = bender_wrap_number\(nr3\);\n', '', parts[i+1])
        removed += n
assert removed >= 2, removed
mutant.write_text(''.join(parts))
assert not check(['-DBENDER_NATIVE_TVEC_REGION_DEOPT_PC=9'], source=mutant), 'conditional publication mutant survived'
print('conditional publication mutant caught by reviewer PC9')
