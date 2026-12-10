#!/usr/bin/env python3
"""AI-authored LRU benchmark-stream, occupancy and LCG correctness checks."""
from collections import OrderedDict
import os
from pathlib import Path
import random
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run
from lru_variants import (LCG_LIMBS, LCG_MASK_FLOOR, LCG_STOCK, limb_variant, live_count_variant,
                          mask_floor_variant, reuse_node_variant, reuse_node_with_writes_variant,
                          stable_length_variant)
from lru_reuse_witness import expected_node_work, instrument_node_work
from lru_table_witness import instrument_table_work

MASK = (1 << 31)-1
CASES = ((1,2), (10,1000), (77,7777), (100,10000))
FULL = (1000,10000000)


def step(seed):
    return (1103515245*seed+12345) & MASK


def model(cap, n):
    state = OrderedDict()
    s0, s1, hit, evicted = 0, 1, 0, 0
    for _ in range(n):
        s0 = step(s0)
        key = s0 % (cap*10)
        if key in state:
            state.move_to_end(key)
        else:
            if len(state) == cap:
                state.popitem(last=False)
                evicted += 1
            state[key] = None
        s1 = step(s1)
        key = s1 % (cap*10)
        if key in state:
            hit += 1
            state.move_to_end(key)
    return f'{hit}\n{n-hit}\n'.encode(), (s0,s1), len(state), evicted


def expected_table_work(n, hits, live, evictions):
    # A put miss introduces one key. With no user deletes, it either grows
    # the live map or replaces exactly one victim. Get hits come from the
    # independent ordered model, not the instrumented Bender program.
    inserts = live + evictions
    if not 0 <= inserts <= n or not 0 <= hits <= n:
        raise ValueError('LRU model produced impossible table counts')
    return n-inserts, inserts, hits, n-hits, inserts, evictions


def bounds_fixture():
    rng = random.Random(431)
    probes = {0,1,MASK,MASK-1,32767,32768,65535,65536,65537}
    for limb in (1,2,3,255,256,1023,1024,16383,16384,32766,32767):
        for edge in (limb*65536, limb*65536+65535):
            probes.update(x for x in (edge-1,edge,edge+1) if 0 <= x <= MASK)
    probes.update(rng.randrange(MASK+1) for _ in range(8192))
    seeds = sorted(probes)
    source = ('(def LCG-A 1103515245)\n(def LCG-C 12345)\n'
              + LCG_STOCK.replace('lcg-next','stock-step')+'\n'+LCG_LIMBS+'\n'
              + LCG_MASK_FLOOR.replace('lcg-next','mask-step')+'\n'
              + '(each s ['+' '.join(map(str,seeds))+']\n'
              + '  (printf "%d %d %d %d" s (stock-step s) (lcg-next s) (mask-step s)))\n(os/exit 0)\n')
    return source, ''.join(f'{s} {step(s)} {step(s)} {step(s)}\n' for s in seeds).encode(), len(seeds)


def diagnostic(source, live_count):
    # Separate instrumented build. Check seeds before key reduction, each
    # deletion immediately, and linked structure at bounded checkpoints.
    source = replace_once(source,'(defn make-lru',r'''# AI-authored cache/LCG witness.
(var evictions 0)
(defn ref-step [seed]
  # Split at bit 11, different from either benchmark expression.
  (def lo (band seed 2047))
  (def hi (brshift seed 11))
  (% (+ (* (% (* 413293 hi) 1048576) 2048) (* 1103515245 lo) 12345) 2147483648))
(defn validate-list [lru]
  (def m (lru :map))
  (var node (lru :head))
  (var prev nil)
  (var count 0)
  (while node
    (assert (< count (lru :size)))
    (assert (= node (table/rawget m (node 0))))
    (assert (= prev (node 2)))
    (set prev node)
    (set node (node 3))
    (++ count))
  (assert (= prev (lru :tail)))
  (assert (= count (length m))))

(defn make-lru''')
    source = replace_once(source,'        (put m (old 0) nil)', '''        (def before (length m))
        (put m (old 0) nil)
        (assert (= (- before 1) (length m)))
        (assert (nil? (table/rawget m (old 0))))
        (++ evictions)''')
    source = replace_once(source,'  (var hit 0)', '  (var ref0 0)\n  (var ref1 1)\n  (var hit 0)')
    for i in (0,1):
        anchor = f'    (set seed{i} (lcg-next seed{i}))'
        source = replace_once(source,anchor,anchor+f'\n    (set ref{i} (ref-step ref{i}))\n    (assert (= ref{i} seed{i}))')
    anchor = '    (if (nil? (lru-get lru n1)) (++ missed) (++ hit)))'
    length_check = '' if live_count else '\n    (assert (= occupancy (lru :len)))'
    return replace_once(source,anchor,anchor[:-1]+f'''
    (def occupancy (length (lru :map)))
    (assert (<= occupancy size)){length_check}
    (when (= 0 (band i 65535)) (validate-list lru)))
  (validate-list lru)
  (printf "witness %d %d %d %d" seed0 seed1 (length (lru :map)) evictions)''')


