# All eight workloads after the pi work

AI-authored experiment under user direction, Apple M2 Pro. **None of the eight
has demonstrated Julia parity.** Pi's private renewal experiment cannot be
enabled for an arbitrary suite image. All Bender rows here use the integrated
bounded scheduler, the ordinary 200-credit quantum, offline native executors
and scalar strips. The comparison never selects a different binary per row.

| Warm workload (ms) | Julia | Original Bender | Merged reader only | Experimental Bender | Experiment / Julia |
|---|---:|---:|---:|---:|---:|
| Fibonacci | 0.0245 | 0.541 | 0.546 | 0.539 | 22.00× |
| Parse integers | 0.0433 | 0.190 | 0.150 | 0.149 | 3.43× |
| Mandelbrot | 0.0407 | 0.192 | 0.192 | 0.191 | 4.70× |
| Quicksort | 0.254 | 2.325 | 2.326 | 2.315 | 9.12× |
| Pi sum | 4.380 | 8.163 | 8.079 | 8.107 | 1.85× |
| Matrix statistics | 3.135 | 457.596 | 453.914 | 440.565 | 140.53× |
| Matrix multiply, including RNG and buffer setup | 40.273 | 165.979 | 166.268 | 109.880 | 2.73× |
| Print to file | 5.764 | 21.948 | 22.063 | 22.846 | 3.96× |
| **Whole suite process (seconds)** | **2.228** | **4.054** | **4.023** | **3.626** | **1.63×** |

Medians of ten launches per arm, ten position-balanced blocks, all samples
retained. Each port discards one warm-up and reports its minimum of five warm
calls. Kernel times exclude compilation and startup; the process row includes
startup, warm-up, assertions, GC, and exit, but not the offline build. The
process total is not the sum of the minima. One Julia thread, one OpenBLAS
thread, Accelerate limited to one thread, one-minute host load 3.35–5.30.
Julia's original assertions ran. Every timed Bender binary, in the timed
configuration, separately reproduced the eight recorded VM answers and
**all 1,177,795** expected print bytes. No changes to printing.

## What earned integration

* **Hex reader:** genuine runtime/library improvement, merged on local `master`
  in `3b496974b`. Against the original suite, changing only the runtime brought
  parse from 0.190 to 0.1495 ms, faster in **10/10** blocks (paired ratio
  0.790, exploratory 95% interval 0.776–0.805). All seven other reader-only
  comparisons had intervals spanning 1. [Implementation and differential checks](../hex-scan/README.md).
* **Matrix statistics:** in the [first, four-arm screen](row-panel.json),
  changing only the source-level index arithmetic took 452.519 → 430.854 ms
  (ratio 0.954, 0.947–0.962, faster 8/8). But matrix multiply in the same
  rebuilt executable slowed 167.156 → 172.470 ms (ratio 1.042,
  1.019–1.065). Its kernel source and emitted executor bodies had not changed.
  This is a linked-image effect of unresolved cause, not proof that multiply
  executes the changed matrix-statistics helpers.
* **Native admission:** the work counters pointed out that two buffer-fill
  functions were repeatedly re-entering native code for very little work.
  We tested a single startup decision for the whole run: leave `buffer-rand!`
  and `randmatmul` to the VM; their ordinary C primitives and `cblas_dgemm`
  still run. Everything else keeps its prior admission. Switching **that same
  executable** from all-native-eligible to selective cut the multiply row
  **170.229 → 109.880 ms** (ratio **0.638**, 0.626–0.651, faster **10/10**).
  Full-suite native entries fell from 35,487,976 to 5,276,884; this is a case
  where *more* interpreted dispatches won. Disabling only the registry cache
  in an initial witness was insufficient: explicit image attachment still
  ran both executors. The retained build skips both attachment routes and
  verified both explicit refusals in the [counter witness](admission-profile.json).
* **Disposition:** retain the validated matrix changes and selection as an
  opt-in reproducible suite experiment on `master`. Combined whole-process
  time improved in **10/10** blocks (ratio 0.892, 0.879–0.905). Printing in
  the combined image was **3.6% slower than the original** (paired interval
  1.011–1.061); switching admission alone did not resolve a printing difference.
  Do not make a two-function benchmark-derived list the compiler default.

