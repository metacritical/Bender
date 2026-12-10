"""AI-authored source-level table-work witness for the LRU benchmark.

The counters observe existing workload map sites, not table internals,
allocations, emitted native instructions, or timings. The instrumented
source is diagnostic only and is separate from the stock image.
"""
from qualification_runtime import replace_once


# Match the complete indented line for each stock or candidate insert;
# stable-length has two fresh sites and the reuse variants have one of each.
FRESH_STOCK = '      (put m key fresh)\n'
FRESH_BRANCH = '        (put m key fresh)\n'
REINSERT = '        (put m key old)\n'
FRESH_OP = '(put m key fresh)'
REINSERT_OP = '(put m key old)'
INSERTS = {
    'stock': ((FRESH_STOCK, 1),),
    'stable-length': ((FRESH_BRANCH, 2),),
    'reuse-with-writes': ((REINSERT, 1), (FRESH_BRANCH, 1)),
    'reuse-nodes': ((REINSERT, 1), (FRESH_BRANCH, 1)),
}
COUNTERS = '''# AI-authored diagnostic counters at existing workload map sites.
(var trace-table-put-hit 0)
(var trace-table-put-miss 0)
(var trace-table-get-hit 0)
(var trace-table-get-miss 0)
(var trace-table-insert 0)
(var trace-table-delete 0)

'''


def instrument_table_work(source, kind):
    """Count successful map writes and existing lookup outcomes in source."""
    if kind not in INSERTS:
        raise ValueError(f'unsupported LRU table-work variant: {kind!r}')
    inserts = INSERTS[kind]
    for operation in (FRESH_OP, REINSERT_OP):
        if source.count(operation) != sum(count for line, count in inserts if operation in line):
            raise ValueError(f'{kind}: unexpected LRU table insert sites for {operation}')

    for line, count in inserts:
        # Include the preceding newline to distinguish six from eight spaces.
        anchor = '\n' + line
        if source.count(anchor) != count:
            raise ValueError(f'{kind}: unexpected LRU table insert anchor: {line.strip()}')
        indent = line[:len(line) - len(line.lstrip())]
        source = source.replace(anchor, anchor + indent + '(++ trace-table-insert)\n')
    delete = '\n        (put m (old 0) nil)\n'
    source = replace_once(source, delete, delete + '        (++ trace-table-delete)\n')
    for action, expression in (('put', '(get m key)'), ('get', '(get (lru :map) key)')):
        lookup = f'  (def node {expression})\n'
        source = replace_once(source, lookup, lookup +
                              f'  (if node (++ trace-table-{action}-hit) (++ trace-table-{action}-miss))\n')
    source = replace_once(source, '(defn make-lru', COUNTERS + '(defn make-lru')
    return replace_once(source, '  (print hit)\n  (print missed)', '''  (printf "table-work %d %d %d %d %d %d" trace-table-put-hit trace-table-put-miss
          trace-table-get-hit trace-table-get-miss trace-table-insert trace-table-delete)
  (print hit)
  (print missed)''')
