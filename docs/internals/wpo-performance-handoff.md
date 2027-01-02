# Bender performance engineering — fresh harness prompt

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

AI-authored handoff, 28 December 2026. User direction: focus on the
performance report's sections 7–10. Use this as a continuation prompt.

## Mission

Continue Bender compiler engineering. Find where native Bender spends more
time than comparable optimized C, fix the underlying general compiler or
runtime limitations, and verify the effect on real programs. Prioritize
measurable hot-path coverage, progressive typed SSA and representation
selection. Preserve dynamic semantics. Implement and test changes; a plan
alone is insufficient. Keep unrelated features and deferred phases 17–22
out of scope. Do not change workloads or weaken correctness checks to win.

## Recover state before writing

1. Read `AGENTS.md` and any nested instructions. Check `git worktree list
   --porcelain`, `git status -sb`, `git branch -avv`, `git remote -v`,
   `git log -5 --oneline` and `git ls-remote --symref origin HEAD refs/heads/master`.
   Check ancestry, status and existing jobs again; this is a dated snapshot.
2. The original shell opened in `bender-bench-all`, a different checkout.
   Use `git worktree list` to locate `wpo/integration`. The main checkout
   was `~/Development/Projects/janet`, branch `master`.
   `origin` is metacritical/Bender. Never push to `upstream` (janet-lang/janet).
   Neither `main` nor `mainmaster` existed. Do not create either.
