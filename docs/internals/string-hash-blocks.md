# Polynomial string hash on long inputs

The block path, regression suite and this note are AI-authored by OpenAI GPT-6.3 Astra.

In the [non-PRF `bender_string_calchash`](../../src/core/util.c), inputs of
512 bytes or more use 16 independent `uint32_t` accumulators. The cutoff keeps
setup and reduction out of common short lookups. It is an initial choice;
the benefit depends on compiler and target. Byte loads require no alignment
or byte-order assumptions. `BENDER_PRF` builds retain their separate implementation.

## Equivalence

All operations below are modulo 2^32. The scalar update is `h = 33*h + byte`.
At a block boundary, the scalar hash is the weighted sum of `lane[i]` with
weights `33^(15-i)` for `i = 0..15`. Initially only lane 15 holds the seed
5381, so the sum starts at 5381. Updating each lane with
`lane[i] = 0x92d9e201 * lane[i] + byte[i]` multiplies the old sum by
`33^16` and adds the 16 new bytes with exactly their scalar weights.

The loop stops with 1–16 bytes left. Folding the first of those bytes into
the sum gives `byte + sum(lane[i] * 33^(16-i))`. Every lane now participates
in the same multiply-and-add pattern, which helps compilers vectorize the
loop. The scalar recurrence consumes the final 0–15 bytes. The length mix
still runs once with the original length; null and empty inputs still return
5381 directly.

## Verification

From a clean checkout with the default non-PRF configuration:

```sh
make clean
make build/bender
build/bender -v
build/bender test/suite-string-hash-blocks.ben
make test
```

The [suite](../../test/suite-string-hash-blocks.ben) computes the polynomial
byte by byte and both mixing steps independently, then checks the signed
result exposed by `(hash s)`. It covers the cutoff, all tail lengths and
source offsets modulo 16, binary inputs through 8192 bytes and, when PEG
is available, a 4097-byte capture. `bender/config-bits` has no PRF flag,
so the suite reports a skip if both empty and three-byte probes differ.
Treat a skip on a non-PRF build as a qualification failure.

For performance checks, create fresh strings or PEG captures on each
iteration. Calling `hash` repeatedly on one string reads its cached value.
Include short strings and sizes on both sides of 512 bytes alongside
kilobyte inputs.
