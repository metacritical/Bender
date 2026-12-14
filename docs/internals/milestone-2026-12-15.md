# Milestone benchmark — 2026-12-15 (P10 Phase C step 4 / SA Stage 3a)

AI-authored report under user direction. Tip measured `50e0cd8fa`
(master `cd6d53e9a..50e0cd8fa` fast-forward). Panel:
`python3 -IB bench/micro/panel/run.py --langs julia,sbcl,bender-aot-native,bender-aot-native-jit,bender-aot-native-pgo --suites eight-row,extended --blocks 10 --no-build-bender --out build/milestone-20261215`.
Receipts: `build/milestone-20261215/results.json`, `table.md`
(scratch, not committed). **Host was not quiet** (load avg ~12, ~42% idle):
wall-time rows are same-host diagnostics; the gated merit metric remains
instructions retired, measured separately in the P10 notes.

## Eight-row (median ms, 10 blocks, warm rows)

| row | julia | native | native-jit | native-pgo | sbcl | native/julia |
|---|---:|---:|---:|---:|---:|---:|
| recursion_fibonacci | 0.025 | 0.033 | 0.034 | 0.034 | 0.042 | 1.304 |
| parse_integers | 0.044 | 0.067 | 0.067 | 0.067 | 0.088 | 1.496 |
| userfunc_mandelbrot | 0.042 | 0.048 | 0.048 | 0.048 | 0.049 | 1.149 |
| recursion_quicksort | 0.264 | 0.359 | 0.365 | 0.369 | 0.326 | 1.364 |
| iteration_pi_sum | 4.513 | 4.606 | 4.531 | 4.562 | 4.532 | 1.020 |
| matrix_statistics | 3.297 | 3.983 | 3.954 | 3.987 | 143.702 | 1.208 |
| matrix_multiply | 41.965 | 92.359 | 92.301 | 91.490 | 6249.710 | 2.201 |
| print_to_file | 5.731 | 5.194 | 5.034 | 5.239 | 6.421 | **0.906** |

Geomean vs Julia: native **1.287×**, native-jit **1.283×**,
draft native-pgo **1.294×**, SBCL **3.687×**. Native is faster than
SBCL on six rows; SBCL leads on quicksort and pi sum. Native is
faster than Julia on print, and matrix multiply is the only native
row above 1.5× Julia. The stock Bender matrix port uses its CPU
linalg path; BLAS, RNG and result-demand differences limit matrix
comparability. The draft PGO builder used different basenames
and cache settings for observations and rebuild and did not verify
replay or publication. Its historical column does not establish a
trained image or a PGO effect.

## Extended (median ms, whole process incl. startup)

| benchmark | julia | sbcl | native | native-jit |
|---|---:|---:|---:|---:|
| binarytrees | 238.1 | 402.1 | 868.4 | 868.3 |
| coro-prime-sieve | 34738.4 | 41.4 | 221.8 | 217.0 |
| fannkuch-redux | 457.5 | — | 630.8 | 625.8 |
| json-serde | 1129.2 | 359.6 | 896.0 | 903.1 |
| lru | 888.4 | 1079.9 | 5379.5 | 5359.4 |
| merkletrees | 430.0 | 226.5 | 1062.8 | 1063.2 |
| nbody | 807.1 | 473.2 | 1278.1 | 1275.2 |
| nsieve | 566.9 | 969.3 | 631.4 | 640.4 |
| opensimplex | 693.5 | 453.0 | 350.7 | 350.2 |
| sha256 | 686.5 | 423.7 | 1372.2 | 1379.9 |
| spectral-norm | 561.4 | — | 365.0 | 363.1 |

Geomean vs Julia (11 rows): native **0.928×**, native-jit **0.927×**
(dominated by coro-prime-sieve, where Julia takes ~35 s). Excluding
that single row: native **1.528×**, native-jit **1.529×**, sbcl
**0.782×** (8 comparable rows). Bender wins 4 rows (coro-prime-sieve,
json-serde, opensimplex, spectral-norm); SBCL leads on the
allocation/hash-shaped rows — the S2/Stage-3 consumer work targets
exactly those. PGO column is eight-row only at P8 (extended skips it
until per-entry training exists).

## Instruction-retired gates at this milestone (P10)

From `docs/internals/pgo-cheap-profiling.md` and its probes:
binarytrees AOT profiled overhead +302% → **+70%** (52.4 G →
22.7 G; unprofiled 13.4 G), interpreted +74% → +52%; lru AOT
+96% → **+48%** (177.8 G → 135.0 G). Exact profile fields
(calls/param masks/signatures) still need end-to-end decision
comparison; sampled fields scaled as documented. Golden 542 cases
byte-identical; targeted PGO and recorder suites passed. The positive
`suite-native-known-call.sh` check confirmed a real profile row was created.

## Open work toward parity

