#!/usr/bin/env python3
"""AI-authored Game nbody exact energies and independent AoS pair reference."""
import math
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import ROOT, build_image, regression_cli, run
from game_correctness_ports import with_argument
from game_strict_fp import check_fp_output, compile_strict, compiler, enabled, source_fp_ports

SIZES = (0,1,2,3,7,31,1000,1024,65537)
FULL = 5000000
HEX = rb'(-?0x[0-9a-f]+(?:\.[0-9a-f]+)?p[+-][0-9]+)'


def oracle_result(app,n,work,env):
    z = run([app,str(n)],work,env,timeout=90)
    receipt = re.fullmatch(rb'oracle (0|[1-9][0-9]*) (0|[1-9][0-9]*) '+HEX+b' '+HEX+rb'\n',z.stderr)
    if z.returncode or not receipt or (int(receipt[1]),int(receipt[2])) != (n,10*n):
        raise ValueError(f'N={n}: invalid strict reference receipt: {z.stderr[:400]!r}')
    before, after = [float.fromhex(receipt[i].decode('ascii')) for i in (3,4)]
    if not all(map(math.isfinite,(before,after))) or z.stdout != f'{before:.9f}\n{after:.9f}\n'.encode():
        raise ValueError(f'N={n}: reference energies disagree with rounded bytes')
    if n == 0 and before != after:
        raise ValueError('zero-step oracle changed the energy')
    return z.stdout,before


def check(bender,native,work,env):
    full, ports = enabled('GAME_NBODY_FULL'), enabled('GAME_NBODY_PORTS')
    cc = compiler(env)
    oracle, strict = work/'oracle',work/'c-uncontracted'
    compile_strict(cc,ROOT/'test/c/game-nbody-oracle.c',oracle,work,env)
    compile_strict(cc,HERE/'ports/c/nbody.c',strict,work,env)
    source, image = HERE/'nbody.ben',work/'nbody.img'
    build_image(bender,source,image,work,env,native)
    arms = {'VM':[bender,'--no-jit',source], 'AOT':[image], 'C uncontracted':[strict]}
    if ports:
        arms.update(source_fp_ports('nbody',work,env))
    initial = None
    pairs = checks = 0
    for n in SIZES+((FULL,) if full else ()):
        expected,before = oracle_result(oracle,n,work,env)
        if initial is None:
            initial = before
        elif initial != before:
            raise ValueError(f'N={n}: reference initial energy drift')
        if n in (1000,FULL):
            name = 'nbody.1000.out' if n == 1000 else 'perf/nbody.5000000.out'
            if expected != (HERE/'expected'/name).read_bytes():
                raise ValueError(f'N={n}: canonical energy output differs')
        for arm, cmd in arms.items():
            z = run(with_argument(arm,cmd,n),work,env,timeout=240)
            check_fp_output(z,expected,n,arm,native)
            checks += 1
        pairs += 10*n
    print(f'Game nbody: {checks} exact energy outputs, {pairs:,} pair visits in strict oracle only')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
