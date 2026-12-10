"""AI-authored source review of the stock small Mandelbrot and pi-series rows."""
from hashlib import sha256

from micro_fib_policy import SOURCES
from micro_quicksort_policy import RUST_INPUTS

MANDEL = {
    'bender':('Scalar real/imaginary update with (2*zr)*zi; accumulate the escape count while traversing the grid.'),
    'sbcl':('Same written scalar update and running reduction; the timed thunk discards its result.'),
    'julia':('Complex exponentiation on range-generated coordinates; the timer includes array materialization, not the separate test sum.'),
    'c':('Complex multiplication; fill a malloc-backed array inside the clock, reduce and free it afterward.'),
    'rust':('Complex64 powi(2); materialize a Vec, sum it, and drop it inside the measured closure.'),
}
PI = {
    'bender':'Store each sum in a one-element Bender array; return the last sum, optionally printed after timing.',
    'sbcl':'Store to a special variable after every pass; timed thunk discards the final value.',
    'julia':'Set a Ref after every pass; separate tolerance assertion and timed results discarded.',
    'c':'Store to a volatile local after every pass; check the last returned value after the sample loop.',
    'rust':'Overwrite an ordinary local sum; black_box consumes only the final returned scalar.',
}


def records(notes, classifications):
    out = {arm:{'source_sha256':SOURCES[arm][1],'timed_scope':scope} for arm,scope in notes.items()}
    baseline = out.pop('bender')
    return baseline,{arm:{**data,'classification':classifications[arm][0], 'reason':classifications[arm][1]}
                     for arm,data in out.items()}


def reviews(upstream):
    upstream = upstream.resolve(strict=True)
    pinned = {**dict(SOURCES.values()),'rust/Cargo.toml':RUST_INPUTS['rust/Cargo.toml']}
    for name,digest in pinned.items():
        path = upstream/name
        if not path.is_file() or path.resolve() != path or sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Scalar review source drift: {name}')
    result_gap = ('inequivalent-result-work','The timed array/complex path does not match the scalar running reduction.')
    mbase,mcomp = records(MANDEL,{**dict.fromkeys(('julia','c','rust'),result_gap),
        'sbcl':('timing-review-pending','Same written scalar recurrence; actual FP lowering, result observation and quiet timing remain unqualified.')})
    repeats = ('timing-review-pending','The intended series is the same, but store representation and retention of all repeats need linked/runtime evidence.')
    pbase,pcomp = records(PI,{**dict.fromkeys(('julia','c','sbcl'),repeats),
        'rust':('inequivalent-result-work','Unlike Bender, the stock loop does not write each pass to an observable container; an opaque final value does not prove recomputation.')})
    return {
        'userfunc_mandelbrot':{'grid':[21,26],'escape_limit':80,'historical_update_total':14791,
            'source_reference_pins':len(pinned),'baseline':mbase,'comparators':mcomp,
            'scope':'Start at z=c and test |z|² > 4 before each update. Historical R42 ordered-grid correctness does not establish identical FP trajectories, allocation or timed work.'},
        'iteration_pi_sum':{'passes':500,'terms_per_pass':10000,'intended_terms':5000000,
            'source_reference_pins':len(pinned),'baseline':pbase,'comparators':pcomp,
            'scope':'Ascending k=1..10000, sum reciprocal squares from zero. R47 uses shared externally loaded ranges and full outputs; that is not a stock execution census.'},
    }
