#!/usr/bin/env python3
"""AI-authored canonical Game Mandelbrot PBM and strict-FP work checks."""
from pathlib import Path
import re
import sys

from game_pbm_reference import check_pbm, pbm_reference

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import ROOT, build_image, regression_cli, run
from game_correctness_ports import with_argument
from game_strict_fp import check_fp_output, compile_strict, compiler, enabled, source_fp_ports

# The checked-in stock Bender buffer capacity accepts these positive widths.
WIDTHS = (4,8,12,16,24,200,1600)
# Oracle census, not counters from any measured port.
KNOWN = {200:(15899,976575,10), 1600:(1016148,62479668,1052)}
POPCOUNT = tuple(bin(i).count('1') for i in range(256))


def oracle_result(app,n,work,env):
    z = run([app,str(n)],work,env,timeout=120)
    # For the bounded fixture, the oracle also executes a deliberately wrong
    # pre-update check and reports how many pixels that changes.
    lines = z.stderr.splitlines()
    m = re.fullmatch(rb'pixels (\d+) inside (\d+) updates (\d+) last-escape (\d+)',lines[0]) if lines else None
    if z.returncode or not m or len(lines) != (2 if n <= 200 else 1):
        raise ValueError(f'width {n}: invalid strict oracle receipt: {z.stderr[:400]!r}')
    pixels, inside, updates, final = map(int,m.groups())
    if pixels != n*n or not 0 <= inside <= pixels or not pixels <= updates <= 50*pixels or not 0 <= final <= pixels-inside:
        raise ValueError(f'width {n}: inconsistent oracle counts')
    if n <= 200 and lines[1] != f'precheck-pixel-diff {final}'.encode():
        raise ValueError(f'width {n}: pre-update negative control disagrees')
    if n in KNOWN and (inside,updates,final) != KNOWN[n]:
        raise ValueError(f'width {n}: pinned canonical oracle work differs')
    check_pbm(n,z.stdout,z.stdout,f'width {n} strict oracle')
    if sum(POPCOUNT[b] for b in z.stdout.split(b'\n',2)[2]) != inside:
        raise ValueError(f'width {n}: oracle population disagrees with PBM bits')
    return z.stdout


def check(bender,native,work,env):
    ports = enabled('MANDELBROT_PORTS')
    cc = compiler(env)
    oracle, strict = work/'oracle', work/'c-uncontracted'
    compile_strict(cc,ROOT/'test/c/game-mandelbrot-oracle.c',oracle,work,env)
    compile_strict(cc,HERE/'ports/c/mandelbrot.c',strict,work,env)
    source, image = HERE/'mandelbrot.ben', work/'mandelbrot.img'
    build_image(bender,source,image,work,env,native)
    arms = {'VM':[bender,'--no-jit',source], 'AOT':[image], 'C uncontracted':[strict]}
    if ports:
        arms.update(source_fp_ports('mandelbrot',work,env))
    for n in WIDTHS:
        expected = oracle_result(oracle,n,work,env)
        if n <= 200:
            check_pbm(n,expected,pbm_reference(n),f'width {n}: C versus independent Python reference')
        if n in KNOWN:
            name = 'mandelbrot.200.out' if n == 200 else 'perf/mandelbrot.1600.out'
            check_pbm(n,expected,(HERE/'expected'/name).read_bytes(),f'width {n}: canonical PBM reference')
        for arm, argv in arms.items():
            z = run(with_argument(arm,argv,n),work,env,timeout=180)
            check_fp_output(z,expected,n,arm,native)
    print(f'Game Mandelbrot: {len(WIDTHS)*len(arms)} exact PBMs; 10 and 1,052 final-update escapes in canonical strict oracle')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
