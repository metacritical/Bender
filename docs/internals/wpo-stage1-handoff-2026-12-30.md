# Bender Stage 1 handoff · 30 December 2026

**Historical handoff.** Tasks, branches and qualification status below
refer to December 30. The integrated implementation and subsequent
fixes are documented in [architecture](../architecture.md), with a fresh
[production comparison](../benchmarks.md) and [analysis](../benchmark-performance.md).

AI-authored by OpenAI GPT-6.3 Astra. The user wants safe, managed
C-class performance and parity **on each workload where Spinel leads**.
Start in `Development/Projects/.bender-worktrees/unified` on
`wpo/stage1-unified-633049cfa`. The implementation tip is
`b91afdf5672001bf01140b8f1550a6f616d0bc64`. This handoff adds documentation
only. The original `stage1` checkout is much older.

**The main gap is converting proofs into faster executing code.** The latest
census verifies 86/88 bodies, but all 670 call interfaces are boxed. The
last uniform Game experiment took 1.940× archived Spinel time and 2.289×
contemporaneous C time. No workload in that experiment beat its historical
Spinel median. Keep Stage 1 the default, Stage 2 experimental, and the
experimental policies below opt-in. Nothing from this round was published.

## Read first

1. [Current capability ratings](wpo-stage1-coverage.md) and [seven-step
   execution plan](wpo-stage1-execution-plan.md). **6 implemented, 15
   partial, 4 open.** General representation-specific SSA, universal typed
   lowering, whole-program representation selection and general allocation
   elimination remain open. Require production integration, fallback tests,
   demonstrated execution and representative timings before promotion.
