"""AI-authored diagnostic ledger for LRU births, reuse, and length writes."""
from qualification_runtime import replace_once

COUNTERS = '''# Diagnostic only: count operations at the original sites.
(var trace-births 0)
(var trace-reuses 0)
(var trace-length-writes 0)
'''


# Independent factors: (reuse node on a full miss, write occupancy on eviction).
NODE_WORK_FACTORS = {'stock':(False,True),'stable-length':(False,False),
                     'reuse-with-writes':(True,True),'reuse-nodes':(True,False)}


def factors(kind):
    if kind not in NODE_WORK_FACTORS:
        raise ValueError(f'unknown node-work diagnostic kind: {kind}')
    return NODE_WORK_FACTORS[kind]


def instrument_node_work(source, kind):
    reuse, full_writes = factors(kind)
    source = replace_once(source,'(defn make-lru',COUNTERS+'(defn make-lru')
    fresh = '(def fresh @[key value nil nil])'
    if source.count(fresh) != (2 if kind == 'stable-length' else 1):
        raise ValueError(f'{kind}: fresh-node site count changed')
    source = source.replace(fresh,fresh+'\n        (++ trace-births)')
    sites = (('+', 2 if reuse and full_writes else 1), ('-', int(full_writes)))
    for op,count in sites:
        anchor = f'(put lru :len ({op} (lru :len) 1))'
        if source.count(anchor) != count:
            raise ValueError(f'{kind}: length {op} site count changed')
        source = source.replace(anchor,f'(do {anchor} (++ trace-length-writes) lru)')
    if reuse:
        anchor = '(put m key old)'
        source = replace_once(source,anchor,anchor+'''
        (assert (= old (table/rawget m key)))
        (++ trace-reuses)''')
    return replace_once(source,'  (print hit)',
        '  (printf "node-work %d %d %d" trace-births trace-reuses trace-length-writes)\n  (print hit)')


def expected_node_work(kind, live, evictions):
    """Every absent insert either grows occupancy or evicts exactly one key."""
    reuse, full_writes = factors(kind)
    return live+(0 if reuse else evictions), evictions if reuse else 0, live+(2*evictions if full_writes else 0)
