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
