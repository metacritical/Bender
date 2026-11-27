#!/usr/bin/env python3
"""AI-authored necessary-only inspection; NEVER an admission/qualification proof.

Checks an unstripped arm64 Mach-O for a unique helper, one scalar register
fdiv in its symbol body, and direct calls to it. This does not prove handler
reachability, prevent specialization, resolve indirect edges, validate boxing,
or bind a result to the library actually loaded at runtime.
"""
import argparse
import re
import subprocess
import sys


def fail(message):
    sys.exit('native-divide necessary check FAILED: ' + message)


def inspect(path):
    try:
        text = subprocess.check_output(['otool', '-tvV', path], text=True, stderr=subprocess.STDOUT)
    except (OSError, subprocess.CalledProcessError) as exc:
        fail(f'{path}: otool failed: {exc}')
    lines = text.splitlines()
    labels = [i for i, line in enumerate(lines) if re.fullmatch(r'_bender_numeric_divide_shared:', line)]
    if len(labels) != 1:
        fail(f'{path}: expected one visible helper, found {len(labels)}')
    start = labels[0] + 1
    end = next((i for i in range(start, len(lines)) if re.fullmatch(r'[^\s:]+:', lines[i])), len(lines))
    body = lines[start:end]
    ops = [line for line in body if re.search(r'\bfdiv\b', line)]
    if len(ops) != 1 or not re.search(r'\bfdiv\s+d\d+,\s*d\d+,\s*d\d+\s*$', ops[0]):
        fail(f'{path}: helper must contain exactly one binary64 register fdiv')
    if any(re.search(r'\b(fneg|fmul|frecpe|frecps)\b', line) for line in body):
        fail(f'{path}: unexpected helper negation/multiply/reciprocal')
    if re.search(r'_bender_numeric_divide_shared\.(?:cold|constprop|isra|llvm)', text):
        fail(f'{path}: possible helper clone')
    calls = [line for line in lines if re.search(r'\bbl\s+_bender_numeric_divide_shared\b', line)]
    for line in lines:
        if re.search(r'\bfdiv\b', line):
            # Only enforce on known generated executor symbols, not arbitrary
            # runtime arithmetic such as the VM's unrelated floor division.
            pos = lines.index(line)
            owner = next((lines[i][:-1] for i in range(pos - 1, -1, -1)
                          if re.fullmatch(r'[^\s:]+:', lines[i])), '')
            if re.fullmatch(r'_nx_\d+(?:\..*)?', owner):
                fail(f'{path}: {owner} contains direct fdiv; scope is conservative')
    if not calls:
        fail(f'{path}: no direct calls to helper were resolved')
    print(f'{path}: helper has one register fdiv; {len(calls)} direct calls; NECESSARY ONLY, NOT QUALIFIED')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('artifacts', nargs='+', help='unstripped final Mach-O images')
    args = parser.parse_args()
    for path in args.artifacts:
        inspect(path)
    fail('full linked-route and loaded-code binding verification is unimplemented; artifact not admitted')


if __name__ == '__main__':
    main()
