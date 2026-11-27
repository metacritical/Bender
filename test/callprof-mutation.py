#!/usr/bin/env python3
# AI-authored: rebuild each one-site omission in a disposable source tree.
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent
sites = {
    'vm_init': ('src/core/vm.c', 'BENDER_CALLPROF_INIT();'),
    'vm_load': ('src/core/state.c', 'BENDER_CALLPROF_NOTE(CALLPROF_VM_LOAD);'),
    'fork_child': ('src/core/os.c', 'BENDER_CALLPROF_NOTE(CALLPROF_FORK_CHILD);'),
    'threaded_call': ('src/core/ev.c', 'BENDER_CALLPROF_NOTE(CALLPROF_THREADED_CALL);'),
    'thread_worker': ('src/core/ev.c', 'BENDER_CALLPROF_NOTE(CALLPROF_THREAD_WORKER);'),
    'thread_pool': ('src/core/ev.c', 'BENDER_CALLPROF_NOTE(CALLPROF_THREAD_POOL);'),
    'timeout_thread': ('src/core/ev.c', 'BENDER_CALLPROF_NOTE(CALLPROF_TIMEOUT_THREAD);'),
    'lane_start': ('src/core/proc.c', 'BENDER_CALLPROF_NOTE(CALLPROF_LANE_START);'),
}
flags = '-O2 -g0 -DBENDER_CALLPROF -DBENDER_CALLPROF_TEST'
with tempfile.TemporaryDirectory(prefix='callprof-mutation-') as tmp:
    work = pathlib.Path(tmp)
    subprocess.run(f'git archive HEAD | tar -xf - -C "{work}"', cwd=root, shell=True, check=True)
    overlay = ['Makefile', 'meson.build', 'src/boot/boot.ben', 'src/core/callprof.c',
               'src/core/callprof.h', 'src/core/callprof_ident.c', 'src/core/callprof_ident.h', 'src/core/vm.c', 'src/core/state.c', 'src/core/os.c',
               'src/core/ev.c', 'src/core/proc.c', 'test/c/test-callprof-admission.c',
               'test/c/test-callprof-routes.c']
    for name in overlay:
        shutil.copyfile(root/name, work/name)
    def command(args, logfile):
        with open(logfile, 'w') as f:
            return subprocess.run(args, cwd=work, stdout=f, stderr=subprocess.STDOUT).returncode
    build = ['make', '-j4', 'BENDER_NO_AMALG=1', f'CFLAGS={flags}']
    tests = ['make', 'BENDER_NO_AMALG=1', f'CFLAGS={flags}', 'test-callprof-routes', 'test-callprof-runtime']
    if command(build, work/'build.log') or command(tests, work/'tests.log'):
        print('baseline build or test failed', file=sys.stderr)
        print((work/'tests.log').read_text()[-4000:] if (work/'tests.log').exists() else (work/'build.log').read_text()[-4000:], file=sys.stderr)
        sys.exit(2)
    results = []
    for name, (filename, needle) in sites.items():
        path = work/filename
        original = path.read_text()
        if original.count(needle) != 1:
            raise RuntimeError(f'{name}: expected one occurrence')
        try:
            path.write_text(original.replace(needle, '', 1))
            obj = work/('build/core/' + pathlib.Path(filename).stem + '.bin.o')
            obj.unlink(missing_ok=True)
            rc = command(tests, work/(name+'.log'))
            log = (work/(name+'.log')).read_text()
            killed = rc != 0 and ('Assertion failed' in log or 'FAILED route' in log)
            print(f'{name}: {"KILLED" if killed else "SURVIVED/BUILD ERROR"}', flush=True)
            results.append(killed)
        finally:
            path.write_text(original)
            obj.unlink(missing_ok=True)
    # Every explicit mask member must be observable, not merely compile.
    path = work/'src/core/callprof.h'
    original = path.read_text()
    for line in original.splitlines():
        if not line.startswith('    CALLPROF_') or (' | ' not in line and not line.endswith(')')):
            continue
        name = line.strip().split()[0].rstrip(')')
        try:
            path.write_text(original.replace('    ' + name + (' | ' + chr(92) + chr(10) if line.endswith(chr(92)) else ')'), '    0)' if line.endswith(')') else '', 1))
            rc = command(['make', 'test-callprof-admission'], work/'mask.log')
            log = (work/'mask.log').read_text()
            killed = rc != 0 and ('Assertion failed' in log or 'Assertion' in log)
            print(f'mask_{name}: {"KILLED" if killed else "SURVIVED/BUILD ERROR"}', flush=True)
            results.append(killed)
        finally:
            path.write_text(original)
    sys.exit(0 if all(results) else 1)
