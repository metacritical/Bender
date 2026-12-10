"""AI-authored source-only review of the stock matrix and print rows."""
from hashlib import sha256

from micro_fib_policy import SOURCES
from micro_quicksort_policy import RUST_INPUTS

DEPENDENCIES = {
    **RUST_INPUTS,
    'c/randmtzig.c':'1c2c2d56781833f7ada71d811557b64e5993edc6b9f9ef95bee80a6ac2d632ba',
    'rust/src/direct_blas.rs':'1681fdfe3a80b1c073d73c866710cd859a41286597fdc1799b1f6eff01b55422',
}
STATS = {
    'bender':('Advancing default linalg stream (seed 1776); MRG32k3a/ZIGNOR.',
              'CPU linalg/map-eval with graph rewrites; returns two sample std/mean ratios, optionally printed after timing.'),
    'julia':('Advancing Julia Random stream seeded once at 1776.',
             'Column-major arrays, Gram powers via LinearAlgebra, and sample std/mean; separate two-ratio range check.'),
    'sbcl':('Process random state; cached polar normal pairs.',
            'Row-major scalar Gram and two full squarings; centered sample std/mean yields two discarded values.'),
    'c':('Local dSFMT seed 1234 and randmtzig normals.',
         'Column-major CBLAS, reused buffers and sum/squares statistics. Row-style Q assignments are read as column-major blocks [a c; b d]. Last ratio pair checked only for range.'),
    'rust':('Local MT19937-64 seed 1234 with rand_distr StandardNormal.',
            'Stock BLAS-enabled ndarray dot (not a guarantee of BLAS dispatch for every shape); sum/squares statistics and black_box pair. The direct_blas feature is separate.'),
}
MULTIPLY = {
    'bender':('Advancing default linalg uniform stream; row-major tensors.',
              'Built-in CPU linalg matmul; reads C[0,0] in the timed body. No Julia BLAS adapter in this stock source.'),
    'julia':('Advancing Julia Random uniform stream; column-major matrices.',
             'Two rand matrices and Julia LinearAlgebra product; timed result discarded.'),
    'sbcl':('Process random state; row-major specialized double vectors.',
            'Explicit i-k-j loop; also sums 1,000 indexed output entries inside the timed thunk.'),
    'c':('Advancing global dSFMT stream seeded 0; flat buffers used column-major.',
         'Direct CBLAS, input frees, nonnegative C[0] assertion and result free inside the clock.'),
    'rust':('Advancing MT19937-64 stream seeded 0.',
            'Default ndarray dot with BLAS enabled; checks C[0,0] >= 0 and drops the result inside the clock. Direct column-major CBLAS is a separate feature.'),
}
IO = {
    'bender':(1,'Explicit byte buffer, then file/write and close; check-file override exists, default /dev/null.'),
    'julia':(1,'Unix-only /dev/null row; @printf per line and closes inside the timed function.'),
    'sbcl':(1,'FORMAT per line through the output stream; with-open-file closes inside the timed function.'),
    'c':(0,'fprintf per line through stdio, with fopen and fclose inside gettimeofday.'),
    'rust':(0,'writeln! through BufWriter; drop at function return, without an explicit fallible final flush.'),
}


def matrix_row(notes, **shape):
    data = {arm:{'source_sha256':SOURCES[arm][1],'rng':rng,'timed_scope':scope}
            for arm,(rng,scope) in notes.items()}
    baseline = data.pop('bender')
    return {**shape,'baseline':baseline,'comparators':{
        arm:{**record,'classification':'inequivalent-stock-input',
             'reason':'Stock input streams and numerical paths are not matched; effective backend and thread identity are not enrolled.'}
        for arm,record in data.items()}}


def print_row(lines):
    records = {}
    for arm,(first,scope) in IO.items():
        last = first + lines - 1
        payload = ''.join(f'{i} {i+1}\n' for i in range(first,last+1)).encode('ascii')
        records[arm] = {'source_sha256':SOURCES[arm][1], 'first_line':f'{first} {first+1}',
                        'last_line':f'{last} {last+1}','expected_bytes':len(payload),
                        'expected_sha256':sha256(payload).hexdigest(),'timed_scope':scope}
    baseline = records.pop('bender')
    return {'lines':lines,'baseline':baseline,'scope':'Expected ASCII/LF bytes from the source loops; not captured stock output.',
            'comparators':{arm:{**data,'classification':'timing-review-pending' if IO[arm][0] else 'inequivalent-result-work',
                'reason':('Expected bytes agree; actual output, write/flush boundary and quiet timing still need qualification.'
                           if IO[arm][0] else 'Stock starts at zero and writes a different byte stream.')}
                for arm,data in records.items()}}


def reviews(upstream):
    upstream = upstream.resolve(strict=True)
    pinned = {**dict(SOURCES.values()),**DEPENDENCIES}
    for name,digest in pinned.items():
        path = upstream/name
        if not path.is_file() or path.resolve() != path or sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Matrix/I/O review source drift: {name}')
    rows = {'matrix_statistics':matrix_row(STATS,trials=1000,block_shape=[5,5],block_count=4),
            'matrix_multiply':matrix_row(MULTIPLY,matrix_shape=[1000,1000]),
            'print_to_file':print_row(100000)}
    return {key:{**row,'source_reference_pins':len(pinned)} for key,row in rows.items()}
