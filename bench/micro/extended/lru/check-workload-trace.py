#!/usr/bin/env python3
"""AI-authored LRU operation-by-operation replay of the benchmark streams."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE),str(HERE.parent)]
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run
from lru_variants import limb_variant, live_count_variant, mask_floor_variant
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


def check(bender,native,work,env):
    stock = (HERE/'bender/lru.ben').read_text(encoding='utf-8')
    live = live_count_variant(stock)
    variants = {'stock':stock,'live-count':live,'limbs':limb_variant(stock),'live-limbs':limb_variant(live),
                'mask-floor':mask_floor_variant(stock),'live-mask-floor':mask_floor_variant(live)}
    expected = {case:oracle(*case) for case in CASES}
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
