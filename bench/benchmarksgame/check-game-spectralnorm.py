#!/usr/bin/env python3
"""AI-authored Game spectralnorm correctness and FP-order checks, not timings."""
import math
import os
from pathlib import Path
import re
import shutil
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import ROOT, build_image, check_output, regression_cli, run
from game_correctness_ports import port_commands, with_argument

SMALL = (1,2,3,7,8,9,31,100,127)
STRICT = ('-std=c11','-O2','-fno-fast-math','-ffp-contract=off')


def materialized(n):
    def entry(i,j):
        k = i+j
        return 1.0 / (k*(k+1)//2+i+1)
    rows = [[entry(i,j) for j in range(n)] for i in range(n)]
    cols = list(zip(*rows))

    def dot(x,y):
        result = 0.0
        for a,b in zip(x,y):
            result += a*b
        return result

    u = [1.0]*n
    for _ in range(10):
        t = [dot(row,u) for row in rows]
        v = [dot(col,t) for col in cols]
        t = [dot(row,v) for row in rows]
        u = [dot(col,t) for col in cols]
    return math.sqrt(dot(u,v)/dot(v,v))


def compile_strict(cc, src, app, work, env):
    z = run([cc,*STRICT,'-Wall','-Wextra','-Werror',src,'-o',app,'-lm'],work,env,timeout=120)
    check_output(z,b'',f'build {app.name}')
    if not app.is_file():
        raise ValueError(f'compiler emitted no {app.name}')


def oracle_result(app,n,work,env):
    z = run([app,str(n)],work,env,timeout=120)
    if z.returncode:
        raise ValueError(f'N={n}: strict reference exited {z.returncode}: {z.stderr[:400]!r}')
    lines = z.stderr.splitlines()
    keys = (b'reciprocal',b'direct') if n <= 128 else (b'reciprocal',)
    if len(lines) != len(keys):
        raise ValueError(f'N={n}: invalid oracle output schema')
    values = []
    for line,tag in zip(lines,keys):
        m = re.fullmatch(rb'(reciprocal|direct) ([1-9][0-9]*) (0x[0-9a-f]+(?:\.[0-9a-f]+)?p[+-][0-9]+)',line)
        if not m or m[1] != tag or int(m[2]) != 40*n*n:
            raise ValueError(f'N={n}: invalid oracle work record: {line!r}')
        values.append(float.fromhex(m[3].decode('ascii')))
    if not all(math.isfinite(v) and v > 0 for v in values) or z.stdout != f'{values[0]:.9f}\n'.encode():
        raise ValueError(f'N={n}: invalid oracle returned value')
    return z.stdout, values


def enabled(key):
    value = os.environ.get(key,'0')
    if value not in ('0','1'):
        raise ValueError(f'{key} must be 0 or 1')
    return value == '1'


def check(bender,native,work,env):
    full, ports = enabled('SPECTRALNORM_FULL'), enabled('SPECTRALNORM_PORTS')
    cc = shutil.which(env.get('CC','cc'),path=env.get('PATH'))
    if not cc:
        raise ValueError('spectralnorm reference requires a C compiler via CC')
    cc = Path(cc).absolute()
    oracle, strict = work/'oracle', work/'c-uncontracted'
    compile_strict(cc,ROOT/'test/c/game-spectralnorm-oracle.c',oracle,work,env)
    compile_strict(cc,HERE/'ports/c/spectralnorm.c',strict,work,env)
    src, image = HERE/'spectralnorm.ben',work/'spectralnorm.img'
    build_image(bender,src,image,work,env,native)
    arms = {'VM':[bender,'--no-jit',src], 'AOT':[image], 'C uncontracted':[strict]}
    if ports:
        arms.update(port_commands('spectralnorm',work,env))
        for arm in ('sbcl','sbcl-best'):
            # The direct source load emits style warnings about ignored loop
            # counters. Keep actual warnings and evaluation failures visible.
            command = arms[arm]
            load = command.index('--load')
            arms[arm] = [*command[:load], '--eval',
                         '(declaim (sb-ext:muffle-conditions style-warning))', *command[load:]]
    total = 0
    for n in SMALL+((5500,) if full else ()):
        expected, values = oracle_result(oracle,n,work,env)
        if n <= 128:
            reciprocal, direct = values
            mat = materialized(n)
            if reciprocal != mat or abs(direct-mat) > 1e-13:
                raise ValueError(f'N={n}: recurrence/materialized comparison differs')
            if n == 3 and (reciprocal == direct or f'{reciprocal:.9f}' != f'{direct:.9f}'):
                raise ValueError('N=3 no longer distinguishes arithmetic order hidden by output precision')
        if n in (100,5500):
            name = 'spectralnorm.100.out' if n == 100 else 'perf/spectralnorm.5500.out'
            if expected != (HERE/'expected'/name).read_bytes():
                raise ValueError(f'N={n}: canonical oracle differs')
        for arm, cmd in arms.items():
            z = run(with_argument(arm,cmd,n),work,env,timeout=240)
            # Registration is allowed only on the native packaging path and
            # does not establish that any wrapper actually executed.
            if native and arm == 'AOT' and re.fullmatch(rb'native_init: registered [1-9][0-9]* wrappers\n',z.stderr):
                z.stderr = b''
            check_output(z,expected,f'N={n} {arm}')
            total += 1
    print(f'Game spectralnorm: {total} exact outputs, {len(SMALL)} materialized binary64 checks; N=3 FP-order discriminator')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
