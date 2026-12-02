# Julia's eight microbenchmarks vs Bender AOT

Latest [eight-workload panel](../matrix-index/suite-results.md): measured and
merged the short hex reader; retained the matrix port and selective admission
experiment with complete input/product checks.

AI-authored comparison under user direction. All eight ran through the normal
Julia and Bender entry points on an Apple M2 Pro. Plain `--aot` packages a
bytecode image; `--aot --native` adds native code where the emitter accepts
it. Both native columns use frame executors. The last column of times enables
the experimental scalar strips across the **entire** suite; no per-row
selection. No JIT or PGO was used by Bender.

| Workload | Julia ms | Bender VM ms | Plain AOT ms | Native AOT ms | Native AOT + strips ms | Strips − Julia ms | Strips / Julia |
|---|---:|---:|---:|---:|---:|---:|---:|
| `recursion_fibonacci` | 0.0253 | 0.519 | 0.516 | 0.541 | 0.551 | +0.526 | 21.82× |
| `parse_integers` | 0.0435 | 0.181 | 0.186 | 0.188 | 0.186 | +0.143 | 4.28× |
| `userfunc_mandelbrot` | 0.0405 | 0.500 | 0.508 | 0.193 | 0.193 | +0.152 | 4.76× |
| `recursion_quicksort` | 0.2543 | 2.121 | 2.088 | 2.312 | 2.341 | +2.087 | 9.21× |
| `iteration_pi_sum` | 4.412 | 74.321 | 74.535 | 120.016 | 9.375 | +4.963 | 2.12× |
| `matrix_statistics` | 3.216 | 835.874 | 828.023 | 467.300 | 471.324 | +468.108 | 146.56× |
| `matrix_multiply` | 39.943 | 98.031 | 97.147 | 166.700 | 170.568 | +130.625 | 4.27× |
| `print_to_file` | 5.693 | 21.987 | 21.595 | 22.447 | 22.134 | +16.441 | 3.89× |

**Timing:** median of five fresh-process minima. Each entry point discards one
warm-up and reports the minimum of five timed calls. Five sequential blocks put
each arm in every launch position once. Julia 1.13.4, Apple Clang 21, normal
Bender timeslicing; one Julia thread, OpenBLAS confirmed one thread, Accelerate
thread limit set to one. The one-minute host load ranged from 26.3 to 38.7:
these are diagnostic margins, not quiet-host qualification or a basis for
interpreting small differences between the native columns. These are the
telemetry-enabled native builds, without `--release`, using `--no-auto-pgo`.

**Whole-suite process** medians in the same column order: **2.487, 6.408,
6.377, 4.775, 4.225 seconds**. This includes startup, warm-up, timed repeats,
and the vendored driver's GC/checks. Offline builds cost 0.27 s plain, 1.36 s
native, 1.67 s native + strips on this run, excluded from execution times.
Suite process times are not the sum of the eight per-kernel minima.

**Checks:** the original Bender port's `ffi/defbind` failed at offline macro
expansion (`no ffi context found`). It now resolves the same `cblas_dgemm`
symbol and signature once at program startup. All four Bender modes, using
the **same binaries as the timing run**, matched all eight previously recorded
VM return values at round-trip precision. Each wrote exactly the expected
1,177,795 bytes for printing in a separate validation launch. Julia ran its
own assertions. These checks cover the results exposed by each port (one
selected element for quicksort and matrix multiply); they are not full-array
equivalence checks between languages. [Timings, commands, hashes, outputs and
codegen refusals](results-2026-12-01.json); [separate native work
profile](work-2026-12-01.json). The [four-language inventory](../pi-sum/README.md)
includes SBCL and Node.

## Where to spend AOT work

These are the next discriminating measurements for each workload. Only pi
sum has a matched four-language, profiled optimization experiment so far.
The native build emitted 17 frame executors and zero standalone scalar
kernels. The work counters below cover six invocations in a separate suite
launch; entries and operations are counts, not fractions of elapsed time.

