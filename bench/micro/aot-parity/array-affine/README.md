# Bounded affine array updates in native AOT

This AI-authored C strip specializes the inner loop of the unchanged vendored
`matmul!` on arm64 macOS. It is enabled by default in native AOT; set
`BENDER_NATIVE_ARRAY_AFFINE=0` at emission to use the previous executor
selection and code. The matcher uses original opcode words, slot
relationships and branch targets, independent of function names, profiles
and benchmark sizes.

The strip proves both array extents and exact integer row/column bounds once
at the loop header. The integer guard inspects the bits directly so even a
refused input leaves the floating-point status intact. The strip reads
elements in bytecode order, performs a separate
binary64 multiply and add, and commits each store through the existing
in-range overwrite, barrier and collection helper. The destination and
source may alias: there is no cached element, deferred write, or assumption
that they occupy distinct storage.

Both callable reads and the backward jump retain their original polls and
live frame slots. A mixed right element exits at multiply; a mixed left
element exits at add after the second read and the multiply. A nonfinite
arithmetic result is published before leaving at the following instruction.
A store that triggers collection exits at the successor and reacquires any
array storage on the next strip entry.

## Results

The initial opt-in comparison used eight interleaved pairs on arm64 macOS,
with native telemetry off and no live JIT. The full-tier comparison links
the same bytecode image and executor descriptors on both sides. In ordinary
AOT, enabling the strip also admits `matmul!` to the executor tier.

| AOT configuration | Workload | Off | On | Paired on/off | Wins |
|---|---|---:|---:|---:|---:|
| Full executor tier | `matmul!`, 20 × 20 | 155.5 µs | 111.0 µs | 0.712 | 8/8 |
| Full executor tier | `randmatstat(1000)` | 429.8 ms | 327.9 ms | 0.759 | 8/8 |
| Ordinary | `matmul!`, 20 × 20 | 343.0 µs | 112.5 µs | 0.338 | 8/8 |
| Ordinary | `randmatstat(1000)` | 926.4 ms | 394.6 ms | 0.423 | 8/8 |

The [timing receipt](timing.json) keeps every sample and the separate process
clock. The differential matched 706 cases and 10,268 paused snapshots,
including all three poll PCs and 166 collections following a native store.
ASan and UBSan produced the same trace.

After the floating-point guard fix, the [five-block default-on suite screen](suite-timing.json)
confirmed the gain in the complete unchanged program:

| AOT configuration | Matrix statistics off | Default on | Paired on/off | Wins |
|---|---:|---:|---:|---:|
| Ordinary | 914.0 ms | 389.3 ms | 0.423 | 5/5 |
| Full executor tier | 426.3 ms | 324.4 ms | 0.752 | 5/5 |

All eight Bender results and the complete print file matched the VM. The
separate audits found zero runtime JIT compilations and entries. The same-host
Julia ports were faster on all eight rows; the geometric mean for Bender's
full executor arm was 5.99× Julia's time. Matrix statistics and DGEMM use
the contracts described below. Ordinary, installed AOT and profiled suites
passed with the strip enabled, and the 492-case emitted-code golden check
was byte-identical in both default and array-read-off modes.

## Reproduce

With `make NATIVE_EXECUTORS=1` built on arm64 macOS:

```sh
python3 -IB bench/micro/aot-parity/array-affine/run.py build/affine-check
python3 -IB bench/micro/aot-parity/array-affine/run.py build/affine-sanitized --sanitize
python3 -IB bench/micro/aot-parity/array-affine/run.py build/affine-timed --blocks 8
```

The VM and native proof runs compare every array element bit-for-bit and every
suspended frame and poll balance. The cases include aliasing, growth and
short-input fallback, mixed types, nonfinite values, arithmetic overflow,
nondefault FP mode, collection pressure, and a backing-array change after a
park. The steady-state application bodies are linked without proof hooks.
The timing runner alternates focused A/B pairs, records process time separately,
and checks the scalar `randmatstat-loops(1000)` result against the VM. The
timing receipt retains the historical `randmatstat` row name.

The full-suite transfer screen uses the unchanged vendored Bender and Julia
ports. The small CBLAS adapter forwards Bender's call to the same single-threaded
ILP64 OpenBLAS library Julia uses. Both DGEMM calls write a full matrix; their
RNGs and returned values differ. In matrix statistics Julia uses BLAS and
returns two statistics, while the Bender port uses ordered scalar loops and
returns one. The panel reports these port timings with those differences.

```sh
python3 -IB bench/micro/aot-parity/array-affine/suite.py build/affine-suite
python3 -IB bench/micro/ratios.py build/affine-suite/receipt.json --arm full-on
```
