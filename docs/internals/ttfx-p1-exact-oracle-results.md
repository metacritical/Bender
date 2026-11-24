# Synthetic TTFX P1 exact oracle results

AI-authored analysis and oracle under user direction; not a performance benchmark or runtime change. This implements the *proposed*, not yet agreed, P1 contract from `ttfx-fixture-repair-plan.md`. The sibling `/Users/pankajdoharey/Development/Projects/ML/ttfx` was inspected read-only at HEAD `1280a96d4e48f22e121966d300a6981e79892c96`; its pre-existing modified and untracked files remain outside this work. Its Bender and SBCL easing sources both spell out_quad as `1 - (1-p)*(1-p)`; neither establishes this synthetic workload or compiler semantics.

## Contract

Input is a binary64 bit pattern denoting a finite number in [0,1], including either signed zero; other bit patterns are rejected. Zero, including negative zero, yields positive zero. Exact operations in order, with IEEE 754 binary64 round-to-nearest ties-to-even after **each** operation: `a = 1.0 - p`, `b = a * a`, `y = 1.0 - b`. No reassociation, fused operation, extended intermediates, flush-to-zero or alternate rounding mode. The published ordered fixture is nine inputs `p=k/8`, k=0 through 8 once each. Serialize each output as exactly eight big-endian bytes, concatenated, with no delimiters, newline, or header. No checksum substitutes for comparison of all nine words. This is distinct from stdout of the tool, which prints labeled hex and hash lines.

Output bytes, hex (72 bytes):

```text
00000000000000003fce0000000000003fdc0000000000003fe38000000000003fe80000000000003feb8000000000003fee0000000000003fef8000000000003ff0000000000000
```

SHA-256 over those 72 bytes: `19a7db9c3a1c60fda9bd47201740560e469fa3a5ce099e3182569b1fd2ac2536`.

## Method and evidence

`bench/ttfx-kernels/p1_oracle.py` uses only arbitrary-precision integers and `fractions.Fraction`, including explicit ties-to-even quantization after each operation; it does not depend on host floating-point mode, compiler flags or hardware floating arithmetic. The dyadic grid additionally checks the independent exact rational polynomial `k*(16-k)/64` against the plan's frozen words. This polynomial is valid as an independent check for this grid only, not a substitute for the specified intermediate rounding: input bit pattern `0000000000000001` yields zero by the staged contract but `0000000000000002` by single-rounded polynomial evaluation.

`python3 -m unittest discover -s bench/ttfx-kernels -v` on Python 3.14.2: four tests passed. They cover the nine plan vectors, serialization, deliberate one-bit corruption, signed zero, smallest subnormal, one, above-one, negative, infinities, NaN, malformed word bounds, normal/subnormal and tie rounding, and the staged-vs-polynomial counterexample. `python3 bench/ttfx-kernels/p1_oracle.py` produced the bytes and hash above. These are agent-generated tests, not independent review or proof of all bit patterns. The rounding algorithm is integer based; changing the process rounding mode does not exercise a floating implementation and is not claimed as an environment-failure test.

No Bender/SBCL kernel or timing harness is included: their actual compiler operation order, floating environment, optimization flags and handling of subnormals have not been validated. Before using either as a benchmark, independently review the oracle, validate rounding mode and compiler configuration with a deliberate wrong-mode/configuration failure, validate every output including non-grid cases and injected one-bit mismatch, and compare every timed run to the oracle. A grid alone cannot establish general conformance. Define repetitions and observable consumption separately, and do not infer `in_out_quad`, pow/libm, tracker, or sequence semantics from this fixture. No speed or cross-runtime equivalence claim follows.
