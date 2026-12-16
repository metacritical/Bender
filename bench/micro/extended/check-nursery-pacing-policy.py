#!/usr/bin/env python3
"""AI-authored threshold-oracle replay: three policies, no runtime linked."""
import os
from pathlib import Path
import re
import runpy
import shlex
import subprocess
import sys
import tempfile

from qualification_runtime import ROOT, replace_once, run

HERE = Path(__file__).resolve().parent
PACING = runpy.run_path(str(HERE/'check-nursery-pacing.py'))
GATE = PACING['GATE']
FIXTURE = ROOT/'test/c/test-vm-gc-gate-policy.c'


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def variant(text, base, scale):
    base_value = PACING['STOCK_BASE'] if base else '#define BENDER_PLAIN_FIBER_MINOR_BASE ((size_t) 0)'
    text = replace_once(text,PACING['STOCK_BASE'],base_value)
    return replace_once(text,PACING['STOCK_SCALE'],f'#define BENDER_PLAIN_FIBER_MINOR_SCALE {scale}')


def evaluate(work, tag, base, scale, compiler, env):
    exe = work/tag
    argv = [*compiler,'-std=c11','-O2','-Wall','-Wextra','-Wpedantic','-Werror',
            f'-DGC_GATE_EXPECT_PLAIN_BASE_KIB={base}',f'-DGC_GATE_EXPECT_PLAIN_SCALE={scale}',
            '-I',work,'-I',ROOT/'src/core',FIXTURE,'-o',exe]
    built = run(argv,work,env)
    require(built.returncode == 0 and exe.is_file(),f'{tag}: policy fixture build failed: {built.stderr[-1500:]!r}')
    return run([exe],work,env)


def check(work, compiler, env):
    source = ROOT/GATE
    raw = source.read_bytes()
    text = raw.decode('utf-8')
    for name,base,scale in PACING['VARIANTS']:
        copy = work/name
        copy.mkdir()
        (copy/GATE.name).write_bytes(variant(text,base,scale).encode('utf-8'))
        result = evaluate(copy,'correct-expectation',base,scale,compiler,env)
        match = re.fullmatch(rb'GC gate policy: ([1-9][0-9]*) exact predicate and dispatch checks\n', result.stdout)
        require(result.returncode == 0 and not result.stderr and match is not None,
                f'{name}: policy expectations failed: {result.stderr[-800:]!r}')
        print(f'{name}: {match[1].decode("ascii")} policy checks')
        # Keep the source fixed, compile the independent fixture against each
        # other expectation, and require its own route mismatch (not a crash).
        for other,other_base,other_scale in PACING['VARIANTS']:
            if other == name:
                continue
            bad = evaluate(copy,'expect-'+other,other_base,other_scale,compiler,env)
            require(bad.returncode == 1 and not bad.stdout and b'want route ' in bad.stderr,
                    f'{name}: wrong expectation {other} was not refused by the route oracle')
    require(source.read_bytes() == raw,'checkout policy changed during fixture replay')
    print('Nursery pacing policy variants: 3 exact policies; 6 mismatched pairings refused; no workload timing')


def main():
    try:
        compiler = shlex.split(os.environ.get('HOSTCC','cc'))
        require(bool(compiler),'empty HOSTCC')
        with tempfile.TemporaryDirectory(prefix='bender-nursery-policy-') as tmp:
            check(Path(tmp).resolve(),compiler,{**os.environ,'LC_ALL':'C'})
    except (OSError,ValueError,subprocess.TimeoutExpired) as exc:
        sys.exit(f'Nursery pacing policy check failed: {exc}')


if __name__ == '__main__':
    main()