2. [Recommendations and negative results](wpo-stage1-recommendation.md),
   [benchmark guide](../benchmarks.md), [all tracked results](../../bench/results/),
   [public benchmark page](https://selfdotsend.com/Bender/g-benchmarks.html).
   The local results are newer than the published page.
3. Preserve the [original proposal](wpo-plan.md), [accepted SSA design](wpo-progressive-typed-ssa.md)
   and [performance assessment](wpo-performance-report.md) verbatim. Focus on
   sections 7–10 of the assessment. Update the [progress ledger](wpo-progress.md)
   and [Spec evidence](wpo-spec-progress.md) separately.

## Nine workloads: distance to Spinel

[All 288 timed launches](../../bench/results/wpo-game-8062a53f6.csv) ·
[build policy and inputs](../benchmark-archive.md#one-policy-across-nine-game-inputs) ·
[runner and verifier](../../bench/wpo_game_progress.py) ·
[historical comparison and source study](wpo-stage1-coverage.md#what-the-spinel-comparison-establishes).

Whole-process median milliseconds, macOS ARM64, Apple Clang 21. Bender and C
are from `8062a53f6`; Spinel is from the same host at Bender `cfd899cfe`.
“Gap” is experimental time minus archived Spinel time. “Cut” is the fraction
of experimental elapsed time still needed to tie that reference. Compare
each column as a single policy across all nine inputs.

| Input | Native | WPO | Experiment | C | Spinel | Gap ms | Cut |
|---|---:|---:|---:|---:|---:|---:|---:|
| FASTA 700,000 | 957.152 | 798.900 | 791.785 | 84.700 | 191.703 | 600.082 | 75.8% |
| Binary trees 16 | 775.640 | 775.384 | 775.488 | 244.680 | 294.516 | 480.972 | 62.0% |
| Mandelbrot 1,600 | 253.309 | 254.305 | 254.634 | 173.365 | 186.823 | 67.811 | 26.6% |
| Reverse complement | 143.559 | 143.437 | 145.109 | 146.901 | 40.658 | 104.451 | 72.0% |
| K-nucleotide | 1,835.775 | 1,837.130 | 1,253.676 | 217.546 | 536.597 | 717.079 | 57.2% |
| Regex redux | 1,139.857 | 1,152.596 | 1,145.543 | 1,409.370 | 893.283 | 252.260 | 22.0% |
| N-body 5,000,000 | 832.432 | 753.027 | 737.772 | 248.097 | 563.480 | 174.292 | 23.6% |
| Spectral norm 5,500 | 1,370.370 | 1,380.189 | 1,507.280 | 1,178.477 | 1,326.834 | 180.446 | 12.0% |
| Fannkuch 10 | 633.426 | 630.754 | 391.669 | 173.967 | 237.203 | 154.466 | 39.4% |

Reverse complement, K-nucleotide and regex redux read FASTA 400,000. One
warmup and eight balanced blocks per input; all outputs matched. The
experiment reduced the geometric mean vs WPO by **8.44%**. Fannkuch
and K-nucleotide won 8/8 each, N-body 7/8, spectral norm 0/8. The latter
regressed **9.21%**. All Bender arms disabled JIT, PGO and incremental builds.
Native/WPO/experiment geometric means were **2.574/2.500/2.289× C** and
**2.182/2.119/1.940× archived Spinel**.

Historical paired results were WPO/Spinel **2.062×**, Spinel/C **1.080×**.
Spinel led on eight; spectral norm was effectively tied. **49/54 historical
blocks had load warnings.** Builds and language ports differ; three Ruby
ports needed mutable `String.new` variants. The cross-run gaps guide
priorities. They cannot establish a paired win or a compiler regression.
Reuse the archived reference; avoid another Spinel run unless necessary.

## Targets and evidence by experiment

Separate experiments below have different revisions, sizes and switches.
Do not sum their gains or combine the fastest individual cells into a score.

| Priority | Best separate candidate → user target | Reproducible evidence and decision |
|---|---:|---|
| Fannkuch 10 | 387.064 → **250 ms** | [Full overwrite](../../bench/results/wpo-full-write-61a70f58d.csv), [exact FP](../../bench/results/wpo-i32-exact-5bce92023.csv), [entry](../../bench/results/wpo-i32-entry-a29dcf921.csv) and [replicate](../../bench/results/wpo-i32-entry-fda3dbe4e.csv). Entry won 16/16 large pairs, 6/16 small. [Bounds](../../bench/results/wpo-i32-bounds-f9dd217f1.csv), [forwarding](../../bench/results/wpo-i32-forward-30c672d8a.csv) and [controls](../../bench/results/wpo-writer-controls-30c672d8a.csv) discourage more per-call checks. Try retaining validated state in the caller. |
| N-body 5M | 686.547 → **400 ms** | [Bounds decoding](../../bench/results/wpo-range-decode-6649c8d50.csv), [math](../../bench/results/wpo-array-math-0346b4a6d.csv), [dense writers](../../bench/results/wpo-array-dense-07cc90499.csv), [caller results](../../bench/results/wpo-result-f64-07cc90499.csv). Dense staging still lost to WPO. Check actual execution of `advance` and `energy` before extending shared array lowering. |
| K-nucleotide | 1,248.634 → **600 ms** | [Table hit](../../bench/results/wpo-table-hit-ca84c0633.csv) and [repeat](../../bench/results/wpo-table-hit-fad5b6233.csv): 1,250.070 ms on repeat, 13,717,516 committed updates. [Lookup, allocation and GC evidence](../benchmark-archive.md#guarded-updates-on-existing-string-keys). Preserve stored-key identity, both barriers, slice allocation debt, weak references and collection timing. |

The application thresholds and parity are independent: archived Spinel
is faster than the Fannkuch and K-nucleotide thresholds. [C-relative
targets](wpo-performance-report.md#10-revised-performance-targets), first →
long-term: overall 1.50→1.10×, warm 1.10→1.00×, extended 1.75→1.15×,
Game 1.50→1.10×, startup 1.50→1.15×, matched Stalin 3.00→1.25×.

| Other reference | What to retain |
|---|---|
| [28-workload Native/WPO/C panel](../../bench/results/wpo-panel-6a754c702.csv) · [interpretation](../benchmark-archive.md#serial-panel-at-6a754c702) | WPO/C 2.3592×. WPO reduced geometric mean time 2.34% vs Native: 19 faster, 8 slower, 1 tie. The original 35-row target still needs qualification. |
| [Loop facts](../../bench/results/wpo-loop-numbers-05d795ddf.csv) · [raw strips](../../bench/results/wpo-loop-strips-2a0beccff.csv) · [SBCL/Chez controls](wpo-performance-handoff.md#required-references-sbcl-and-chez-scheme) | Matched smaller workloads include Native off/on, C, SBCL and Chez. N-body executed 87 million selected operations with no reliable gain. Existing raw strips already did much of the work. |
| [Isolated spectral norm](../../bench/results/wpo-spectral-65cefcb0e.csv) · [linked analysis](../benchmark-archive.md#spectral-norm-with-only-the-decoder-changed) | 1,360.980 → 1,485.059 ms, +9.12%, 0/12. One fewer continuing instruction. Cause unproven. Keep `BENDER_WPO_RANGE_DECODE` off. |
| [Mandelbrot capture](../../bench/results/wpo-machine-captures-75b671174.csv) · [repeat](../../bench/results/wpo-machine-captures-fad5b6233.csv) · [ARM64 registers](../../bench/results/wpo-registers-8062a53f6.csv) | N=1,600 ARM64 714.070 → 606.406 → 577.033 ms with registers then fast instructions/deferred NaN checks. Ordinary WPO 252.321 ms. Frame arms disabled the faster helper. No valid edge-move timing yet. |
| [Six modes](../../bench/results/wpo-modes-28ca40431.csv) · [mixed control](../../bench/results/wpo-mixed-28ca40431.csv) · [JIT copy](../../bench/results/wpo-copy-b7c337200.csv) · [SysV under Rosetta](../../bench/results/wpo-sysv-rosetta-55c5409df.csv) | Five of seven held-out applications had zero JIT entries. Score combined mode only with exercised WPO feedback and JIT in the same process. Rosetta lost 36/36; native x86-64 timing remains open. |
| [Takr recursion](../benchmark-archive.md#stage-1-mutual-recursion) · [Spec](../../bench/results/wpo-spec-11436494b.csv) · [shared storage](../../bench/results/wpo-shared-array-5df0eb39c.csv) | Takr WPO/raw/C/SBCL/Chez: 1,482.12/559.95/60.93/212.59/225.68 ms. Follow the remaining boxed boundaries, guards and recovery exits. |

## Compiler references and where to apply them

* **SBCL:** [representation selection source](https://github.com/sbcl/sbcl/blob/769adf26d10f1a2b03e7ca69af0ebc6fba9bd22b/src/compiler/represent.lisp#L1074),
  [unboxing lessons](sbcl-unboxing-lessons.md), [matched ARM64 disassembly](bender-sbcl-comparative-study.md#actual-for-loop-continuing-path),
  [instruction costs](bender-sbcl-dynamic-instruction-economics.md),
  [weighted results](bender-sbcl-weighted-results.md), [nine Game results](benchmarks-game-sbcl-nine-results.md).
  On one older reduction Bender ran 62 instructions plus an external poll
  per continuing iteration, SBCL six. Price conversions, identify the
  operand that forces boxing, and inspect current linked loops.
* **Spinel** `c8adb1c62cf702d16df37a083071464df8c105fa`:
  [source review](wpo-stage1-coverage.md#what-the-spinel-comparison-establishes).
  `src/repr.h` separates inferred type from storage for values, elements
  and captured cells. `src/call_plan.h` selects dispatch after inference.
  Follow [interprocedural facts](../../tools/wpo/early-inter-flow.ben) →
  [storage cut](../../tools/wpo/early-global-storage-cut.ben) →
  [dispatch](../../tools/wpo/early-call-dispatch.ben) →
  [private ABI](../../tools/wpo/early-private-abi.ben). Find one hot call
  where a stable target and verified effects eliminate repeated boxing.
* **Chez Scheme:** [direct calls](https://github.com/cisco/ChezScheme/blob/e708238e1f2f95f299c46d9ab4122e6532b3ac05/s/cpnanopass.ss#L1502)
  and [FP variables](https://github.com/cisco/ChezScheme/blob/e708238e1f2f95f299c46d9ab4122e6532b3ac05/s/cpnanopass.ss#L3088).
  Match arity and retain FP storage across related arguments and results.
* **Stalin:** [closed programs, recursive unions and lifetimes](wpo-stalin.md).
  **Nelua:** [analysis](https://github.com/edubart/nelua-lang/blob/a58450563e2d2ec49bff499865c8b5cfdf6ff81a/lualib/nelua/analyzer.lua)
  and [C lowering](https://github.com/edubart/nelua-lang/blob/a58450563e2d2ec49bff499865c8b5cfdf6ff81a/lualib/nelua/cgenerator.lua).
  Preserve dynamic semantics and portable C. Avoid LLVM and workload-specific shortcuts.
* **Poletto–Sarkar:** [linear scan paper](https://doi.org/10.1145/330249.330250),
  [Bender allocator](../../tools/wpo/physical-scan.ben) and
  [machine regions](../../tools/wpo/early-machine-region.ben). Keep CFG
  liveness, ABI constraints, farthest-end spills, scratch reloads, alignment
  and rewriting. Managed calls still need precise root maps and recovery.

## Resume here: qualification and pending commits

Paths below are relative to `unified/`. The clean `b91afdf56` run recorded
**218/219 commands passing** in `../qualification-b91afdf56/status.json`,
including all 207 `suite-wpo-*.ben` invocations, physical ARM64, AOT
recovery, 17 report tests and both censuses. Table/fiber/mutable-cell
assertions: 177/372/836, all passed. This was a targeted run.

1. **Resolve four review findings first.** `../effect-review`,
   `wpo/effect-review-b91afdf56`, tip `1abeaf0db5d23cbfdbf75c4f4abc61b65062ede5`,
   base `b91afdf56`, clean and separate. AI-authored proposed fixes and
   regressions, **untested**. Review missing loop exits during inlining,
   parked-frame argument visibility on closed paths, abstract hash callbacks
   during math lookup and unproved table labels during tuple hashing. Run
   `test/suite-wpo-{fiber-capture,table-ctor,array-math}.ben` individually
   with `build/bender --no-jit`, then all WPO suites. Check new module
   bindings against the golden tests. No known executable miscompile was
   established in the reviews.
2. **Repair the failed measurement.** `../qualification-b91afdf56/edges.log`:
   `captures-arm64-edges-off: linked ARM64 instruction count does not match generated count`.
   Compare retained `edges/` output with [leaf verifier](../../bench/wpo_arm64_linked.py)
   and [runner](../../bench/wpo_machine_captures.py). Failure preceded timing.
   Keep the whole-leaf check. Confirm changed linked instructions, expected
   N² hits, forced misses and exact PBMs before scoring either arm.
3. **Qualify the historical ledger.** `../spinel-parity`,
   `wpo/spinel-parity-b91afdf56`, tip `70d53e4feadac24d1a2bf334200b68f00ed88ac3`,
   base `b91afdf56`, clean and separate. AI-authored by OpenAI GPT-6.2 Sol Fast.
   Archive extraction checked; tests and Make **unrun**. In that checkout run
   `python3 -B bench/test_wpo_spinel_progress.py` and `make bench-wpo-spinel-progress`.
   Review both side branches before integrating into `unified`.
4. **Use the census to pick a general change.** See `baseline/semantic-coverage.json`
   and `panel/semantic-coverage.json` under `../qualification-b91afdf56/`.
   Both report 6,422 rows, 361 arithmetic sites, 108 inferred numeric,
   110 proved, 602 generic calls, 68 known boxed targets, two complete
   array plans. Ordinary global selection: zero raw operations and zero
   machine frames. Optional: 68 selected, 47 local spans, one frame.
   These counts exclude other existing native paths. Zero verifier refusals.
   The only compiler refusals are FASTA and JSON root `thunk` owners
   (`mutable-capture`). In `../owner-cells`, distinguish initialization
   from publishing a live mutable slot. Never reuse the initializer after a
   callback can change it. `../byte-append` is exploratory only; FASTA and
   reverse complement already have guarded byte-append helpers. Measure
   residual per-byte calls and polls first. Both checkouts start at `b91afdf56`.

### Reproduction and integration gates

Read [AGENTS.md](../../AGENTS.md). Serialize Make across **all** checkouts
and containers. Start each qualification with a clean rebuild and match
`build/bender -v` to the intended commit. From the chosen worktree, use
a fresh absolute `$OUT` directory outside `build/` with unused child names:

```sh
make clean
make CC=clang NATIVE_EXECUTORS=1 -j6 all
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--out $OUT/baseline"
make CC=clang NATIVE_EXECUTORS=1 test-wpo-semantic-coverage ARGS="--out $OUT/panel --local-numbers --loop-numbers --aot-local-numbers --machine-captures"
make CC=clang NATIVE_EXECUTORS=1 test-wpo-machine-capture-report
make CC=clang NATIVE_EXECUTORS=1 bench-wpo-machine-captures ARGS="--arm64-edges --out $OUT/edges"
python3 -B bench/wpo_machine_capture_report.py --arm64-edges --verify "$OUT/edges" --compiler build/bender --csv "$OUT/edges.csv"
make CC=clang NATIVE_EXECUTORS=1 bench-wpo-game-progress ARGS="--out $OUT/game --csv $OUT/game.csv"
python3 -B bench/wpo_game_progress.py --verify "$OUT/game" --csv "$OUT/replayed.csv"
```

Preserve exact bytecode PCs, FP status and signed zero, evaluation order,
polls, fibers, GC roots and barriers. Exercise fallback and interrupted
resumption. Specs, generated tests and profiles can nominate guards.
Verify semantic facts independently. Report proof, emission, execution,
linked code, allocations and time separately. Keep canonical inputs and
unscored cells. Compare Native off/on, C, SBCL and Chez; keep VM+JIT,
VM+JIT+PGO, Native+WPO and Native+PGO+WPO+JIT execution evidence separate.

Raw archives live in `../../../Benchmark-results/`:
`bender-spinel-ms-cfd899cfe.{csv,zip}`, `bender-game-8062a53f6.zip`,
`bender-registers-8062a53f6.zip`, `bender-spectral-65cefcb0e.zip`,
`bender-key-lifetime-66f103330.zip`, `bender-table-hit-fad5b6233.zip`,
`bender-i32-entry-a29dcf921.zip` and `bender-28-ms-6a754c702.zip`.
The last comprehensive local pass was `d5b31c82bad1e4d79b18f46bbe9f79805fbba19c`
(`../qualification-d5b31c82b.zip`); `08e01c046` later passed all 542 corrected
golden cases. Rerun minimal, [clean JIT and native drivers](../../test/wpo-stage1-clean.py)
(`--jit --out "$OUT/jit"` then `--out "$OUT/native"`), installed AOT,
`make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=cfd899cfe CALLGRAPH_GOLDEN_FP_FIX=1`
and `make test` on the actual candidate. The [last published Test run](https://github.com/metacritical/Bender/actions/runs/52659811231)
failed. Check `../ci-d5b31c82b/` and the Linux amd64 GCC `-O2` identity-emitter
crash in stopped container `bender-diff-ebf80055b` separately.

At handoff `wpo/spec-contract-stage1`, `wpo/integration` and last fetched
`origin/master` were at `d5b31c82b`; local `master` was `aa4a96f0f730a19e44a49a28112d51c628f03eb6`.
Review ancestry and qualify before routing through those local branches.
Preserve private and unrelated files in the main checkout. Publish only
the reviewed public history, verify independent docs deployment and
reconcile worktrees before cleanup. Older unintegrated refs `66d189cc5`
and `edf9919a1` need their own review.