def check(bender,native,work,env):
    full = os.environ.get('LRU_WORKLOAD_FULL','0')
    if full not in ('0','1'):
        raise ValueError('LRU_WORKLOAD_FULL must be 0 or 1')
    route = os.environ.get('LRU_ROUTE_PROBE','0')
    if route not in ('0','1') or (route == '1' and not native):
        raise ValueError('LRU_ROUTE_PROBE must be 0 or 1; 1 requires --native')
    stock = (HERE/'bender/lru.ben').read_text(encoding='utf-8')
    live = live_count_variant(stock)
    bounds, want, count = bounds_fixture()
    src = work/'lcg-bounds.ben'
    src.write_text(bounds,encoding='utf-8')
    image = src.with_suffix('.img')
    build_image(bender,src,image,work,env,native)
    for mode,argv in (('VM',[bender,'--no-jit',src]),('AOT',[image])):
        check_output(run(argv,work,env),want,f'LRU {mode} LCG boundary seeds')
    cases = {}
    for cap,n in CASES+((FULL,) if full == '1' else ()):
        row = cases[cap,n] = model(cap,n)
        oracle = HERE/'expected'/f'{cap}_{n}_out'
        if (cap,n) != (1,2) and row[0] != oracle.read_bytes():
            raise ValueError(f'LRU independent occupancy model disagrees with {oracle.name}')
    programs = [('stock',stock,False),('live',live,False),('limbs',limb_variant(stock),False),
                ('live-limbs',limb_variant(live),False),
                ('mask-floor',mask_floor_variant(stock),False),
                ('live-mask-floor',mask_floor_variant(live),False),
                ('stock-witness',diagnostic(stock,False),True),
                ('live-limbs-witness',diagnostic(limb_variant(live),True),True),
                ('mask-floor-witness',diagnostic(mask_floor_variant(stock),False),True),
                ('live-mask-floor-witness',diagnostic(mask_floor_variant(live),True),True)]
    controls = {'stock':stock,'stable-length':stable_length_variant(stock),
                'reuse-with-writes':reuse_node_with_writes_variant(stock),'reuse-nodes':reuse_node_variant(stock)}
    programs.extend((kind,text,False) for kind,text in controls.items() if kind != 'stock')
    ledger = {kind+'-node-work':kind for kind in controls}
    programs.extend((label,instrument_table_work(instrument_node_work(controls[kind],kind),kind),False)
                    for label,kind in ledger.items())
    for label,text,witness in programs:
        src = work/(label+'.ben')
        image = src.with_suffix('.img')
        src.write_text(text,encoding='utf-8')
        build_image(bender,src,image,work,env,native)
        for (cap,n),(want,(s0,s1),size,evicted) in cases.items():
            if witness:
                want = f'witness {s0} {s1} {size} {evicted}\n'.encode()+want
            if label in ledger:
                fresh,reused,writes = expected_node_work(ledger[label],size,evicted)
                table = expected_table_work(n,int(want.splitlines()[0]),size,evicted)
                want = (f'node-work {fresh} {reused} {writes}\n'.encode()
                        + ('table-work '+' '.join(map(str,table))+'\n').encode('ascii') + want)
            for mode, argv in (('VM',[bender,'--no-jit',src]),('AOT',[image])):
                check_output(run([*argv,str(cap),str(n)],work,env,timeout=240),want,f'LRU {label} {mode} {cap}/{n}')
    aot = 'native' if native else 'plain'
    print(f'LRU workload ({aot} AOT): {count} seeds checked in both VM and AOT, {2*len(programs)*len(cases)} exact workload outputs')
    cap,n = FULL if full == '1' else CASES[-1]
    totals,_,live_nodes,evicted = cases[cap,n]
    put_hit,put_miss,get_hit,get_miss,inserts,deletes = expected_table_work(n,int(totals.splitlines()[0]),live_nodes,evicted)
    print(f'LRU table work (all four controls)/{cap}/{n}: {put_hit}/{put_miss} put hit/miss, '
          f'{get_hit}/{get_miss} get hit/miss, {inserts} inserts, {deletes} deletes')
    for kind in controls:
        fresh,reused,writes = expected_node_work(kind,live_nodes,evicted)
        print(f'LRU node work {kind}/{cap}/{n}: {fresh} births, {reused} reuses, {writes} length writes')
    if route == '1':
        from lru_route_probe import check_routes
        selected = [(cap,n,result[0]) for (cap,n),result in cases.items() if n == 10000 or n == FULL[1]]
        for label in ('stock','limbs'):
            folder = work/(label+'-route')
            folder.mkdir()
            check_routes(bender,work/(label+'.ben'),folder,env,selected)
        print(f'LRU route: {4*len(selected)} exact output and two-site counter checks')


if __name__ == '__main__':
    raise SystemExit(regression_cli(__doc__,check))
