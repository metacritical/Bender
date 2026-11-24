# Independent adversarial review: synthetic TTFX P1 exact oracle

AI-authored independent review under user direction. Scope: `bench/ttfx-kernels/p1_oracle.py`, its tests and `docs/internals/ttfx-p1-exact-oracle-results.md`; not a review of cross-language implementations or benchmark equivalence.

## Verdict: GO for committing the oracle, tests and report

No correctness defect was found within the documented proposed contract. This is not a proof over all inputs, agreement on the proposed contract, or a GO for benchmark equivalence, fixture consumption, or performance claims. Compiler operation ordering, floating environment, subnormal treatment, and per-run cross-language validation remain unverified.

## Independent reasoning

* `value` rejects non-integer/bool, out-of-word-range, nonfinite, and negative nonzero words; it accepts both zero encodings and decodes each finite nonnegative word as its exact rational value. Exponent scaling matches `significand * 2^(exp-1075)` for normals and `fraction * 2^-1074` for subnormals. `out_quad` independently rejects positive values above one.
* `round_even` uses integer quotient and remainder, advancing only above half or on an odd lower integer at an exact half. This is nearest, ties-to-even.
* Below the minimum normal, spacing is exactly 2^-1074; integer quantization correctly permits both zero and the carry to the minimum normal at the midpoint. In the normal branch, the bit-length estimate corrected by a rational comparison is floor(log2(x)); quantization to 53 significant bits and a 2^53 carry correctly cover binade transitions and the endpoint 1. All operands are nonnegative and bounded by one, so overflow, negative rounding and infinities are outside this encoder's contract.
* The code decodes after each encoding, so it rounds `1-p`, then `a*a`, then `1-b`, not an algebraically equivalent single expression. Exact rational zero is encoded as positive zero; for negative-zero input, `1-(-0)` is exactly +1 and the final result is +0, consistent with the specified nearest mode. The smallest positive subnormal rounds away in the first subtraction, unlike the single-rounded polynomial.

## Checks performed

* `python3 -m unittest discover -s bench/ttfx-kernels -v`: all four tests passed on Python 3.14.2.
* An independently written temporary in-memory checker decoded words separately and selected nearest values by binary search over ordered positive binary64 encodings, comparing exact rational distances and choosing the even word on ties. It checked 1,562 exact rational cases, including endpoint, subnormal/normal transitions, midpoints and quarter-points, and deterministic random ratios, against `encode`. It independently staged 513 input words (boundary inputs and deterministic random words), matching `out_quad`. The check is independent algorithmic corroboration, not an exhaustive proof.
* As additional support only, the same rationals were compared with `float(Fraction)` and the staged cases with separate Python float operations. On this Darwin process `sys.float_info.rounds == 1` and `fegetround() == 0` (the platform's FE_TONEAREST); these observations are not a proof of Python behavior or a validation of another runtime or mode.
* Independently applied the binary-search encoder to the exact dyadic polynomial `k*(16-k)/64`, valid here because all grid intermediates are exactly representable. The ordered words were:

```text
0000000000000000 3fce000000000000 3fdc000000000000
3fe3800000000000 3fe8000000000000 3feb800000000000
3fee000000000000 3fef800000000000 3ff0000000000000
```

  SHA-256 of their 72 concatenated big-endian bytes is `19a7db9c3a1c60fda9bd47201740560e469fa3a5ce099e3182569b1fd2ac2536`, matching the report and CLI. The CLI prints two labeled text lines, not those raw 72 bytes; an extra CLI argument produces usage and exits 1. Consumers must compare all nine raw words, not CLI stdout or only the digest.

## Remaining limitations

The existing tests exercise representative ties and boundaries rather than every rounding interval or bit pattern. Random checks add evidence, not completeness. The grid alone cannot discriminate all incorrect staged implementations; non-grid cases and deliberate wrong-rounding/configuration failures are prerequisites to future cross-language conformance claims. No runtime or sibling implementation was modified or validated in this review.