3. On 28 December `wpo/integration`, local `master` and `origin/master`
   were verified at `02bae21bba4cb1ab34fe462083acd0432609d84b`. This
   includes the report, Boolean SSA and the register allocation follow-ups.
   Check current ancestry, CI and Pages separately. Use the [architecture
   guide](../architecture.md) and [latest recursion results](../benchmark-archive.md#stage-1-recursion)
   alongside the historical measurements below.
4. Read `docs/internals/wpo-performance-report.md` **sections 7–10 first**.
   This is the verbatim historical assessment. Use `docs/benchmark-performance.md`
   for working evidence links. Then read `docs/internals/wpo-progress.md`,
   `wpo-progressive-typed-ssa.md`, `wpo-plan.md`, `wpo-build-profiles.md`,
   `wpo-diagnostics.md`, `wpo-early-capture.md`, `wpo-parallelization.md`,
   `wpo-native-jobs.md`, `wpo-stalin.md` in that directory, and
   `docs/compiler.md`, `docs/benchmarks.md`, `bench/README.md`. Preserve the
   three historical documents verbatim. Append progress separately.
5. Inspect existing jobs before starting any benchmark, build or integration.
   The run root was `../wpo-runs` relative to `wpo/integration`; harness
   session IDs may be inaccessible in another client. Inspect `ps`, command
   lines, logs, timestamps and exit receipts. Never signal a PID by number
   alone or assume the final line proves success. Coordinate one integration
   owner across clients. Don't duplicate existing jobs or overwrite results.

## Running and completed work at handoff

- `master-866483d84.log`: integrated rebuild, benchmark tests, profiles,
  units, static/shared libraries, Stage 2, parity, full test suite and docs
  generation passed. The intentional GC barrier mutant was caught. The
  separate push succeeded. This cannot qualify later changes.
- `native-wpo-8ee304cd7/`: both serial five-block arms completed successfully.
  Comparison returned 1: 17 of 41 matches require review. Geometric-mean
  elapsed time increased 7.77%. See `bench/results/wpo-serial-8ee304cd7/`.
  Tak and three Fibonacci rows regressed by 103–203%. The subsequent
  [Stage 1 selection change](wpo-executor-evidence.md#stage-1-keep-resumable-recursive-calls)
  recovered ordinary native performance on Tak and both worker Fibonacci
  rows. Recheck the warm row and full catalog. Game had 45/45 and 15/45
  flagged blocks.
- `qualification-18a504548.log`: older detached job ended. Inspect
  `stage2-18a504548/measurements.json` and test evidence separately.
  Use Stage 1 for application benchmarks and releases. Keep Stage 2
  experimental and opt-in. It specializes the compiler's `intersect-indexed` helper. Native
  entries prove activation only. Compare analysis and total compilation
  time, RSS, binary size and bootstrap cost independently of application speed.
- `compare-db4b19936-24d35b3f5/{baseline,master}/`: default native runs
  with experimental switches off, 658 and 642 accepted cells. The second
  panel returned an error: eight Go builds missing and eight Deno warm rows
  incomplete. No lost Bender cells. Both Bender modes matched 41 each.
  Default native elapsed time differed by −0.65% across revisions.
- `parallel-screen-5d46eba68/`: four-worker explicit WPO ON then OFF;
  existing compiler reported `1.0.0-ff42a1dc0`. Of 80 cases, 37 lacked
  ports, `div-iter` and `div-rec` lacked result oracles, 41 matched.
  35 faster, five slower, one unchanged. Geometric mean −28.89%, but
  median Game load was 4.35 ON and 16.65 OFF. Even Hello fell 60.85%.
  **No established WPO speedup.** Investigate recursive Fibonacci, fib-1
  and Tak regressions. No direct WPO versus C claim yet.
- Tracked evidence: `bench/results/baseline-db4b19936/samples.csv`,
  `bench/results/default-24d35b3f5/results.csv` and
  `bench/results/wpo-screen-5d46eba68/{on,off,comparison}.csv`.
  Treat all historical results as dated. Do not combine different revisions
  or timing boundaries into a causal comparison.

## Performance objectives

Elapsed-time ratios Bender Native / C, geometric means over identical
accepted rows. These are proposed milestones, never forecasts or guarantees.

| Suite | Default reference | First | Long term |
|---|---:|---:|---:|
| Warm numerical (8) | 1.29 | 1.10 | 1.00 |
| Extended (11) | 3.62 | 1.75 | 1.15 |
| Game (9) | 2.49 | 1.50 | 1.10 |
| Startup and parallel (5) | 2.42 | 1.50 | 1.15 |
| Stalin ports with C (Tak, Takr only) | 15.42 | 3.00 | 1.25 |
| All 35 matched with C | 2.66 | 1.50 | 1.10 |

Default Bender won four C rows. 44/45 default Game blocks were flagged.
Warm measurements exclude launch; other suites include it. Offline
compilation is separate. Verify input size, output oracle, work, library
choice and threading before interpreting differences.

## Required references: SBCL and Chez Scheme

Use both in daily coverage and deep comparisons. Retain separate columns
for **Bender Native (WPO off)**, **Bender Native (WPO on)**, **C**, **SBCL**
and **Chez Scheme** in every future performance comparison. Include the
other daily peers where available. Report workload, unit, timing boundary,
sample count, load flags and verified result status. Show unsupported
or rejected cells as unscored, with reasons. Report pairwise matched counts
and a common-subset comparison; never divide ratios from different samples.
Keep the dated tables intact and add new results separately.

Native means ahead-of-time compilation; WPO selects additional Bender
cross-function optimizations before the host C compiler runs. Think of
`--wpo` as enabling a broader analysis scope, roughly analogous to `-flto`.
It neither sets nor replaces Clang's `-O2` or `-O3`. Hold the C compiler,
flags, libraries, input and thread budget constant across both native arms.
Use `bender build app.ben` and `bender build app.ben --wpo` for the two
release configurations. Keep `--production` and profile evidence separate.

Historical controls from `bench/results/default-24d35b3f5/results.csv`,
median whole-process ms, five accepted samples each. The eight rows below
are the entire SBCL/Chez overlap. WPO-on was absent from this run. Do not
fill it from the four-worker screen. Game used `sbcl-best`; 44/45 original
Game blocks across the suite were load-flagged.

| Workload | Native off | Native on | C | SBCL | Chez Scheme |
|---|---:|---:|---:|---:|---:|
| Game binary trees | 748.04 | — | 261.62 | 143.72 | 242.07 |
| Game Mandelbrot | 271.34 | — | 174.27 | 237.54 | 270.92 |
| Game N-body | 842.04 | — | 250.85 | 270.77 | 2187.04 |
| Game spectral norm | 1376.51 | — | 1099.03 | 1453.07 | 7361.41 |
| Game Fannkuch | 621.33 | — | 210.83 | 250.23 | 509.64 |
| Stalin Tak | 524.41 | — | 53.98 | 186.59 | 146.06 |
| Stalin Takr | 1586.07 | — | 64.76 | 231.11 | 241.00 |
| Stalin Integ | 3814.82 | — | — | 492.45 | 522.01 |

Intermediate goals: match SBCL on numeric and allocation-heavy programs
and Chez on recursive and functional programs. Keep C targets above.
The daily preset includes both SBCL and Chez on all eight warm rows.
The [AI-authored Chez warm port](../../bench/micro/upstream/chez/README.md)
has output checks and a panel smoke test. Its timings still need isolated
qualification; the table above retains its historical suite coverage.
See `--deep --list` for missing SBCL and Chez counterparts in other suites.

### P0: compare machine code before changing the compiler

Read `docs/internals/sbcl-codegen-verification.md`,
`docs/internals/sbcl-unboxing-lessons.md` and
`docs/internals/fannkuch-sbcl-artifact-analysis.md`. Run
`SBCL=/opt/homebrew/bin/sbcl make sbcl-codegen` outside timed runs.
Prefer the actual measured FASL. From the integration checkout:

```sh
fasl=../wpo-runs/compare-db4b19936-24d35b3f5/master/game/sbcl/sbcl-best/nbody.fasl
shasum -a 256 "$fasl"
sbcl --noinform --no-sysinit --no-userinit --non-interactive --load "$fasl" --eval "(disassemble #'nbody-advance)"
sbcl --noinform --no-sysinit --no-userinit --non-interactive --eval '(let ((*standard-output* (make-broadcast-stream))) (load "bench/stalin/ports/tak.lisp"))' --eval "(disassemble #'tak)"
```

AI-run inspection, SBCL 2.6.11 on arm64: the N-body FASL SHA-256 was
`559bc28a16ad8a73bf2d4cd02dbc0b606df64496aacf638405300671c002e6fe`.
`NBODY-ADVANCE` occupied 496 bytes, with `FMUL`, `FSQRT`, `FDIV` and
no `BL` or `BLR`. The source declares specialized double arrays and
`(safety 0)`. The separately loaded Tak source produced 276 bytes with
fixnum comparison, tagged decrement and indirect recursive `BLR` calls.
These observations identify hypotheses; they do not establish causes.

Compare the same loop or recursive edge in Bender's emitted C and actual
optimized machine code, plus C and Chez where available. Record toolchain,
source and binary hashes, optimization policy, boxing, array addressing,
guards, allocations, spills, calls, tail transfers and polls. Check whether
the hot path actually executes. Implement equivalent general optimizations
only with proven invariants or guarded fallback. Never copy low-safety
assumptions into Bender. Verify VM parity, inspect the new machine code
and repeat isolated timings before claiming improvement.

## Execute in order

Start with the [paired executor investigation](wpo-executor-evidence.md)
and its reproducible `make test-wpo-evidence` check.

1. **P0: establish trustworthy evidence.** Reconcile the running jobs,
   review the new commits, and audit actual propagation of each WPO switch
   through all adapters. First deliver a reproducible per-function report
   for Tak/Takr, FASTA and one near-C control such as Pi sum. Trace the
   dominant functions from source through captured SSA, inferred facts,
   chosen representation, admission/refusal, generated C, optimized assembly
   and runtime samples. Compare equivalent C. Distinguish static counts,
   dynamic counts and sampled time. Mark unavailable data explicitly.
   Preserve the pre-change evidence before optimizing.
2. Extend existing diagnostics, opt-in only, with stable function/site IDs,
   specialization and refusal reasons, native execution coverage, direct
   and indirect calls, boxing, allocations eliminated/remaining, bounds
   checks, helper calls, VM fallback PCs/counts, GC time and code size.
   Do separate instrumented runs; disable tracing for release timing.
   Prove no observable behavior change with diagnostics off. Do not assume
   that a pass being requested means any particular function used it.
3. **P1: fix incomplete progressive SSA.** Inventory which hot operations
   are absent from capture, stuck at Any, boxed despite a proof, or rejected
   by lowering. Choose the highest measured cost. Preserve executable
   bytecode as reference. Capture during original compilation, never replay
   macros. Keep semantic type, physical representation, alias/escape,
   effects, proof provenance and guards distinct. Verify joins, dominance,
   edge moves, fixed points and widening. Extend representation-aware
   operations across blocks and calls with bounded specialization, direct
   recursive calling conventions and boxed boundary adapters. For loops
   preserve polls, backedges, liveness, GC roots and exact recovery state.
   For unproven cases retain safe VM fallback. Test each increment before
   broadening admission. Unboxed integer/bitwise work must preserve actual
   numeric semantics. Investigate fixed-layout records and hash-table costs.
4. **P2:** use profiling to prioritize escape analysis and scalar replacement
   for trees/JSON, stackless specialization where equivalent for the coroutine
   sieve, loops and data layout for Mandelbrot/N-body, and numerical library
   dispatch for matrix multiplication. LRU uses split arithmetic and dynamic
   nodes versus C integers and structs; the C sieve uses explicit stackless
   state versus Bender fibers. Separate algorithm differences from compiler
   costs. **P3:** isolate startup, initialization and launch overhead.
5. Keep the portable C backend without LLVM. Preserve strict FP (NaNs,
   signed zero, rounding), callback behavior, eager collection semantics,
   mutation order, fibers, GC, module environments and existing native fast
   paths. Never replay side effects on a guard miss. Reject stale profiles
   and invalid cache identities. Respect independent kill switches.

## SSA boundary at this revision

Phases 11–13 cover a bounded shadow subset; 14–16 support opt-in leaves.
The emitter proves Booleans from constants, guarded comparisons,
forwards and all-Boolean phi inputs, keeps them as C integers through
branches and homogeneous joins. Plan identity v5 retains the v4 numeric
join storage choices and retains v3 support for mixed
number/Boolean results by boxing on incoming edges. False is a
success; nil is a live miss. The v3 revision passed all 21 early SSA suites, 410 VM/C
comparisons, live and tier checks, and 409 doc assertions. General loop
lowering, cross-function representation selection, universal typed SSA
lowering and general allocation elimination remain open. This standalone
path is separate from normal native builds. Verify actual integration into
hot workloads before promising an effect. AOT C partition concurrency,
independent benchmark workers and intra-program WPO analysis are distinct.
See the [Stage 1 ledger](wpo-progress.md#stage-1-typed-control-flow-calls-and-escape-analysis)
for the subsequent 422-case differential, production slot typing, unary
calls and the limits of interprocedural escape evidence.
The [register allocation update](wpo-progress.md#register-allocation-and-generated-c)
adds a 430-case differential, direct JIT allocation and strict C arithmetic.
Production WPO can pass doubles between adjacent guarded calls and use
fixed C storage for dynamic reads from small local aggregates. These
changes do not establish a whole-program speedup.

## Target files and exhaustive inventory

From the repository root generate the full tracked file list and a focused
inventory, including test dependencies and all language ports:

```sh
mkdir -p build
git ls-files > build/all-tracked-files.txt
git ls-files AGENTS.md Makefile meson.build tools src test bench docs > build/performance-files.txt
git diff --name-status db4b19936..HEAD > build/series-files.txt
git diff --name-status 866483d84..HEAD > build/followup-files.txt
```

Start with these paths. Inspect all matches for globs. This is a reading
map, not permission to rewrite every file.

- Entry and build: `src/boot/boot.ben`, `src/core/compile*.c`,
  `src/core/compile_ssa.c`, `tools/wpo/build-profile.ben`,
  `tools/aot*.ben`, `tools/bytecode*.ben`, `tools/wpo/targets.mk`,
  `Makefile`, `meson.build`, amalgamation and installed tool lists.
- Under `tools/wpo/`, core `.ben` modules: `driver`, `report`, `cfg`,
  `ssa`, `identity`, `effects`, `call-targets`, `captures`, `provenance`,
  `summaries`, `cross-vector`, `escape`, `observations`, `budget`, `seal`,
  `cache`, `incremental-summary`.
- Every `tools/wpo/early-*.ben` module: `admit`, `budget`, `bytecode`,
  `c-emit`, `c-pair`, `compare`, `escape`, `facts`, `fold`, `inference`,
  `inline`, `live`, `lower`, `native`, `optimize`, `pair`, `plan`, `shadow`,
  `tier`, `verify`, `worklist`. Start with `early-admit`, `early-c-emit`,
  `early-native`, `early-plan` and `early-verify`. Preserve the original
  descriptor/bytecode equivalence checks. Inspect `tools/wpo/stage2-*`
  and `tools/wpo/unit-*` only where relevant.
- Production lowering: `tools/native-*.ben`, especially
  `tools/native-tvec-cfg.ben`, `tools/native-aggregate-scalar.ben`;
  `src/core/native_*`, `src/core/vm.c`, `src/core/vm_*`, `src/core/gc*`,
  `src/core/bytecode*`, `src/include/bender.h`. Keep oversized files small.
- Benchmark plumbing: `bench/bench_all.py`, `bench/full_catalog.py`,
  `bench/full_report.py`, `bench/wpo_*.py`, `bench/micro/panel/*.py`,
  `bench/micro/extended/{manifest.json,suite.py}`,
  `bench/benchmarksgame/compare-languages.py`, `bench/stalin/{suite,takr}.py`.
- Workloads and controls: `bench/micro/upstream/{bender/perf.ben,c/perf.c}`,
  `bench/micro/extended/{lru,coro-prime-sieve,nbody,binarytrees,json-serde,sha256}/`,
  `bench/benchmarksgame/*.ben`, `bench/benchmarksgame/ports/c/`,
  `bench/stalin/`. Resolve external Scheme sources from the run receipts.
- Tests: `test/suite-wpo*.ben`, `test/wpo-*`, `test/c/test-wpo-*`,
  `test/suite-native*.ben`, `test/suite-bender-doc.ben`,
  `bench/test_*.py`, `bench/micro/panel/test_*.py`.
- Publishing: `README.md`, `docs/benchmarks.md`, `docs/compiler.md`,
  `docs/benchmark-performance.md`, `tools/doc*.ben`, `.github/workflows/`.

## Verification and benchmarking

Use a clean, named task branch and worktree from the verified tip. Commit
tests and fixtures with changes. Record host, revision, compiler version,
compiler/library hashes, flags and generated artifacts. Never modify a
pinned benchmark checkout. Run these checks in the relevant build tree:

```sh
make -j6 all
build/bender --version
shasum -a 256 build/bender build/libbender.a
make test-panel-pgo test-full-bench test-wpo-compare test-ruby-native-panel
make test-wpo-early-native test-wpo-early-live test-wpo-early-tier
make test-build-profiles test-wpo-units test-wpo-static test-wpo-shared test-wpo-stage2
make test-wpo-parity test-wpo-sealed-aot test-wpo-incremental test-wpo-incremental-parts test-wpo-incremental-summary
make test-callgraph-golden CALLGRAPH_GOLDEN_BASE=24d35b3f5
make test-bender-doc
make -j6 -k test
```

Also run targeted GC verification, installed AOT, Meson manifest and
Clojure compatibility checks. For the latter use `make test-clojure-compat
CLOJURE_TEST_FILES="$PWD/../bender-bench-all/build/clojure-compat-inputs"`
only if that directory is present. Record missing dependencies honestly.

Only after other measurements and heavy builds finish, use fresh outputs:

```sh
run=$(mktemp -d "$PWD/build/perf.XXXXXXXX")
make bench ARGS="--deep --arms bender-aot-native,c,sbcl,chez --jobs 1 --blocks 5 --timeout 150 --no-build-bender --out $run/off"
make bench ARGS="--deep --arms bender-aot-native,c,sbcl,chez --jobs 1 --blocks 5 --timeout 150 --no-build-bender --wpo --out $run/on"
python3 -B bench/wpo_compare.py "$run/off/results.csv" "$run/on/results.csv" > "$run/comparison.csv"
```

These commands are sequential controls. Add a tested interleaved runner
for decisive measurements, alternating order by block with isolated output
trees, stable binaries, output oracles, warmups, raw samples and recorded
load. Use at least five accepted blocks per configuration. Investigate
every lost, slower, flagged or missing row; comparison exit 1 requests
review, 2 means no matches. `--jobs 4` is for quick screens only. Daily
reference peers are C, Rust, Julia, Go, SBCL, Chez Scheme, Zig and LuaJIT.
`wpo_compare.py` filters to Bender. Use both full `results.csv` files for
the cross-language tables and label peer runs by block/configuration.
Keep Natalie and ClojureNative as ordinary participants in deep runs.
Preserve unsupported cells visibly and unscored.

`--wpo` requests `BENDER_WPO_` switches `TVEC_BOUNDS`, `NEST`, `DIRECT`,
`STATE`, `UNBOXED`, `RECURSIVE`, `SCALAR`. The runner removes inherited
switches; use its flag. Game also requires `BENCH_NATIVE_WPO=1`. Check
effective settings. `bender build app.ben --production` additionally
permits budgeted profile ranking. Measure that separately. Preserve
development VM images, ordinary release builds, automatic interpreter JIT,
legacy AOT and fallback behavior. Never silently train on application code.

## Handoff and release

Keep the user's requirements distinct from AI-authored implementation.
Respect the current repository and harness rules for delegation. Earlier
user direction requested `openai/gpt-6.2-sol#high` for independent work
in separate worktrees; verify availability and current instructions before
delegation. Assign base, owner, paths, integration target and tests.
Review changes independently. Track failure cases and evidence in Git.
Keep new modules cohesive, preferably under 500 lines, maximum 1,000.

Report branch, worktree, base/tip SHAs, dirty state, tests, measured changes,
regressions, exact remaining limits and next action. Integrate only reviewed
changes, retest actual local `master`. Prior authorization covered the
existing integration to `origin/master` after correctness checks. Coordinate
ownership and verify actual remote state before publishing; never force
push, publish unrelated changes, delete worktrees, or release a new series
without authorization. Only upstream Bender master CI generates versions,
tags, releases and the hosted site at https://selfdotsend.com/Bender/.
Check CI and the live benchmark page before claiming publication.
