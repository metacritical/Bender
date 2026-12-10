"""AI-authored diagnostic ledger for LRU births, reuse, and length writes."""
from qualification_runtime import replace_once

COUNTERS = '''# Diagnostic only: count operations at the original sites.
(var trace-births 0)
(var trace-reuses 0)
(var trace-length-writes 0)
'''


def instrument_node_work(source, kind):
    if kind not in ('stock','stable-length','reuse-nodes'):
        raise ValueError(f'unknown node-work diagnostic kind: {kind}')
    source = replace_once(source,'(defn make-lru',COUNTERS+'(defn make-lru')
    fresh = '(def fresh @[key value nil nil])'
    if source.count(fresh) != (2 if kind == 'stable-length' else 1):
        raise ValueError(f'{kind}: fresh-node site count changed')
    source = source.replace(fresh,fresh+'\n        (++ trace-births)')
    for code in ('(+ (lru :len) 1)','(- (lru :len) 1)'):
        anchor = f'(put lru :len {code})'
        if code.startswith('(-') and kind != 'stock':
            if anchor in source:
                raise ValueError(f'{kind}: full-cache length decrement returned')
            continue
        source = replace_once(source,anchor,f'(do {anchor} (++ trace-length-writes) lru)')
    if kind == 'reuse-nodes':
        anchor = '(put m key old)'
        source = replace_once(source,anchor,anchor+'''
        (assert (= old (table/rawget m key)))
        (++ trace-reuses)''')
    return replace_once(source,'  (print hit)',
        '  (printf "node-work %d %d %d" trace-births trace-reuses trace-length-writes)\n  (print hit)')


def expected_node_work(kind, live, evictions):
    """Every absent insert either grows occupancy or evicts exactly one key."""
    if kind == 'stock':
        return live+evictions,0,live+2*evictions
    if kind == 'stable-length':
        return live+evictions,0,live
    if kind == 'reuse-nodes':
        return live,evictions,live
    raise ValueError(f'unknown node-work diagnostic kind: {kind}')
