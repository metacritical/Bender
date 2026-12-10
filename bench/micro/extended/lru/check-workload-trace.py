#!/usr/bin/env python3
"""AI-authored LRU operation-by-operation replay of the benchmark streams."""
import json
import os
from pathlib import Path
import runpy
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE),str(HERE.parent)]
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run
from lru_variants import (limb_variant, live_count_variant, mask_floor_variant, reuse_node_variant,
                          reuse_node_with_writes_variant, stable_length_variant)
from lru_workload_trace import CASES, oracle

WITNESS = r'''# Diagnostic only: observe actual deletes, then traverse the resulting list.
(var trace-evicted "-")
(defn trace-order [cache]
  (def m (cache :map))
  (var node (cache :head))
  (var prev nil)
  (def keys @[])
  (while node
    (assert (< (length keys) (cache :size)))
    (assert (= 4 (length node)))
    (assert (= prev (node 2)))
    (assert (= node (table/rawget m (node 0))))
    (assert (= (node 0) (node 1)))
    (array/push keys (string (node 0)))
    (set prev node)
    (set node (node 3)))
  (assert (= prev (cache :tail)))
  (assert (= (length keys) (length m)))
  (when (has-key? cache :len) (assert (= (length keys) (cache :len))))
  (string/join keys ","))

'''


def instrument(source):
    source = replace_once(source,'(defn make-lru',WITNESS+'(defn make-lru')
    delete = '        (put m (old 0) nil)'
    source = replace_once(source,delete,'''        (assert (= "-" trace-evicted))
        (def evicted-key (old 0))
        (set trace-evicted (string evicted-key))
        (put m (old 0) nil)
        (assert (nil? (table/rawget m evicted-key)))''')
    source = replace_once(source,'    (lru-put lru n0 n0)',
        '''    (set trace-evicted "-")
    (lru-put lru n0 n0)
    (printf "P %d %d %d %s|%s" i seed0 n0 trace-evicted (trace-order lru))''')
    return replace_once(source,'    (if (nil? (lru-get lru n1)) (++ missed) (++ hit)))',
        '''    (def value (lru-get lru n1))
    (if (nil? value) (++ missed) (++ hit))
    (printf "G %d %d %d %s|%s" i seed1 n1 (if (nil? value) "-" (string value)) (trace-order lru)))''')


def comparator_oracles(expected,full):
    # Check canonical bytes with the summary-only model. Never construct a
    # full-size operation transcript (each line contains the entire cache).
    model = runpy.run_path(str(HERE/'check-workload.py'))['model']
    manifest = json.loads((HERE.parent/'manifest.json').read_bytes())['benchmarks']['lru']
    if manifest['cmp'] != 'exact':
        raise ValueError('LRU comparator qualification requires exact output')
    totals = {case:b'\n'.join(want.splitlines()[-2:])+b'\n' for case,want in expected.items()}
    canonical = {'check':(100,10000),'bench':(1000,10000000)}
    for mode in ('check','bench') if full else ('check',):
        cap,n = canonical[mode]
        name = f'lru/expected/{cap}_{n}_out'
        if manifest[mode] != [str(cap),str(n)] or manifest['expected'][mode] != name:
            raise ValueError(f'LRU manifest {mode} contract changed')
        want = (HERE.parent/name).read_bytes()
        independent = model(cap,n)[0]
        if want != independent:
            raise ValueError(f'LRU {mode} output oracle differs from the independent model')
        totals[cap,n] = independent
    return totals


def compare_ports(work,env,expected,full):
    from lru_c_trace import commands as c_commands
    from lru_julia_trace import commands as julia_commands
    from lru_rust_trace import commands as rust_commands
    from lru_sbcl_trace import commands as sbcl_commands

    cases = comparator_oracles(expected,full)
    for name,commands in (('C',c_commands),('Julia',julia_commands),
                          ('SBCL',sbcl_commands),('Rust',rust_commands)):
        stage = work/name.lower()
        stage.mkdir()
        child = dict(env)
        stock, trace = commands(stage,child)
        for (cap,n),want in cases.items():
            check_output(run([*stock,str(cap),str(n)],stage,child,timeout=240),want,f'LRU stock {name}/{cap}/{n}')
        for (cap,n),want in expected.items():
            check_output(run([*trace,str(cap),str(n)],stage,child),want,f'LRU trace {name}/{cap}/{n}')
        print(f'LRU comparator {name}: {sum(2*n for _,n in expected)} exact operation states; '
              f'{len(cases)} unmodified output checks'
              f'{" including 10,000,000 iterations" if full else ""}; no timing')


def check(bender,native,work,env):
    ports = os.environ.get('LRU_TRACE_PORTS','0')
    full = os.environ.get('LRU_TRACE_PORTS_FULL','0')
    if ports not in ('0','1') or full not in ('0','1'):
        raise ValueError('LRU_TRACE_PORTS and LRU_TRACE_PORTS_FULL must be 0 or 1')
    if full == '1' and ports != '1':
        raise ValueError('LRU_TRACE_PORTS_FULL=1 requires LRU_TRACE_PORTS=1')
    stock = (HERE/'bender/lru.ben').read_text(encoding='utf-8')
    live = live_count_variant(stock)
    variants = {'stock':stock,'live-count':live,'limbs':limb_variant(stock),'live-limbs':limb_variant(live),
                'mask-floor':mask_floor_variant(stock),'live-mask-floor':mask_floor_variant(live),
                'stable-length':stable_length_variant(stock),'reuse-with-writes':reuse_node_with_writes_variant(stock),
                'reuse-nodes':reuse_node_variant(stock)}
    expected = {case:oracle(*case) for case in CASES}
    if ports == '1':
        compare_ports(work,env,expected,full == '1')
    for name,code in variants.items():
        source = work/(name+'.ben')
        image = source.with_suffix('.img')
        source.write_text(instrument(code),encoding='utf-8')
        build_image(bender,source,image,work,env,native)
        for (cap,n),want in expected.items():
            for mode,argv in (('VM',[bender,'--no-jit',source]),('AOT',[image])):
                check_output(run([*argv,str(cap),str(n)],work,env),want,f'LRU stream {name}/{mode}/{cap}/{n}')
    states = sum(2*n for _,n in CASES)*len(variants)*2
    print(f'LRU benchmark stream: {states} exact operation states; {len(variants)} variants; '
          f'{"native-capable" if native else "plain"} AOT and VM; no timing')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
