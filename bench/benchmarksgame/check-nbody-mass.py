#!/usr/bin/env python3
"""AI-authored untimed stock vs mass-reuse nbody workload regression."""
import math
import os
from pathlib import Path
import re
import struct
import sys

HERE = Path(__file__).resolve().parent
EXT = HERE.parent/'micro/extended'
sys.path.insert(0,str(EXT))
from qualification_native import NativeProbe, strip_bounds
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run
from nbody_variants import reuse_variant

IDENTITY = '''  # AI-authored diagnostic precondition for the checked-in benchmark.
  (def roles [xs ys zs vxs vys vzs ms])
  (for i 0 7
    (assert (= :array (type (roles i))))
    (assert (= 5 (length (roles i))))
    (for j (+ i 1) 7 (assert (not= (roles i) (roles j)))))
'''
STATE = '''
  (each vector roles
    (for i 0 5 (print (string/format "%a" (vector i))))))'''
HEX = rb'-?0x[0-9a-f]+(?:\.[0-9a-f]+)?p[+-][0-9]+\n'


def witness(source):
    anchor = '  (offset-momentum vxs vys vzs ms)'
    text = replace_once(source,anchor,IDENTITY+anchor)
    final = '  (print (string/format "%.9f" (energy xs ys zs vxs vys vzs ms))))'
    return replace_once(text,final,final[:-1]+STATE)


def read_state(result, expected, label):
    lines = result.stdout.splitlines(keepends=True)
    if result.returncode or result.stderr or len(lines) != 37 or b''.join(lines[:2]) != expected:
        raise ValueError(f'{label}: invalid state command/output: {result.stderr[:300]!r}')
    if not all(re.fullmatch(HEX,line) for line in lines[2:]):
        raise ValueError(f'{label}: expected 35 hexadecimal floating-point values')
    numbers = [float.fromhex(line.decode('ascii')) for line in lines[2:]]
    if not all(map(math.isfinite,numbers)):
        raise ValueError(f'{label}: nonfinite state')
    return struct.pack('>35d',*numbers)


def inspect_loads(bender, src, work, env, want):
    probe = NativeProbe(bender,src,work,env,'advance')
    a,b = strip_bounds(probe.text,probe.role,2)
    loads = probe.text[a:b].count('Bender nxls_el_ = nxls_e7_[nxls_ix_];')
    if loads != want:
        raise ValueError(f'{src.name}: expected {want} generated mass-load sites in strip 2, found {loads}')


def check(bender,native,work,env):
    full,sites = [os.environ.get(k,'0') for k in ('NBODY_MASS_FULL','NBODY_MASS_SITES')]
    if full not in ('0','1') or sites not in ('0','1') or (sites == '1' and not native):
        raise ValueError('mass controls must be 0 or 1; site inspection requires --native')
    root = EXT/'nbody'
    stock = (root/'bender/nbody.ben').read_text(encoding='utf-8')
    game = (HERE/'nbody.ben').read_text(encoding='utf-8')
    if not stock.endswith(game) or stock.count('(defn advance\n') != 1 or stock.count('(defn energy\n') != 1:
        raise ValueError('nbody stock workload boundary changed')
    lo,hi = stock.index('(defn advance\n'),stock.index('(defn energy\n')
    reuse = stock[:lo]+reuse_variant(stock[lo:hi])+stock[hi:]
    oracles = {1000:root/'expected/1000_out'}
    if full == '1':
        oracles.update({5000000:HERE/'expected/perf/nbody.5000000.out',8000000:root/'expected/8000000_out'})
    expected_state, outputs, vectors = {}, 0, 0
    for name, code in (('stock',stock),('reuse',reuse)):
        d = work/name
        d.mkdir()
        for is_witness, text in ((False,code),(True,witness(code))):
            label = 'state' if is_witness else 'program'
            src, app = d/(label+'.ben'),d/(label+'.img')
            src.write_text(text,encoding='utf-8')
            build_image(bender,src,app,d,env,native)
            if sites == '1' and not is_witness:
                emitter = d/'emitter'
                emitter.mkdir()
                inspect_loads(bender,src,emitter,env,6 if name == 'stock' else 2)
            for n, oracle in oracles.items():
                expected = oracle.read_bytes()
                for mode, cmd in (('VM',[bender,'--no-jit',src]),('AOT',[app])):
                    z = run([*cmd,str(n)],d,env,timeout=240)
                    where = f'{name}/{mode}/{label}/{n}'
                    if is_witness:
                        vector = read_state(z,expected,where)
                        if expected_state.setdefault(n,vector) != vector:
                            raise ValueError(f'{where}: binary64 state differs from stock VM')
                        vectors += 1
                    else:
                        check_output(z,expected,where)
                        outputs += 1
    print(f'Nbody mass reuse: {outputs} exact energy outputs, {vectors} exact 35-value state vectors')
    if sites == '1':
        print('Nbody mass strip: 6 stock vs 2 candidate mass-load sites (static generated C only)')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