## Numerical and workload comparability

* The matrix statistics changes retained call/backedge counts, the input RNG
  sequence, FP order and both vectors ([native and helper checks](README.md#checks)).
  A separate check fed Julia **the same 100,000 binary64 normal variates**
  from the Bender port. For each of 1,000 trials Julia independently computed
  the two dense products/powers/traces. The largest relative errors against
  Bender were **5.24e-16 and 6.52e-16**; the two derived statistics agreed
  within 6.03e-16. All recorded inputs, both trace vectors and both statistics
  were bit-identical between Bender ports. The timed Bender port still reports
  only the first statistic, Julia both; the timed languages also use different
  RNGs. [Cross-language receipt](shared-input-check.json).
* For the matrix-multiply admission switch, a separate forwarding witness
  recorded both **entire** million-element inputs, verified every byte of
  the initially zero output, called the same Accelerate DGEMM, and recorded
  the **entire** million-element product. The 24,000,000 recorded bytes
  matched across modes. Julia used OpenBLAS rather than Accelerate: 2.73×
  is the gap between complete ports, not an estimate for DGEMM alone.
  [DGEMM receipt](dgemm-check.json).
  The [follow-up phase measurement](dgemm-phases.md) found ~94% of Bender's
  ordinary time outside DGEMM and no resolved gap on shared, preallocated
  inputs with the same BLAS backend.
* Mandelbrot's Julia result is a matrix, Bender's a sum. Julia quicksort and
  Bender quicksort use different random streams. See the [per-workload work
  inventory](../aot/README.md#where-to-spend-aot-work) and [actual Julia
  representation checks](../julia-codegen/README.md). The [million-fiber
  wave](../trampoline-wave-screen/README.md) is a separate concurrency test.

**Next target:** matrix statistics dominates absolute time even after the
index change. Test a contiguous `Float64` implementation of the 20×20 and
10×10 products separately from matrix construction and normal generation.
Keep the shared-input/per-trial checks and interrupt service as gates. For
compiler admission, use measured entry/exit costs and validate a policy on
held-out programs before treating it as general.

## Reproduce

1. Run the [two-image build](README.md#build-and-verify), keeping its pinned
   pre-reader `opt.a`. Build the reader revision in a separate checkout with
   `make -j4 NATIVE_EXECUTORS=1 ROOT_TURN_REUSE=1`. Set `I` to the two-image
   output directory, `A` to the new `build/libbender.a`, and `VM` to the
   known executor-enabled tool VM. Actual inputs are hashed in
   [build-2026-12-02.json](build-2026-12-02.json) and [combined-link.json](combined-link.json).
2. Relink each old image against the new archive, without re-emitting it:

   ```sh
   for arm in baseline candidate; do
     cc -O3 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off \
       -DBENDER_AOT_NATIVE_INIT -Ibuild -Isrc/include "$I/$arm.c" \
       "$I/$arm-native/native.c" "$A" -lm -lpthread -o "$I/$arm-reader"
   done
   python3 -I bench/micro/aot/suite-screen.py "$I/baseline" "$I/candidate" \
     "$I/row-panel" --combined "$I/candidate-reader"
   python3 -I bench/micro/matrix-index/admission.py "$I" "$A" --output "$I/selection"
   python3 -I bench/micro/aot/suite-screen.py "$I/baseline-reader" "$I/selection/select" \
     "$I/final-panel" --combined "$I/selection/select" --admission --original "$I/baseline"
   python3 -I bench/micro/matrix-index/check-dgemm.py "$I" "$I/selection" "$A" "$VM"
   python3 -I bench/micro/aot/check-matrix-statistics.py bench/micro/upstream/bender/perf.ben \
     "$I/perf.ben" "$I/shared-matrix"
   ```

3. [Final raw timing blocks, launch order, binary hashes and outputs](admission-panel.json).
   `original` = unchanged port/old archive; `baseline` = unchanged port/new
   reader; `candidate` = row offsets/new reader/all registrations; `combined` =
   same executable with two explicit refusals. Pooled results from different
   panels were not used for this table.
