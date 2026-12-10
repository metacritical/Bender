"""AI-authored diagnostics for LRU node births and actual eviction reuse."""
from qualification_runtime import replace_once

COUNTERS = '''# Diagnostic only: count fresh nodes and verify the evicted identity.
(var trace-births 0)
(var trace-reuses 0)
'''


def instrument_reuse(source):
    source = replace_once(source,'(defn make-lru',COUNTERS+'(defn make-lru')
    source = replace_once(source,'(def fresh @[key value nil nil])',
        '(def fresh @[key value nil nil])\n        (++ trace-births)')
    anchor = '(put m key old)'
    source = replace_once(source,anchor,anchor+'''
        (assert (= old (table/rawget m key)))
        (++ trace-reuses)''')
    return replace_once(source,'  (print hit)',
        '  (printf "node-reuse %d %d" trace-births trace-reuses)\n  (print hit)')
