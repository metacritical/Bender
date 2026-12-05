# Native AOT calls for RNG draws and Float64 appends

On arm64 macOS, the AI-authored linked C specialization cut the unchanged
matrix-multiply row by 20% in ordinary AOT and 34% with full executors.
The program spends less time preparing the matrices. It calls the same
single-threaded ILP64 OpenBLAS, and the live JIT recorded zero entries.

| Configuration | Off (ms) | On (ms) | Faster pairs | Whole suite process, off → on (s) |
|---|---:|---:|---:|---:|
| Ordinary native AOT | 131.067 | 104.202 | 10/10 | 3.724 → 3.610 |
| Full native executors | 154.494 | 102.542 | 10/10 | 3.074 → 2.740 |
| Julia 1.13.4 | | 39.972 | | 2.248 |

These are medians of ten rotated blocks. The full-tier port is still **2.57×**
Julia's time, with different random streams and return demands. The full suite's
eight Bender results and output file matched the VM. Offline compilation
(one build per arm) took 340 → 494 ms ordinary and 1,441 → 1,372 ms full.
[Suite receipt](suite.json) includes all eight rows, block order, process times,
hashes, BLAS configuration, linked work and separate automatic JIT reports.

## What executes

A constant load preceding an original `call` or `call1` identifies a candidate
site. Each attempted draw or append checks the **actual callee**, argument
count and live operands, stack space, observer state and GC pressure. A hit
executes the original call poll before changing RNG state or writing bytes;
a pending collection at an argument push is left to the VM at that push.
Only the built-in RNG and an in-capacity, native-endian binary64 append to
a growable buffer are supported. A refusal resumes the VM at the unexecuted
instruction. The emitted code never calls an arbitrary function pointer.

Full-tier `buffer-rand!` entries fell from 24,180,918 to 180,918 over the suite
with the same native operation count; ordinary AOT also admitted the fill
loop. The [instrumented VM comparison](verification.json) observed both
helpers actually hitting, refusing and parking. The VM and native traces
were byte-identical for 234 cases and 1,268 parks, including next draw,
buffer growth, wrong arity, signed zero, callee replacement while parked,
and a collection due immediately before a push followed by an expiring call.
Release and ASan/UBSan produced the same trace digest.

The [phase diagnostic](phases.json) compared both 8 MB inputs and the full
8 MB result across VM/off/on, checked the zero destination before DGEMM, and
replayed the same buffers from Julia. Shared-input DGEMM took 39.00–39.29 ms.
Bender time outside the measured BLAS call fell from 117.94 to 64.91 ms.
These are separate diagnostic launches; don't subtract them from suite scores.

## Reproduce

```sh
make -j4 NATIVE_EXECUTORS=1
python3 -IB bench/micro/aot-parity/fill-primitives/proof.py build/fill-proof --sanitize
python3 -IB bench/micro/aot-parity/array-affine/suite.py build/fill-panel --experiment fill-primitives --blocks 10
python3 -IB bench/micro/ratios.py build/fill-panel/receipt.json --arm full-on
python3 -IB bench/micro/aot-parity/fill-primitives/phases.py build/fill-panel build/fill-phases
```

Use new output directories. `BENDER_NATIVE_FILL_PRIMITIVES=0` at AOT build
time restores prior admission and generated code. The disabled-mode golden
gate matched all 492 cases; ordinary, profiled and installed-AOT suites passed.

### Where to look on the other rows

The [warm stack samples](hotspots.json) are diagnostic. Each driver substitutes
a repetition harness for timing while retaining the vendored workload. Darwin
`sample` counts wall-clock stacks (including `kevent` waits and stop-file checks);
Julia uses its own thread-1 profiler including C frames. Neither attributes an
isolated instruction cost, and their percentages should not be subtracted.

| Row | Bender evidence beyond waits | Julia evidence |
|---|---|---|
| Fibonacci | VM dispatch and fiber frame creation | Recursive `fib` |
| Parse | VM dispatch and GC sweep | Hex formatting and integer parsing |
| Mandelbrot | `mandel` executor and polls | Float multiply and `mandel` |
| Quicksort | Partition executor and array helpers | Indexing/bounds and comparisons |
| Pi | `pisum` and fiber context switches | Integer multiply and Float64 conversion |
| Matrix statistics | Small multiply, stores and barriers | BLAS kernels; the ports have different contracts |
| Matrix multiply | DGEMM, draw and append | Mostly DGEMM |
| Print | VM, copying and formatting | Digit counting, writing and GC |

Reproduce separately from timings:
`python3 -IB bench/micro/aot-parity/hotspots.py build/fill-panel build/fill-hotspots`.
