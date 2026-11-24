#!/usr/bin/env python3
"""AI-authored P1 runner. Every process output is checked before reporting."""
import argparse
import ctypes
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
import p1_oracle

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mode', required=True, choices=['bender-source', 'bender-aot', 'bender-native', 'sbcl'])
    ap.add_argument('--binary', help='existing executable; required for AOT modes')
    ap.add_argument('--iterations', type=int, default=10000)
    ap.add_argument('--warmups', type=int, default=1)
    ap.add_argument('--samples', type=int, default=3)
    args = ap.parse_args()
    if not (1 <= args.iterations <= 10000000 and args.warmups >= 0 and args.samples >= 1):
        ap.error('invalid counts')
    # FE_TONEAREST is zero on supported macOS/Linux platforms; reject unknown platforms.
    if sys.platform not in ('darwin', 'linux') or ctypes.CDLL(None).fegetround() != 0:
        raise SystemExit('unsupported platform or non-nearest rounding mode')
    if args.mode.startswith('bender') and (os.environ.get('BENDER_NO_PROFILE') != '1' or any(k in os.environ for k in ('BENDER_PROFILE', 'BENDER_PROFILE_OUT', 'BENDER_AUTO_PGO'))):
        raise SystemExit('Bender requires BENDER_NO_PROFILE=1 and no enabled profile or auto-PGO')
    if args.mode == 'sbcl':
        exe = args.binary or shutil.which('sbcl')
        cmd = [exe, '--noinform', '--no-userinit', '--no-sysinit', '--script', str(HERE / 'p1.lisp')]
    elif args.mode == 'bender-source':
        exe = args.binary or str(ROOT / 'build/bender')
        cmd = [exe, '-R', str(HERE / 'p1.ben')]
    else:
        if not args.binary:
            ap.error('AOT modes require --binary built from p1.ben')
        cmd = [args.binary]
        exe = args.binary
    if not exe:
        raise SystemExit('executable unavailable')
    expected = p1_oracle.grid_bytes()
    for sample in range(args.warmups + args.samples):
        start = time.perf_counter()
        result = subprocess.run(cmd + [str(args.iterations)], cwd=ROOT, env=os.environ.copy(),
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        wall = time.perf_counter() - start
        lines = result.stdout.splitlines()
        if len(lines) != 12 or not lines[2].startswith('seconds='):
            raise ValueError(f'unexpected output: {result.stdout!r} stderr={result.stderr!r}')
        probes = lines[:2]
        if args.mode == 'sbcl':
            if probes != ['3FF0000000000000'] * 2:
                raise ValueError('child rounding probe failed')
        elif any(struct.pack('>d', float.fromhex(x)) != bytes.fromhex('3ff0000000000000') for x in probes):
            raise ValueError('child rounding probe failed')
        lines = lines[2:]
        inner = float(lines[0][8:])
        if not 0 <= inner < float('inf'):
            raise ValueError('invalid inner timing')
        if args.mode == 'sbcl':
            if any(len(x) != 16 or any(c not in '0123456789ABCDEF' for c in x) for x in lines[1:]):
                raise ValueError('invalid result words')
            actual = bytes.fromhex(''.join(lines[1:]))
        else:
            actual = b''.join(struct.pack('>d', float.fromhex(x)) for x in lines[1:])
        if actual != expected:
            raise ValueError(f'oracle mismatch: {actual.hex()} != {expected.hex()}')
        print(f'{"warmup" if sample < args.warmups else "sample"} wall_s={wall:.9f} kernel_s={inner:.9f} validated=9')

if __name__ == '__main__':
    main()
