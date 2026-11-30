#!/usr/bin/env python3
"""AI-authored focused division qualification differential and mutation gate."""
import os, pathlib, re, subprocess
root = pathlib.Path(os.environ['BENDER_AOT_TEST_ROOT']) / 'division'
root.mkdir(parents=True, exist_ok=True)
def run(args, **kw):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **kw).stdout
fixture = 'test/fixtures/native-tvec-division.ben'
vm = run(['./build/bender', fixture])
env = dict(os.environ, BENDER_NATIVE_TVEC='1', BENDER_NATIVE_TVEC_REGION='1', BENDER_NATIVE_TVEC_REGION_DIV='1', BENDER_NATIVE_DIVIDE='1', BENDER_NATIVE_EXECUTORS='1')
out = root / 'edge'
subprocess.run(['./build/bender', '--aot', fixture, '--native', '--no-auto-pgo', '-o', str(out)], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
native = root / 'edge-native/native.c'
# Use the worktree generator explicitly (the installed AOT tool may be older).
def generate(strips):
    run(['./build/bender', 'tools/callgraph.ben', fixture, '--emit-native-lib', str(root / 'local')], env=dict(env, BENDER_NATIVE_TVEC_STRIPS=str(strips)))
    text = (root / 'local/native.c').read_text()
    assert 'NRTV_F64_' in text and 'NRTV_S32_' not in text
    # A generated-source mutant that admits this region for s32 must fail the
    # structural admission oracle even if this fixture uses f64 at runtime.
    admitted_s32 = text.replace('NRTV_F64_', 'NRTV_S32_')
    assert 'NRTV_S32_' in admitted_s32
    try:
        assert 'NRTV_F64_' in admitted_s32 and 'NRTV_S32_' not in admitted_s32
    except AssertionError:
        pass
    else:
        raise AssertionError('s32 admission mutant survived')
    assert 'bender_unwrap_number(bender_numeric_divide_shared(nr' in text
    native.write_text(text)
    return text

base_runtime = root / 'shared.o'
run(['cc', '-O1', '-g', '-ffp-contract=off', '-DBENDER_NATIVE_EXECUTORS', '-DBENDER_NATIVE_DIVIDE_SHARED=1', '-Isrc/include', '-Isrc/conf', '-c', 'build/c/bender.c', '-o', str(base_runtime)])
def check(extra=(), source=native, runtime=base_runtime, sanitize=False):
    exe = root / 'run'
    flags = ['-O1', '-g', '-ffp-contract=off']
    if sanitize: flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    run(['cc', *flags, '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_NATIVE_EXECUTORS', '-DBENDER_NATIVE_DIVIDE_SHARED=1', '-Isrc/include', '-Isrc/conf', *extra, str(out)+'.c', str(source), str(runtime), '-lm', '-ldl', '-lpthread', '-o', str(exe)])
    p = subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=dict(env, BENDER_TIMESLICE='1'))
    assert p.returncode == 0, p.stderr
    assert re.search(rb'native_init: available [1-9][0-9]* frame executors', p.stderr), p.stderr
    actual = b'\n'.join(x for x in p.stdout.splitlines() if not x.startswith((b'image-executor ', b'native_init: '))) + b'\n'
    return actual == vm
for strips in (0, 1):
    text = generate(strips)
    pcs = sorted(set(map(int, re.findall(r'NRTV_F64_(\d+):;', text))))
    assert check()
    for budget in (2, 3, 7):
        runtime = root / ('runtime'+str(budget)+'.o')
        run(['cc', '-O1', '-g', '-ffp-contract=off', '-DBENDER_NATIVE_EXECUTORS', '-DBENDER_NATIVE_DIVIDE_SHARED=1', '-DBENDER_QUANTUM_BUDGET='+str(budget), '-Isrc/include', '-Isrc/conf', '-c', 'build/c/bender.c', '-o', str(runtime)])
        for pc in [None, *pcs]:
            assert check([] if pc is None else ['-DBENDER_NATIVE_TVEC_REGION_DEOPT_PC='+str(pc)], runtime=runtime), (strips, budget, pc)
    assert check(sanitize=True)
    nan_mutant = root / 'nan-bits.c'
    nan_text, nan_count = re.subn(r'(nr\d+) = bender_unwrap_number\(bender_numeric_divide_shared\(([^;]+)\)\);', r'\1 = bender_unwrap_number(bender_numeric_divide_shared(\2)); if (isnan(\1)) { uint64_t bits; memcpy(&bits, &\1, 8); bits ^= UINT64_C(0x8000000000000000); memcpy(&\1, &bits, 8); }', text)
    assert nan_count
    nan_mutant.write_text(nan_text)
    assert not check(source=nan_mutant), 'NaN-bit mutant survived'
    mutant = root / 'reciprocal.c'
    changed, count = re.subn(r'bender_unwrap_number\(bender_numeric_divide_shared\((nr\d+), (nr\d+|3)\)\)', r'\1 * (1.0 / \2)', text)
    assert count
    mutant.write_text(changed)
    assert not check(source=mutant), 'reciprocal mutant survived'
    print('division differential/deopt/budgets/ASan/UBSan and reciprocal mutant:', strips, pcs)
