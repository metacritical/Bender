#!/usr/bin/env python3
"""AI-authored extended binary/Merkle tree stretch and iteration root checks."""
from pathlib import Path
import re

from qualification_runtime import ROOT, build_image, regression_cli, replace_once, run

HERE = Path(__file__).resolve().parent
BINARY = 'binarytrees'
MERKLE = 'merkletrees'
CONSTRUCTOR = {BINARY: 'bottom-up-tree', MERKLE: 'make-tree'}
MAIN = '(defn main [&]'
CLEAR = '  # Drop the reference so the stretch tree becomes collectable.\n  (set stretch nil)'


def split_stretch(source):
    start = source.index('\n\n', source.index('  (def stretch-depth')) + 2
    end = source.index('\n\n  (def long-lived ', start)
    body = source[start:end]
    if body.count(CLEAR) > 1 or body.count('(print (string "stretch tree of depth "') != 1:
        raise ValueError('extended stretch source shape changed')
    body = body.replace('\n'+CLEAR, '')
    helper = f'(defn- report-stretch [stretch-depth]\n{body}\n  nil)\n\n'
    return replace_once(source[:start]+'  (report-stretch stretch-depth)'+source[end:], MAIN, helper+MAIN)


def split_iteration(source, row):
    if row == BINARY:
        helper = '(defn- temporary-result [d]\n  (def t (bottom-up-tree d))\n  (item-check t))\n\n'
        source = replace_once(source, '(item-check (bottom-up-tree d))', '(temporary-result d)')
    else:
        helper = '(defn- temporary-result [d]\n  (def t (make-tree d))\n  (cal-hash t)\n  (get-hash t))\n\n'
        old = '(def t (make-tree d))\n      (cal-hash t)\n      (+= sum (get-hash t))'
        source = replace_once(source, old, '(+= sum (temporary-result d))')
    return replace_once(source, MAIN, helper+MAIN)


def stretch_probe(source, row, split):
    ctor = CONSTRUCTOR[row]
    before = '(defn- report-stretch' if split else MAIN
    helper = f'''(def lifetime-weak (table/weak-values 1))
(defn- capture-stretch [d]
  (def t ({ctor} d))
  (put lifetime-weak :old t)
  (assert (= 1 (length lifetime-weak)))
  t)
(defn- check-then-build [d]
  (gccollect)
  (def remaining (length lifetime-weak))
  (assert (= remaining {0 if split else 1}))
  (eprint "stretch weak count: " remaining)
  ({ctor} d))

'''
    source = replace_once(source, f'({ctor} stretch-depth)', '(capture-stretch stretch-depth)')
    source = replace_once(source, f'(def long-lived ({ctor} max-depth))',
                          '(def long-lived (check-then-build max-depth))')
    return replace_once(source, before, helper+before)


def iteration_probe(source, row, split):
    ctor = CONSTRUCTOR[row]
    before = '(defn- temporary-result [d]' if split else MAIN
    old, new = (f'({ctor} d)', '(track-iteration d)') if row == BINARY else (
        '(def t (make-tree d))', '(def t (track-iteration d))')
    helper = f'''(def lifetime-weak (table/weak-values 1))
(var iteration-calls 0)
(defn- track-iteration [d]
  (++ iteration-calls)
  (when (= iteration-calls 2)
    (assert (= d 4))
    (gccollect)
    (def remaining (length lifetime-weak))
    (assert (= remaining {0 if split else 1}))
    (eprint "iteration weak count: " remaining))
  (def t ({ctor} d))
  (when (= iteration-calls 1)
    (assert (= d 4))
    (put lifetime-weak :old t)
    (assert (= 1 (length lifetime-weak))))
  t)

'''
    return replace_once(replace_once(source, old, new), before, helper+before)


def expected(row, n):
    binary = row == BINARY
    max_depth = max(4 if binary else 6, n)

    def value(d):
        return (1 << (d+1))-1 if binary else 1 << d

    def one(label, d):
        suffix = f'check: {value(d)}' if binary else f'root hash: {value(d)} check: true'
        return f'{label} tree of depth {d}\t {suffix}\n'

    lines = [one('stretch', max_depth+1)]
    for d in range(4,max_depth+1,2):
        iterations = 1 << (max_depth-d+4)
        label = 'check' if binary else 'root hash sum'
        lines.append(f'{iterations}\t trees of depth {d}\t {label}: {iterations*value(d)}\n')
    lines.append(one('long lived', max_depth))
    return ''.join(lines).encode('ascii')


