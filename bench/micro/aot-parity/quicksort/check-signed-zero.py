#!/usr/bin/env python3
"""AI-authored warm quicksort signed-zero fixture, not a timing benchmark."""
from collections import Counter
import os
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]/'extended'))
from qualification_runtime import build_image, check_output, regression_cli, run
from signed_zero_drivers import comparators, driver

CASES = {
    'signed-two': ['0','-0'],
    'signed-two-reversed': ['-0','0'],
    'finite-edges': '-3 4 0 -0 -0 1 -1 0 2 -2 -0'.split(),
    'equal-zero': '0 -0 -0 0 -0 0 0 -0'.split()*64,
    'zero-heavy': '-4 -0 0 7 0 -1 -0 1'.split()*625,
}


def reference(seq):
    # Lower-center Hoare reference compares numeric values, swapping lexemes.
    a = list(seq)

    def sort(lo, hi):
        while lo < hi:
            i, j = lo, hi
            pivot = int(a[(lo+hi)//2])
            while i <= j:
                while int(a[i]) < pivot:
                    i += 1
                while int(a[j]) > pivot:
                    j -= 1
                if i <= j:
                    a[i], a[j] = a[j], a[i]
                    i, j = i+1, j-1
            if lo < j:
                sort(lo, j)
            lo = i

    sort(0, len(a)-1)
    return a


def verify(checked, seq, want, label):
    check_output(checked, want, label)
    actual = checked.stdout.decode('ascii').splitlines()
    if Counter(actual) != Counter(seq) or list(map(int,actual)) != sorted(map(int,seq)):
        raise ValueError(f'{label}: signed multiset or numeric ordering differs')


def check(bender, native, work, env):
    check_ports = os.environ.get('QUICKSORT_PORTS','0')
    if check_ports not in ('0','1'):
        raise ValueError('QUICKSORT_PORTS must be 0 or 1')
    source = work/'quicksort.ben'
    app = work/'bender-sort'
    source.write_text(driver('ben'),encoding='utf-8')
    build_image(bender,source,app,work,env,native)
    arms = {'Bender VM':[bender,'--no-jit',source], 'Bender AOT':[app]}
    if check_ports == '1':
        arms.update(comparators(work,env))
    for name, seq in CASES.items():
        source = work/(name+'.txt')
        source.write_bytes(('\n'.join(seq)+'\n').encode('ascii'))
        sorted_tokens = reference(seq)
        if len(seq) == 2 and sorted_tokens != seq[::-1]:
            raise ValueError('mixed-sign equal-pair oracle no longer swaps ties')
        want = ('\n'.join(sorted_tokens)+'\n').encode('ascii')
        for arm, argv in arms.items():
            verify(run([*argv,source],work,env),seq,want,f'{name} {arm}')
    aot = 'native' if native else 'plain'
    print(f'Quicksort signed zero ({aot} AOT): {len(CASES)*len(arms)} exact vectors; arms: {", ".join(arms)}')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
