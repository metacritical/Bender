"""AI-authored source-work review of the stock warm Fibonacci row.

These are source-level observations, not dynamic call counts or timing enrollment.
R108 separately examined historical linked C/Rust loops and untimed normalized
batch outputs. No observation from those different artifacts is imported here.
"""
from hashlib import sha256

SOURCES = {
    'bender':('bender/perf.ben','e060db3dffe01dab97f5fdc3ad1bf3c72257dc699577d0414bfa6f9c2c36cc4e'),
    'julia':('julia/perf.jl','3b9f85363824195a6630ebef55b7972f2e9b81f031b67998b9b307506cb762a4'),
    'sbcl':('sbcl/perf.lisp','0d97aab7d838b39124425d31ada49926c6a165981a47488188444c785ba613e4'),
    'c':('c/perf.c','e8ef68f255cd0e0fd0032af293f93cbbba8b28349ddc9b14bb389febc4b765b8'),
    'rust':('rust/src/main.rs','52eeeb12298293cf1801be974b9d3b44477ff49ef91abb428e48e32830d7f32e'),
}
CLOCKS = {
    'bender':('os/clock :monotonic','initial untimed thunk; GC after each timed invocation',
              'last result available in the opt-in check stream'),
    'julia':('@elapsed','separate correctness assertion and one discarded @elapsed invocation; GC after the row',
             'separate assertion; timed results discarded'),
    'sbcl':('get-internal-real-time','one untimed thunk; no explicit per-sample GC',
            'timed results discarded and no stock Fibonacci result assertion'),
    'c':('gettimeofday','separate untimed correctness assertion; no explicit GC',
         'volatile runtime argument; aggregate not observed after timing in source'),
    'rust':('std::time::Instant','separate untimed correctness assertion; no explicit GC',
            'black_box argument and asserted aggregate across all timed batches'),
}


def recurrence(n):
    """Return f(n) and the number of nodes in its unoptimized source tree."""
    prior, current = (0,1),(1,1)
    for _ in range(1,n):
        prior, current = current,(prior[0]+current[0],1+prior[1]+current[1])
    return current if n else prior


def review(upstream):
    upstream = upstream.resolve(strict=True)
    records = {}
    for arm,(name,digest) in SOURCES.items():
        path = upstream/name
        if not path.is_file() or path.resolve() != path or sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Fibonacci review source drift: {name}')
        clock, warmup, result_sink = CLOCKS[arm]
        records[arm] = {'source_sha256':digest,'timed_samples':5,
                        'timed_calls_per_sample':1000 if arm in ('c','rust') else 1,
                        'statistic':'minimum sample divided by calls per sample',
                        'clock':clock,'warmup':warmup,'result_sink':result_sink}
    argument = 20
    result,nodes = recurrence(argument)
    comparators = {}
    for arm in ('julia','sbcl','c','rust'):
        batched = arm in ('c','rust')
        comparators[arm] = {**records[arm],
            'classification':'inequivalent-timing-unit' if batched else 'timing-review-pending',
            'reason':('Stock samples batch 1000 calls and amortize their clock boundary; Bender times one call.'
                       if batched else 'Same source recurrence and one-call sample, but clock resolution, result observability and matched quiet evidence are not qualified.')}
    return {'argument':argument,'result':result,'logical_nodes':nodes,'source_reference_pins':len(records),
            'baseline':records['bender'],'comparators':comparators}