S2 powerset completion → Stage-3 consumer switches (Tier-A selection
gated on T2-fix), P10 Phase C step 5 (inline/helper/alias/region
lifts), P6 C-PGO, P3 JIT profile reads, P5 unboxing/inlining,
P7 shared facts sidecar, P4 deopt (blocked on Goose #9), P9
SBCL/Stalin comparison (SBCL now tracked in the panel).

## Follow-up: verified PGO and matrix contracts

The AI-authored panel repair (`c85b5a348`) pairs native PGO with the
hard no-JIT cold build. The smoke run recorded two observations with
the same binary and cache, published one replayable workload, and
installed the image only after the interpreter and candidate emitted
identical 7,067,134-byte stdout streams. With collection suppressed,
an explicitly requested PGO arm failed without timing an untrained
image. A subsequent rebuild reused that workload and re-passed replay
with the manifest unchanged. The extended suite still has no PGO column.

Five alternating whole-process instruction/RSS pairs of the ordinary
eight-row invocation gave **23.371 G / 47.92 MiB** cold and
**23.414 G / 49.28 MiB** trained: +0.18% instructions and +2.84% RSS.
The two images also produced identical replay stdout. This training
run establishes a working PGO column and shows no merit gain. See
`build/p10-merit/p8-cold-v-trained.json` in the task worktree.

The current stock matrix port uses ordered CPU linalg. In a separate
warm-phase diagnostic at the same runtime tip, Bender's median input
generation took 7.27 ms and product plus first-cell read took 114.76 ms;
Julia's were 0.97 and 45.28 ms. The host was under load and stock RNG
streams differ. The multiply phase accounts for most of this observed
gap. The historical shared-OpenBLAS diagnostic used a different path.

A second diagnostic used the same two prebuilt 1000×1000 Float64
operands in both languages. Bender's exact CPU product and a Julia
non-fused increasing-`k` left fold emitted byte-identical 8,000,000-byte
results. Julia BLAS used a different accumulation order (maximum scaled
error `4.08e-15` against the exact result). The diagnostic establishes
the numerical distinction between the stock contracts.

Receipts under `/private/tmp/bender-pgo-panel/build/`: `p8-smoke-stdout/`,
`p8-no-evidence-both/`, `matrix-stock-*.csv`, and `matrix-matched-*.csv`.
The shared-input SHA-256 is
`6877ade4f36e1735e73da3e99cab08257cebfb2f6940b36921e44c0651054edf`;
the exact product SHA-256 is
`6cb96c927a2c4a9a863023da4121da6d44e16a0f8d158806d77cfd2d55bab3fc`.

An AI-authored path probe at runtime `b030c67fd` repeated the matched
Float64 product six times. The existing `la-k44` vector kernel at
original PC 45 recorded **375,000 calls and 375,000,000 vector-kernel
loop iterations**, with zero strip entry refusals or interrupts.
Each loop iteration performs 16 separate multiply/add pairs across
independent output cells; the counts cover all six full products.
The full output still matched the exact product hash above. The
matched multiply already reaches the vector kernel, which makes
ordered-kernel throughput the next thing to measure. This was an
instrumented check, separate from wall-time measurement. Counter receipt:
`/private/tmp/bender-pgo-admission/build/receiver-matrix-probe/strip-counters.log`.

Five alternating shared-input runs with the same generated image
compared the normal `-O2` runtime with a scratch Clang `-O3` runtime.
Every Float64 output matched byte-for-byte. Whole-process instructions
were 10.290 G → 10.247 G (−0.42%) and peak RSS was 82.00 → 82.12 MiB.
This does not justify changing the global compiler flag. The C
artifacts were cleared; instruction data and vector disassembly remain
in `/private/tmp/bender-pgo-admission/build/receiver-matrix-o3/`.

## Follow-up panel: five rotated blocks with Rust

The AI-authored rerun used the repaired panel and the `83d2ec789`
runtime build. The runner reports the checkout tip at the time of each
suite, so the extended labels show the later `decddb885`; the archive
was reused without rebuilding. All selected eight-row arms ran five
blocks. All 53 enrolled extended entries passed their check-size run
and five benchmark-size output checks; two multi-threaded SBCL ports
were skipped. The eight-row PGO arm published its replay manifest and
installed the parity-checked image. Raw receipt:
`/private/tmp/bender-pgo-panel/build/p8-milestone/results.json`.

Wall medians below are busy-host diagnostics. The largest within-row
max/min spread for Julia was 6.73× and for Bender native was 4.89×, both
on matrix multiply. Use the separate instruction/RSS pairs to judge
the PGO effect. JIT-enabled labels describe configuration; these timed
samples did not collect live entry counters.

### Eight-row warm medians (ms)

| Row | Julia | SBCL | Rust | Bender native | Bender native, JIT enabled | Bender verified PGO |
|---|---:|---:|---:|---:|---:|---:|
| Fibonacci | 0.0265 | 0.0420 | 0.0199 | 0.0340 | 0.0350 | 0.0370 |
| Parse integers | 0.0458 | 0.0900 | 0.0329 | 0.0690 | 0.0700 | 0.0720 |
| Mandelbrot | 0.0423 | 0.0490 | 0.0404 | 0.0490 | 0.0510 | 0.0500 |
| Quicksort | 0.2676 | 0.3310 | 0.2652 | 0.4190 | 0.4380 | 0.3720 |
| Pi sum | 5.216 | 4.663 | 4.823 | 5.364 | 5.235 | 4.670 |
| Matrix statistics | 6.324 | 262.7 | 2.881 | 4.517 | 4.461 | 5.724 |
| Matrix multiply | 52.119 | 15056.0 | 67.528 | 168.2 | 140.4 | 170.4 |
| Print to file | 7.221 | 6.634 | 2.879 | 5.237 | 6.367 | 9.870 |
| **Geomean vs Julia** | **1.000×** | **3.806×** | **0.760×** | **1.252×** | **1.269×** | **1.379×** |

Native Bender was **1.647×** Rust across the eight measured ports.
The native rows above 1.5× Julia were parse integers (1.507×),
quicksort (1.566×), and matrix multiply (3.227×), using ratios of
medians. Their median within-block ratios were 1.500×, 1.538×, and
2.120×. Native print was faster in three of five paired blocks.
The stock parse
row includes random generation, formatting, parsing and round-trip
checks; it uses different UInt32 streams, and Rust batches more work
per clock interval. Stock quicksort includes generation of different
5,000-element inputs and differs in result demand. Its
`qsort!` body has no Tier-B executor in this build, although the
`sortperf` wrapper does. The shared-input hex and signed-zero sort
correctness tests passed across Bender, C, Rust, Julia and SBCL;
those separate tests do not qualify the stock wall ratios. The
Float64 matrix phase and exact-order comparison are above.

In a separate instrumented hard no-JIT launch,
`parseintperf` recorded 126,048 native operations and six VM exits;
`sortperf` recorded 210,096 native operations and `qsort!` had no
admitted executor. This attributes Bender path coverage without using
the instrumented timings. Counter receipt: `build/p8-milestone/counters/work.json`
in the task worktree.

### Extended whole-process medians (ms)

| Workload | Julia | SBCL | Rust | Bender native | Bender native, JIT enabled |
|---|---:|---:|---:|---:|---:|
| binarytrees | 802 | 584 | 401 | 1047 | 1085 |
| coro-prime-sieve | 41067 | 57.3 | 240 | 280 | 244 |
| fannkuch-redux | 747 | — | 181 | 733 | 737 |
| json-serde | 1175 | 395 | 136 | 949 | 973 |
| lru | 1319 | 1270 | 588 | 5849 | 5711 |
| merkletrees | 705 | 309 | 386 | 1317 | 1230 |
| nbody | 1291 | 547 | 306 | 1639 | 1443 |
| nsieve | 845 | 1187 | 454 | 755 | 854 |
| opensimplex | 858 | 482 | 228 | 397 | 359 |
| sha256 | 700 | 429 | 235 | 1438 | 1462 |
| spectral-norm | 720 | — | 321 | 431 | 419 |
| **Geomean vs Julia** | **1.000×** | **0.314× (9)** | **0.231×** | **0.742×** | **0.724×** |
| **Excluding coro-prime-sieve** | **1.000×** | **0.617× (8)** | **0.334×** | **1.187×** | **1.169×** |

Native Bender was **3.209×** Rust across these eleven ports. The
all-row Julia ratio is strongly affected by its 41.1 s coro-prime-sieve.
No extended PGO, Benchmarks Game, or million-fiber measurements are
included in this table.

## Receiver-admission qualification

The final AI-authored receiver candidate used runtime `b030c67fd`
and emitter `5bba67732`. Five rotated blocks ran the eight-row and
extended panels with C, Julia, SBCL and Rust. All 64 enrolled extended
entries passed their check-size run and all 320 timed output checks.
The two multithreaded SBCL ports were skipped. The eight-row trained
arm installed only after verified automatic PGO replay.

These wall ratios are diagnostics from a host without a confirmed quiet
window. Hard no-JIT native Bender was 1.29× Julia in the eight warm rows
(1.25× C, 1.60× Rust, 0.32× SBCL). Parse integers (1.51×) and matrix
multiply (2.25×) exceeded 1.5× Julia; the matched-input and path checks
above cover both. Extended whole-process native Bender was 0.83× Julia
(1.37× without coro-prime-sieve), 3.87× C, 3.07× Rust, and 2.33× SBCL
over its nine enrolled ports. Extended PGO was not measured. The matched
instruction/RSS qualification is in
[`pgo-cheap-profiling.md`](pgo-cheap-profiling.md).

`make test`, the 542 byte-identical codegen goldens, the VM inline
gate, GCC compilation of the final emission, and the panel and cleanup
tests passed. Receipts remain in
`/private/tmp/bender-pgo-admission/build/receiver-major-panel/`.
The Make target removed 94 C build artifacts from the final panel;
58 additional C artifacts from the matched diagnostics were removed
and inventoried in `build/receiver-c-build-cleanup.tsv` in that worktree.