| Workload and work per invocation | AOT experiment and correctness gate |
|---|---|
| **Pi sum**: 500 ordered passes over 10,000 terms | First priority. Generic native divides leave the executor on every term. Strips remove those exits; about 25,128 scheduler turns remain per call. A separate probe measured ~1.17 ms between same-fiber resumes and ~0.66 ms in exact descriptor comparisons per call, including probe overhead. Next isolate VM entry/unwind and strip re-entry. Preserve exact sum bits, interrupt PCs, peer service and timer latency. [Matched results](../pi-sum/README.md). |
| **Fibonacci**: recursively compute `fib(20)` | The emitter explicitly refused `lds` (load self). Profile recursive frame/call overhead, then test guarded direct self-calls with unboxed integer arithmetic; keep recursion, polls and overflow fallback. Check 6765 and boundary inputs. |
| **Parse integers**: 1,000 random UInt32-range values → hex text → number | No executor emitted for `parseintperf`. Time RNG, formatting and parsing independently on one shared input stream. Test a base-16 integer format/parse fast path without deleting the text round trip; compare all 1,000 values. |
| **Mandelbrot**: 21 × 26 grid, up to 80 iterations/point | Both `mandel` and its caller get executors. Julia returns a result matrix; Bender currently sums counts. Match the per-point output first; then measure call boundaries and test keeping real/imaginary doubles in registers across iterations. Check all 546 escape counts, not just the sum 14791. |
| **Quicksort**: generate and sort 5,000 floats | `sortperf` gets an executor; recursive `qsort!` does not. Separate input generation, partitioning and recursion. Test guarded contiguous numeric loads/stores plus recursive linkage; compare the entire sorted array on identical inputs, including duplicates. |
| **Matrix statistics**: 1,000 trials of four 5 × 5 normal matrices; block matrices, Gram products, powers, traces and relative standard deviations | Bender uses boxed loops for the small products; Julia uses dense matrix operations. Bender fills both trace vectors but only returns the first statistic; Julia returns two. Match inputs and both outputs, then compare unboxed contiguous small-matrix loops and BLAS at these small sizes. `matmul!` and `gram!` alone accounted for 1.76 billion native operations in the probe. |
| **Matrix multiply**: generate two 1,000 × 1,000 matrices and multiply | Julia uses OpenBLAS, Bender Accelerate here. Separate generating two million floats, preparing the destination and DGEMM. `buffer-rand!` alone had 24.18 million native entries in six invocations. Compare identical contiguous buffers on the same BLAS before changing DGEMM; test bulk typed filling and avoiding per-element zero pushes. Check the full product within a declared FP tolerance. |
| **Print**: 100,000 lines of two decimal integers to `/dev/null` | Bender builds a formatted string per line and copies it to a buffer; Julia writes through `@printf`. Separate integer conversion, allocation/copy and writes. Test formatting directly into the reusable output buffer with the same batching; require byte-for-byte equality. |

Run each candidate through the full suite to detect regressions. A faster
matrix library or a different buffering policy is worth reporting as a
library/port improvement, separately from a compiler change on identical work.

Follow-up: the [native re-entry experiment](../pi-sum/README.md#native-re-entry-reuse-only-the-immutable-opcode-check)
rechecked all eight workloads after the first runtime change guided by this
baseline. Its paired table includes the matrix multiply regression in the
first build and the corrected final comparison.

## Reproduce

On this macOS setup, build with `make NATIVE_EXECUTORS=1`. From the repo root:

```sh
python3 -I bench/micro/aot/run.py "$RUN"
BENDER_NO_PROFILE=1 BENDER_TIMESLICE=1 OPENBLAS_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1 OMP_NUM_THREADS=1 \
  "$RUN/native-strips" --work-profile "$RUN/work.json"
```

`$RUN` must be a new directory. The runner checks the archived reference from
this host; a different RNG, BLAS library or platform may require an independent
numeric-reference comparison.