def main_shape(bender, source, folder, env):
    base = folder/'shape'
    z = run([bender,'--no-jit','--aot',source,'--native','--no-auto-pgo','-c','-o',base],
            ROOT, env, timeout=240)
    if z.returncode:
        raise ValueError(f'main shape emitter failed: {z.stderr[-900:]!r}')
    roles = re.findall(rb'^def (\d+) main arity 0 slots (\d+) instrs (\d+)$', z.stdout, re.M)
    if len(roles) != 1:
        raise ValueError('expected exactly one main role')
    role, slots, count = map(int,roles[0])
    text = (folder/'shape-native/native.c').read_text()
    arrays = []
    for ctype, suffix in (('uint32_t','words'),('uint64_t','mask')):
        cols = re.findall(rf'^static const {ctype} nx_{role}_{suffix}\[\] = \{{([^{{}}]+)\}};$',text,re.M)
        if len(cols) != 1:
            raise ValueError(f'missing main {suffix} array')
        arrays.append(tuple(int(x,0) for x in cols[0].split(',')))
    if len(arrays[0]) != count:
        raise ValueError('main size mismatch')
    return slots, *arrays


def same_shape(a,b,deltas,label):
    slots, words, mask = a
    other, modified, new_mask = b
    changed = [(i,x,y) for i,(x,y) in enumerate(zip(words,modified)) if x != y]
    if ((slots,len(words),mask) != (other,len(modified),new_mask)
            or tuple(i for i,_,_ in changed) != deltas
            or any(x & 0xffffff != y & 0xffffff or x & 255 != 0x2d for _,x,y in changed)):
        raise ValueError(f'{label}: weak instrumentation changed main descriptor shape: {changed!r}')


def check(bender,native,work,env):
    total = 0
    for row in (BINARY,MERKLE):
        src = (HERE/row/'bender'/f'{row}.ben').read_text(encoding='utf-8')
        stretch = split_stretch(src)
        both = split_iteration(stretch,row)
        for n in (10,16):
            if expected(row,n) != (HERE/row/'expected'/f'{n}_out').read_bytes():
                raise ValueError(f'{row}: formula disagrees with tracked depth {n} output')
        stats = {}
        variants = [('stock',src,(10,16),b''),('stretch',stretch,(10,16),b''),('both',both,(10,16),b'')]
        for kind, data, builder in (('stretch',(src,stretch),stretch_probe),
                                    ('iteration',(stretch,both),iteration_probe)):
            for split, text in enumerate(data):
                variants.append((f'weak-{kind}-{split}',builder(text,row,bool(split)),(10,),
                                 f'{kind} weak count: {1-split}\n'.encode()))
        for name,body,depths,stderr in variants:
            folder = work/(row+'-'+name)
            folder.mkdir()
            file, image = folder/'trees.ben', folder/'tree.img'
            file.write_text(body,encoding='utf-8')
            build_image(bender,file,image,folder,env,native)
            if native:
                stats[name] = main_shape(bender,file,folder,env)
            for n in depths:
                for mode, argv in (('VM',[bender,'--no-jit',file]),('AOT',[image])):
                    z = run([*argv,str(n)],folder,env)
                    if z.returncode or z.stderr != stderr or z.stdout != expected(row,n):
                        raise ValueError(f'{row} {name} {mode} depth {n}: exit {z.returncode}, {z.stderr[-650:]!r}')
                    total += 1
        if native:
            pairs = ((15,27),(15,17),(30,),(30,)) if row == BINARY else ((14,31),(14,16),(29,),(29,))
            for name, variant, pcs in zip(('stock','stretch','stretch','both'),
                                         ('weak-stretch-0','weak-stretch-1','weak-iteration-0','weak-iteration-1'),pairs):
                same_shape(stats[name],stats[variant],pcs,f'{row} {variant}')
    print(f'Extended tree roots: {total} exact outputs; stretch and previous-iteration weak counts checked')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
