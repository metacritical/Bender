"""AI-authored source review for the stock warm integer round-trip row."""
from hashlib import sha256

from micro_fib_policy import SOURCES
from micro_quicksort_policy import RUST_INPUTS

PORTS = {
    'bender':('Fresh math/rng(1776), uniform double scaled by 2^32 and floored.',
              'string/format %x, lowercase Bender string', 'scan-number with radix 16',
              'Compare each round trip; return the last integer, optionally printed after timing.'),
    'julia':('Process Julia Random seeded once at 1776, rand(UInt32).',
             'string(n, base=16), lowercase Julia string', 'parse(UInt32, s, base=16)',
             'Assert each equality; return the last value, not retained by the timed wrapper.'),
    'sbcl':('Default process random state, bounded random at 2^32.',
            'write-to-string with base 16, uppercase by default', 'parse-integer with radix 16',
            'Check equality and sum all parsed integers; the timed thunk result is discarded.'),
    'c':('Process dSFMT seeded 0 once, dsfmt_gv_genrand_uint32.',
         'sprintf %x into a reused stack buffer', 'local digit loop into long, narrowed to uint32_t',
         'Assert every round trip in source; no retained parsed aggregate. Requires a build with assertions enabled.'),
    'rust':('Process MT19937-64 seeded 0 once; rand::Rng generates u32.',
            'format!("{:x}", n), allocated lowercase String', 'u32::from_str_radix with radix 16',
            'Unwrap and assert equality each iteration; no retained parsed aggregate.'),
}


def review(upstream):
    upstream = upstream.resolve(strict=True)
    sources = {**dict(SOURCES.values()),**RUST_INPUTS}
    for name,digest in sources.items():
        path = upstream/name
        if not path.is_file() or path.resolve() != path or sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Parse review source drift: {name}')
    records = {}
    for arm,(rng,formatter,parser,sink) in PORTS.items():
        divisor = 100 if arm in ('c','rust') else 1
        records[arm] = {'source_sha256':SOURCES[arm][1], 'round_trips_per_sample':1000*divisor,
                        'elapsed_divisor':divisor,'rng':rng,'formatter':formatter,'parser':parser,
                        'result_sink':sink,'timed_scope':'RNG, hexadecimal format, parse, and result checks'}
    baseline = records.pop('bender')
    comparisons = {}
    for arm,data in records.items():
        difference = (' Stock samples include 100,000 round trips and divide elapsed by 100.'
                      if data['elapsed_divisor'] != 1 else '')
        comparisons[arm] = {**data,'classification':'inequivalent-stock-input',
                            'reason':'The timed unsigned input stream is not Bender’s; allocation or result sinks can also differ.'+difference}
    return {'logical_batch':1000,'alphabet':'unsigned 32-bit hexadecimal',
            'source_reference_pins':len(sources),'baseline':baseline,'comparators':comparisons,
            'scope':'stock formatting plus parsing, not parse-only; dependency binaries and sample execution not enrolled',
            'separate_variant':'R38/R39 preloaded shared UInt32 batches and checked weighted values and hex widths. Untimed/synthetic evidence does not enroll stock or qualify a real clock.'}
