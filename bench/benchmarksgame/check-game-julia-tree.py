#!/usr/bin/env python3
"""AI-authored untimed Julia tree shape, identity and GC-counter regression."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from game_receipt_audit import H
from game_work_policy import pins

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SOURCE = 'ports/julia/binary-trees.jl'
DEPTHS = (0,1,2,4,8,10)
VERIFIED_VERSION = b'1.13.4'


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def invoke(julia, args, work, env):
    cmd = [julia,'--startup-file=no','--history-file=no','-t','1',*args]
    z = subprocess.run(cmd,cwd=work,env=env,stdin=subprocess.DEVNULL,capture_output=True,timeout=120)
    if z.returncode or z.stderr:
        raise ValueError(f'Julia {args[0]}: exit {z.returncode}, stderr {z.stderr[-1200:]!r}')
    return z.stdout


def read_counters(stdout, mutable, version, exact):
    report = iter(stdout.splitlines())
    label = 'mutable' if mutable else 'immutable'

    def row(prefix):
        line = next(report,b'')
        m = re.fullmatch(re.escape(prefix)+rb' ((?:0|[1-9][0-9]*)(?: (?:0|[1-9][0-9]*)){3})',line)
        require(m is not None,f'{label}: expected {prefix!r}, got {line!r}')
        return tuple(map(int,m[1].split()))

    def expected(events):
        return (32*events,events,events,0)

    if mutable:
        for d in (0,1,4,8):
            require(next(report,None) == f'identity {d} {(2<<d)-1}'.encode(),
                    f'mutable identity traversal differs at depth {d}')
    samples = []
    for d in DEPTHS:
        for rep in (1,2):
            counts = row(f'sample {d} {rep}'.encode())
            if exact:
                require(counts == expected(((2 if mutable else 1)<<d)-1),
                        f'{label}: depth {d}, repeat {rep}: unexpected GC counters {counts}')
            samples.append(counts)
    empty = row(b'empty')
    require(empty == (0,0,0,0), f'{label}: empty counter is not zero: {empty}')
    for rep in (1,2):
        counts = row(f'leaf-repeat {rep}'.encode())
        if exact:
            require(counts == expected(4096 if mutable else 0),
                    f'{label}: repeat {rep}: unexpected leaf counters {counts}')
    require(next(report,None) == b'runtime '+version+b' 1' and next(report,None) is None
            and stdout.endswith(b'\n'),f'{label}: invalid diagnostic trailer')
    return samples


def check(julia, work, env, strict):
    src = HERE/SOURCE
    require(H(src) == pins()[SOURCE], 'stock Julia tree source changed; review the storage experiment')
    version_line = invoke(julia,['--version'],work,env)
    match = re.fullmatch(rb'julia version ([^\s]+)\n',version_line)
    require(match is not None, f'cannot identify Julia version: {version_line!r}')
    version = match[1]
    exact = strict
    require(not strict or version == VERIFIED_VERSION, 'strict GC count profile requires Julia 1.13.4')
    text = src.read_text(encoding='utf-8')
    sel = '\nstruct Node\n'
    require(text.count(sel) == 1, 'cannot isolate the mutable alternative')
    variant = work/'mutable.jl'
    variant.write_text(text.replace(sel,'\nmutable struct Node\n'),encoding='utf-8')
    diag = ROOT/'test/fixtures/game-julia-tree-storage.jl'
    for label, file in (('immutable',src),('mutable',variant)):
        for n, ref in ((10,'binary-trees.10.out'),(16,'perf/binary-trees.16.out')):
            stdout = invoke(julia,[file,str(n)],work,env)
            require(stdout == (HERE/'expected'/ref).read_bytes(),f'{label}: stock-shaped output differs at N={n}')
        stdout = invoke(julia,[diag,file,label],work,env)
        samples = read_counters(stdout,label == 'mutable',version,exact)
        print(f'Julia {label}: 2 exact output checks; isolated depth-10 GC counters '
              f'bytes/events/pool/big: {samples[-2]} and {samples[-1]}')
    if exact:
        print('Julia tree storage: 30 exact GC-counter rows and 4 mutable identity checks')
    else:
        print('Julia tree storage: 4 mutable identity checks; GC counts descriptive (strict mode not requested)')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    strict = os.environ.get('REQUIRE_JULIA_TREE_COUNTS','0')
    if strict not in ('0','1'):
        parser.error('REQUIRE_JULIA_TREE_COUNTS must be 0 or 1')
    path = shutil.which(os.environ.get('JULIA','julia'))
    if path is None:
        parser.error('Julia executable is required (set JULIA or PATH)')
    try:
        with tempfile.TemporaryDirectory(prefix='bender-julia-tree-') as directory:
            work = Path(directory).resolve()
            env = {k:v for k,v in os.environ.items() if not k.startswith(('JULIA_', 'BENDER_'))}
            env.update(HOME=str(work), LC_ALL='C', JULIA_LOAD_PATH='@stdlib',
                       JULIA_DEPOT_PATH=str(work/'depot'), JULIA_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')
            (work/'depot').mkdir()
            check(Path(path).absolute(),work,env,strict == '1')
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        parser.exit(1,f'Julia tree storage check failed: {exc}\n')


if __name__ == '__main__':
    main()
