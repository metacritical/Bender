# Ordered small-matrix library experiment

This AI-authored port is an explicit library call, not a transparent compiler
optimization. It affects only the generated `matrix_statistics` port. The
canonical source, default builds, ABI, `randn!`, and the 1,000×1,000 BLAS
benchmark are unchanged. `small.py` exports `transform(source: str) -> str`
for either canonical or row-offset `perf.ben`. It does not depend on the
independent matrix fill transform.

The two packed input blocks and the Gram, square and fourth-power matrices
use existing `:f64` tvecs. Each output starts at `+0.0` and accumulates in
ascending `k` order with distinct binary64 multiplication and addition. The
matmul changes the interleaving of independent output cells, not any cell's
accumulation order. Both Gram triangles, both powers and both 1,000-element
trace vectors are still computed in full. The public benchmark still
returns only the first vector's coefficient of variation.

The native module accepts exact-size, contiguous `:f64` tvecs with sides
1–20 and rejects destinations that share storage with an input. Callers
must not mutate the inputs or destination between steps. This port preserves
the benchmark's finite binary64 results; it is not a promise about NaN
payloads, FP exception flags, or aliased array helper behavior.

A C call returns after at most 128 multiply/add pairs, or sooner if the
existing VM poll budget or an interrupt requires it. The kernel checks poll
room at least every 20 products and charges one existing inner-loop poll per
product. A cursor and the destination hold partial work, including a partial
dot product if necessary. The next ordinary Bender call or loop backedge
delivers a pending interpreter interrupt or takes the usual quantum yield;
the module never enters the scheduler from C, changes its settings, or
retains raw tvec pointers across calls. This preserves peer service under
normal timeslicing, not an identical trace of scheduler turns.

## Build and verify

From the repository root, with `build/bender` available:

```sh
python3 -B bench/micro/aot-parity/small.py --build-module "$PWD/build/small.so"
export BENDER_SMALL_MATRIX_MODULE="$PWD/build/small.so"
python3 -B bench/micro/aot-parity/small_check.py build/small-proof --module "$BENDER_SMALL_MATRIX_MODULE"
python3 -B bench/micro/aot-parity/small_blas.py build/small-proof/canonical.bin
```

The separate native-module build helper uses a POSIX C compiler, disables
FP contraction and fast math, and does not rebuild the host. Use the same
checkout and Bender configuration as the host: the module uses the existing
internal tvec layout and is not a distributable ABI. For AOT on Darwin or
Linux, export the executable's Bender symbols with `-rdynamic`; the image
loads the module at runtime, so do not link the module into the image.
The small check can also build its own module if `--module` is omitted.

The AI-authored exact check compares 14,017 binary records across the
canonical and row-offset helpers and both transformed versions on the
same seeded Bender input stream: all four input matrices, both packed
blocks, each of the six complete products, the normal cache and serialized
RNG state per trial, both trace vectors and their statistics, and signed
zero, cancellation and separately rounded multiplication witnesses.
It also checks that a queued peer observes and interrupts an unfinished
20×20 product and that resuming produces all 400 exact outputs.

On arm64 Darwin, all four traces matched (SHA-256
`e864111203e9034c5ecec0fc0d399a1f23955b29971c6125f4cb57343764793c`).
A plain AOT image of the instrumented candidate produced the same bytes.
This digest reports one host's evidence, not an expected cross-platform
digest for `math/log` and `math/sqrt`.

`small_blas.py` is a separate, **unscored numerical diagnostic**. It sends
the same operands as the ordered loop to DGEMM at each stage, without
feeding rounded BLAS outputs into subsequent stages. On this host,
Accelerate differed in 642,151 of 1,500,000 output bit patterns; the largest
absolute error was `9.31322575e-10` in fourth-power outputs. There are no
timings or performance claims in this check.

The [unscored attribution runner](small-diagnostic.md) compares the original
and two metered tiled kernels without changing this default module build.
