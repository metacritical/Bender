"""AI-authored source review of the stock warm quicksort row, not a score."""
from hashlib import sha256

from micro_fib_policy import SOURCES

RUST_INPUTS = {
    'rust/src/util.rs':'d3aa9fbdd0cd765f365ae75b377df984401985bd9ab1f24c93d68dcaa34b7a1f',
    'rust/Cargo.toml':'554cd7dcb0a33ff30160a6e1faef95ca042e1b87d70c27240b9ae91c618ef160',
}
DETAILS = {
    'bender':('Fresh math/rng seeded 1776 in every invocation.',
              'Allocate a boxed array, draw, sort, and read the upper-middle result. Explicit GC is outside each sample.'),
    'julia':('Julia Random seeded 1776 once per process; earlier draws and the sortedness test advance it.',
             'Allocate via rand, draw, and sort in @elapsed. Returned array is discarded; test and post-row GC are outside.'),
    'sbcl':('Default process random state; earlier rows and warmup advance it.',
            'Allocate specialized double-float array, draw, sort, and read the upper-middle result. The thunk result is discarded.'),
    'c':('Global dSFMT state seeded 0 once, shared with earlier rows.',
         'Allocate, draw, sort, and free inside gettimeofday interval. Only the separate untimed vector is checked for sortedness.'),
    'rust':('MT19937-64 seeded 0 once, shared with earlier rows.',
            'Allocate, draw, sort, and drop the Vec inside the measured closure. Only the separate untimed vector is checked for sortedness.'),
}


def review(upstream):
    upstream = upstream.resolve(strict=True)
    sources = dict(SOURCES.values())
    sources.update(RUST_INPUTS)
    for name,digest in sources.items():
        path = upstream/name
        if not path.is_file() or path.resolve() != path or sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Quicksort review source drift: {name}')
    records = {arm:{'source_sha256':SOURCES[arm][1], 'rng':rng, 'timed_scope':scope}
               for arm,(rng,scope) in DETAILS.items()}
    baseline = records.pop('bender')
    return {'length':5000,'pivot':'lower-center','source_reference_pins':len(sources),
            'kernel':'Inclusive Hoare partition; recurse on the left and loop on the right. Julia uses one-based indices.',
            'scope':'equal source partition on common finite inputs; stock wrappers are not matched and external runtime libraries are not enrolled',
            'baseline':baseline,
            'comparators':{arm:{**data,'classification':'inequivalent-stock-input',
                                'reason':'The stock timed call includes generation of 5,000 keys, but its stream or reset policy is not Bender’s. Cleanup and result sinks also differ.'}
                           for arm,data in records.items()}}
