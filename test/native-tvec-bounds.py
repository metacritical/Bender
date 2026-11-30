#!/usr/bin/env python3
"""AI-authored focused bounds differential; full repository gates are external."""
import os, pathlib, re, subprocess
root = pathlib.Path(os.environ['BENDER_AOT_TEST_ROOT']) / 'bounds'
root.mkdir(parents=True, exist_ok=True)
bender = os.environ.get('BENDER_TEST_BINARY', './build/bender')
fixture = 'test/fixtures/native-tvec-bounds.ben'
def run(args, **kw):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **kw).stdout
vm = run([bender, fixture])
env = dict(os.environ, BENDER_NATIVE_EXECUTORS='1', BENDER_NATIVE_TVEC='1', BENDER_NATIVE_TVEC_REGION='1')
out = root / 'edge'
subprocess.run([bender, '--aot', fixture, '--native', '--no-auto-pgo', '-o', str(out)], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
native = root / 'edge-native/native.c'
runtime_source = os.environ.get('BENDER_TEST_RUNTIME_SOURCE', 'build/c/bender.c')
def check(runtime, extra=(), source=native, sanitize=False, timeslice='1'):
    exe = root / 'run'
    flags = ['-O1', '-g', '-ffp-contract=off']
    if sanitize: flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    run(['cc', *flags, '-DBENDER_AOT_NATIVE_INIT', '-DBENDER_NATIVE_EXECUTORS', '-Isrc/include', '-Isrc/conf', *extra, str(out)+'.c', str(source), str(runtime), '-lm', '-ldl', '-lpthread', '-o', str(exe)])
    p = subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=dict(env, BENDER_TIMESLICE=timeslice))
    assert p.returncode == 0, p.stderr
    assert re.search(rb'native_init: available [1-9][0-9]* frame executors', p.stderr), p.stderr
    actual = b'\n'.join(x for x in p.stdout.splitlines() if not x.startswith((b'image-executor ', b'native_init: '))) + b'\n'
    return actual == vm
for strips, hoist in [(0, 0), (1, 1)]:
    run([bender, 'tools/callgraph.ben', fixture, '--emit-native-lib', str(root / 'local')], env=dict(env, BENDER_NATIVE_TVEC_STRIPS=str(strips), BENDER_NATIVE_TVEC_REGION_BOUNDS=str(hoist)))
    text = (root / 'local/native.c').read_text()
    assert ('int nrh' in text) == bool(hoist)
    native.write_text(text)
    pcs = sorted(set(map(int, re.findall(r'NRTV_(?:F64|S32)_(\d+):;', text))))
    # Budget 0 is cooperative (BENDER_TIMESLICE=0, default runtime): no quantum
    # caps the strip, so n=4096 is exactly one strip and n=4097 spills into a
    # second one-iteration strip. Nonzero budgets shrink strips to a few rows.
    for budget in (2, 3, 7, 0):
        runtime = root / ('runtime'+str(budget)+'.o')
        define = ['-DBENDER_QUANTUM_BUDGET='+str(budget)] if budget else []
        run(['cc', '-O1', '-g', '-DBENDER_NATIVE_EXECUTORS', *define, '-Isrc/include', '-Isrc/conf', '-c', runtime_source, '-o', str(runtime)])
        slice = '1' if budget else '0'
        for pc in [None, *pcs]:
            assert check(runtime, [] if pc is None else ['-DBENDER_NATIVE_TVEC_REGION_DEOPT_PC='+str(pc)], timeslice=slice), (strips, hoist, budget, pc)
        assert check(runtime, sanitize=True, timeslice=slice), (strips, hoist, budget, 'asan')
    print('bounds differential/deopt/budgets/ASan/UBSan:', strips, hoist, pcs)
