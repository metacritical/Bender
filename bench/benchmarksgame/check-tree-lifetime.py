#!/usr/bin/env python3
"""AI-authored Game stretch-tree weak eligibility regression, not an RSS test."""
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'micro/extended'))
from qualification_runtime import ROOT, build_image, regression_cli, replace_once, run

STRETCH = '''  (var stretch (bottom-up-tree stretch-depth))
  (print (string "stretch tree of depth " stretch-depth
                 "\\t check: " (item-check stretch)))
  # Drop the reference so the stretch tree becomes collectable.
  (set stretch nil)'''
HELPER = '''(defn- report-stretch [stretch-depth]
  (def stretch (bottom-up-tree stretch-depth))
  (print (string "stretch tree of depth " stretch-depth
                 "\\t check: " (item-check stretch)))
  nil)

'''
WEAK = '''(def stretch-weak (table/weak-values 1))
(defn- capture-stretch [d]
  (def x (bottom-up-tree d))
  (put stretch-weak :stretch x)
  (assert (= 1 (length stretch-weak)))
  x)
(defn- check-then-build [d]
  (gccollect)
  (def remaining (length stretch-weak))
  (assert (= remaining @REMAINING@))
  (eprint "stretch weak entries before long-lived: " remaining)
  (bottom-up-tree d))

'''


def variant(source):
    source = replace_once(source, STRETCH, '  (report-stretch stretch-depth)')
    return replace_once(source, '# Allocating and then walking', HELPER+'# Allocating and then walking')


def witness(source, split):
    point = source.index('(defn- report-stretch' if split else '(defn main')
    before, body = source[:point], source[point:]
    body = replace_once(body, '(bottom-up-tree stretch-depth)', '(capture-stretch stretch-depth)')
    body = replace_once(body, '(def long-lived (bottom-up-tree max-depth))',
                        '(def long-lived (check-then-build max-depth))')
    return before + WEAK.replace('@REMAINING@', '0' if split else '1') + body


def expected(depth):
    height = max(4, depth)
    nodes = lambda d: (1 << (d+1))-1
    lines = [f'stretch tree of depth {height+1}\t check: {nodes(height+1)}\n']
    for d in range(4, height+1, 2):
        count = 1 << (height-d+4)
        lines.append(f'{count}\t trees of depth {d}\t check: {count*nodes(d)}\n')
    lines.append(f'long lived tree of depth {height}\t check: {nodes(height)}\n')
    return ''.join(lines).encode('ascii')


def parse_array(text, ctype, symbol):
    values = re.findall(rf'^static const {ctype} {symbol}\[\] = \{{([^{{}}]+)\}};$', text, re.M)
    if len(values) != 1:
        raise ValueError(f'missing or ambiguous generated descriptor array {symbol}')
    return tuple(int(v, 0) for v in values[0].split(','))


def caller_shape(bender, source, work, env):
    # Native AOT metadata only; this doesn't assert dynamic execution of main.
    base = work/'shape'
    z = run([bender,'--no-jit','--aot',source,'--native','--no-auto-pgo','-c','-o',base],
            ROOT,env,timeout=240)
    if z.returncode:
        raise ValueError(f'{source.name}: native shape emit failed: {z.stderr[-1000:]!r}')
    roles = re.findall(rb'^def (\d+) main arity 0 slots (\d+) instrs (\d+)$', z.stdout, re.M)
    if len(roles) != 1:
        raise ValueError(f'{source.name}: main emitter role changed')
    role, slots, count = map(int, roles[0])
    text = (work/'shape-native/native.c').read_text()
    words = parse_array(text,'uint32_t',f'nx_{role}_words')
    mask = parse_array(text,'uint64_t',f'nx_{role}_mask')
    if len(words) != count:
        raise ValueError(f'{source.name}: main descriptor word count drift')
    return words, slots, mask


def same_caller(base, probed, split):
    words, slots, mask = base
    other, new_slots, new_mask = probed
    if (len(words), slots, mask) != (len(other), new_slots, new_mask):
        raise ValueError('weak probe changed main slot count, instruction count, or coverage mask')
    changes = [(i,a,b) for i,(a,b) in enumerate(zip(words,other)) if a != b]
    expected_pcs = (15,17) if split else (15,27)
    # CLOSURE: 8-bit opcode, 8-bit destination, then function selector.
    if tuple(i for i,_,_ in changes) != expected_pcs or any(
            (a & 0xffffff) != (b & 0xffffff) or (a & 0xff) != 0x2d for _,a,b in changes):
        raise ValueError(f'weak probe changed more than two main closure operands: {changes!r}')


def check(bender, native, work, env):
    source = (HERE/'binary-trees.ben').read_text(encoding='utf-8')
    moved = variant(source)
    for n, name in ((10, 'binary-trees.10.out'), (16, 'perf/binary-trees.16.out')):
        if (HERE/'expected'/name).read_bytes() != expected(n):
            raise ValueError(f'formula does not match the checked-in tree reference at depth {n}')
    shapes = {}
    total = 0
    for name, body, depths, stderr in (
            ('stock',source,(10,16),b''), ('helper',moved,(4,7,10,16),b''),
            ('weak-stock',witness(source,False),(10,),b'stretch weak entries before long-lived: 1\n'),
            ('weak-helper',witness(moved,True),(10,),b'stretch weak entries before long-lived: 0\n')):
        d = work/name
        d.mkdir()
        src, image = d/'binary-trees.ben', d/'tree.img'
        src.write_text(body, encoding='utf-8')
        build_image(bender,src,image,d,env,native)
        if native:
            shapes[name] = caller_shape(bender,src,d,env)
        for n in depths:
            for mode, argv in (('VM',[bender,'--no-jit',src]),('AOT',[image])):
                z = run([*argv,str(n)],d,env)
                if z.returncode or z.stdout != expected(n) or z.stderr != stderr:
                    raise ValueError(f'{name} {mode} depth {n}: exit {z.returncode}, {z.stderr[-700:]!r}')
                total += 1
    if native:
        same_caller(shapes['stock'],shapes['weak-stock'],False)
        same_caller(shapes['helper'],shapes['weak-helper'],True)
        print('Tree lifetime: weak probes change only closure selection operands in native main descriptors')
    print(f'Tree lifetime: {total} exact outputs; stock stretch retained, helper stretch eligible before long-lived construction')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
