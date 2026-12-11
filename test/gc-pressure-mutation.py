#!/usr/bin/env python3
"""AI-authored negative gate: remove one independent hook per charge family."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
source = (root / 'build/c/bender.c').read_text()
hooks = [
    'BENDER_PRESSURE_CHARGE(charge);',
    'BENDER_PRESSURE_CATEGORY(capacity * sizeof(Bender), BENDER_PRESSURE_ARRAY);',
    'BENDER_PRESSURE_CATEGORY(sizeof(Bender) * capacity, BENDER_PRESSURE_FIBER);',
    'BENDER_PRESSURE_CATEGORY((size_t) count * sizeof(BenderKV), BENDER_PRESSURE_WRAP);',
    'BENDER_PRESSURE_CATEGORY(s, BENDER_PRESSURE_EXPLICIT);',
    'BENDER_PRESSURE_CHARGE(size + sizeof(BenderAbstractHead));',
]
with tempfile.TemporaryDirectory(prefix='bender-pressure-') as tmp:
    tmp = Path(tmp)
    for index, needle in enumerate(hooks):
        assert needle in source
        amalg = tmp / 'mutant.c'
        amalg.write_text(source.replace(needle, '((void)0);'))
        binary = tmp / 'mutant'
        cmd = shlex.split(os.environ.get('CC', 'cc')) + [
            '-O1', '-g', '-I' + str(root / 'build'), '-I' + str(root / 'src/core'),
            '-I' + str(root / 'src/include'), '-DBENDER_NATIVE_EXECUTORS',
            '-DBENDER_GC_PRESSURE_ORACLE=1', '-DPRESSURE_AMALGAMATION="' + str(amalg) + '"',
            str(root / 'test/c/test-gc-pressure.c'), '-lm', '-lpthread', '-o', str(binary)]
        subprocess.run(cmd, check=True)
        env = dict(os.environ, BENDER_LANES='0')
        result = subprocess.run([str(binary)], env=env, capture_output=True, text=True)
        assert result.returncode != 0, 'missing charge was not detected: ' + needle
        assert 'pressure_bytes == sum' in result.stderr, result.stderr
        print('pressure mutation caught family', index, flush=True)

    # Only suppress the slow-path charge for the finalizer's weak array.
    needle = 'bender_vm.next_collection += charge; BENDER_PRESSURE_CHARGE(charge);'
    start = source.index('BENDER_HOT BENDERGC_PRIVATE void *bender_gcalloc_slow_charge(')
    pos = source.index(needle, start)
    mutant = (source[:pos] + needle.replace('BENDER_PRESSURE_CHARGE(charge);',
              'if (type != BENDER_MEMORY_ARRAY_WEAK) BENDER_PRESSURE_CHARGE(charge);')
              + source[pos + len(needle):])
    amalg = tmp / 'finalizer-mutant.c'
    amalg.write_text(mutant)
    binary = tmp / 'finalizer-mutant'
    cmd = shlex.split(os.environ.get('CC', 'cc')) + [
        '-O1', '-g', '-I' + str(root / 'build'), '-I' + str(root / 'src/core'),
        '-I' + str(root / 'src/include'), '-DBENDER_NATIVE_EXECUTORS',
        '-DBENDER_GC_PRESSURE_ORACLE=1', '-DPRESSURE_AMALGAMATION="' + str(amalg) + '"',
        str(root / 'test/c/test-gc-pressure.c'), '-lm', '-lpthread', '-o', str(binary)]
    subprocess.run(cmd, check=True)
    result = subprocess.run([str(binary)], env=dict(os.environ, BENDER_LANES='0'),
                            capture_output=True, text=True)
    assert result.returncode != 0
    assert 'pressure_category[BENDER_PRESSURE_OBJECT] - object == sizeof(BenderArray)' in result.stderr, result.stderr
    print('pressure mutation caught finalizer object charge', flush=True)
