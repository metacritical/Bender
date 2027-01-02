# PGO (cluster 2, P1–P10): handoff for a new agent

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

AI-authored handoff note, written 2026-12-14 at the project owner's request so that
a separate agent can take over profile-guided optimisation in its own worktree.
Priorities are the owner's (`todos.md` §2, "Profile facts" and "Using the
facts"). Earlier PGO code and docs are agent-implemented unless their history
says otherwise.

## 1. What is done (on master)

| Item | State | Where |
|---|---|---|
| P1 Automatic PGO | **done** (`8ce584543` and earlier commits). Ordinary runs of a `--native` binary record evidence: a base profile plus 3 slots, at most 4 profiled runs per source content. The third build of unchanged sources trains, verifies and installs a PGO build with no flags. | `docs/internals/pgo-auto.md` (read it fully) |
| P2 Cache identity | **done** (`8ce584543`). FNV-1a 64 content hash of every source, include and extra C file; v3 manifest with `:schema` and `:stamp {:schema :compiler :target}`. A compiler or target change re-gates the stored observations; a schema change discards them. | `pgo-auto.md` §"Cache identity" |
| Replay safety | **done**. Sandbox chokepoint `bender_sandbox_assert`, replay deadlines, publication order, lock aging, quarantine, `os/lstat` cleanup. | `pgo-auto.md` §"Replay safety" |
| D0 `--no-auto-pgo` binaries never profile | **done** (`24ae61f10`). They are compiled with `-DBENDER_AOT_TRAINED=1`; binarytrees went from 42.3G to 24.8G instructions. Benchmark panels build with `--no-auto-pgo` and also set `BENDER_NO_PROFILE=1`. | `boot.ben` `aot-compile` |
| Explicit `--pgo "<workload>"` and `--pgo-auto` | **done** (older). The release flow is `--release` with a published v3 cache. | `docs/internals/ttfx-pgo-runtime-feedback.md` |
| P3 JIT reads the profile | **design note only.** See `pgo-auto.md` §"A3". Not implemented. | — |

Code map:
- **Profiler runtime (VM side):**
  - `src/core/callprof.c`, `callprof_ident.c` and their headers: call profile and function identity.
  - `src/core/vm_site_profile.c/.h`: branch, edge and receiver-type site tables.
  - `src/core/vm.c`: `bender_profile_auto_source_hash` and the `.workload` record. vm.c is about 4,950 lines and oversized, so add new code as new modules, not inside vm.c.
- **Automatic training pipeline:** `src/boot/boot.ben`. Functions `aot-sources-tag`, `aot-source-identity`, `aot-pgo-stamp`, `aot-auto-groups`, `aot-auto-evict`, `aot-cache-gc`, and the "automatic training" block in `aot-compile`.
- **Binary launcher:** `tools/mkimage.ben` (evidence slots, the trained flag).
- **Consumers at build time:**
  - `tools/callgraph-profile.ben`: the `profile-rows` validator, `profile-index`, the identity filter and `BENDER_SHAPE_REPORT`.
  - `tools/callgraph-profile-identity.ben`.
  - `tools/infer.ben`: `profile-index` seeds inference.
  - `tools/profile-merge.ben`, `tools/profile-divergence.ben`.
  - Module map: `docs/internals/callgraph-modules.md`.
- **Tests:** `test/suite-pgo-auto.ben`, `suite-autopgo.ben`, `suite-pgo-seed.ben`, `suite-pgo-cache-migration.ben`, `suite-codegen-pgo-stale.ben`.

## 2. What remains, in recommended order

1. **P10 Cheap profiling (do first; self-contained).**
   - **Problem:** a default `--native` build profiles its first 4 runs at +70–80% instructions (binarytrees 42.5G vs 24.8G; merkletrees about +89%; lru 179G vs 98G). Every call looks up a profile entry and records argument types, and every branch and receiver read updates edge and type tables. That makes PGO unpleasant to use by default.
   - **Goal:** profiled runs cost at most about +10–15%.
   - **Options:** count calls at function entry and edges on back-edges only; sample 1 in N calls or sites; record types only at a sampled subset; keep per-site counters in a flat array indexed at compile time instead of a lookup.
   - **Constraint:** the recorded data the PGO suites check must stay equivalent, meaning the same decisions downstream. Prove that by showing the PGO-seeded build makes the same specialisation choices, or document every changed choice with its measured effect.
   - **Measure:** instructions of a profiled run vs an unprofiled run on the 11 extended programs, and the final PGO build's instructions.
2. **P8 PGO column in the panel.** Add a `bender-aot-native-pgo` mode to the benchmark harness: run, run, then build a third time and measure it, next to the cold `--no-auto-pgo` column. Until this exists, no published number includes PGO.
   - The harness lives under `bench/` (find the bench-all and panel scripts; `bench/micro/extended` holds the extended suite).
   - Report raw milliseconds against Julia's fastest run, on a quiet machine only, and instruction counts otherwise.
3. **P6 C-level PGO.** clang `-fprofile-instr-generate` / `-fprofile-use` (or `-fprofile-generate`) from the same training runs. The C compile happens inside `aot-compile`, so the training replay can produce `.profraw` files, merge them with `llvm-profdata`, and feed the final compile.
   - It must degrade gracefully when `llvm-profdata` is missing, and on GCC, which has its own `-fprofile-use`; support or skip per compiler.
   - Measure the gain per row.
4. **P3 The JIT reads and updates the same profile.** Implement the A3 design in `pgo-auto.md`: a read-only mmap table at binary start, hot functions compiled at first call, specialisation types, and merging JIT counters into the same slots at exit.
   - The existing JIT is `bender_auto_jit_*` (arm64, leaf functions only). Check its state first; a larger interpreter-JIT phase is planned in `docs/internals/interpreter-jit-final-phase.md`.
   - Owner questions still open (A3 point 5): merge at exit or in a background lane, and whether to record a "phase" histogram.
5. **P5 Profile-driven code generation:** unboxing, inlining and specialisation choices from profiled types and counts. Today profiles mostly seed `tools/infer.ben`.
6. **P7 One interface for static and profile facts, shared by AOT and JIT.** **Coordinate with the static-analysis agent** (`docs/internals/static-analysis-handoff.md`, branch `feature/static-analysis`, worktree `/private/tmp/bender-sa`). It designs the static-facts format, so P7 should be a shared facts sidecar, not two formats.
7. **P4 Speculation with guards plus safe deopt to the VM**, guided by static and profiled types, including arrays and records. The deopt mechanism is shared with Goose #9, which the coordinating session builds later. Existing pieces: `tools/callgraph-tier-a-deopt.ben` and `docs/internals/typed-deopt-publication-design.md`. Do not build a second deopt mechanism; coordinate through the owner.
8. **P9 Compare against Stalin and SBCL.** Port a few benchmarks to Stalin if a working build exists, and track SBCL in every panel.

Known limits (from `pgo-auto.md` §"Not done"): `--release` does not auto-train; `BENDER_AUTO_PGO=1` forced collection is unbounded by design; the interpreter oracle dominates the training build's cost for long programs; imported modules not passed as `--include` are not hashed.

## 3. Ownership and overlap

- **This track (new agent):** P3, P5, P6, P8, P9, P10, plus P7 and P4 in coordination as described above.
- **Static-analysis agent:** S1–S9 (whole-program control-flow analysis, shape inference, and so on). It may touch `tools/infer.ben` and `tools/callgraph-*`. If you need changes there, keep them small and announce them, or agree an interface.
- **Coordinating session:** the Goose table (GC, records, `defcolumns`, the local analyses, deopt #9). It is active in `src/core/gc_*`, `src/core/record*`, `tools/native-gen*` and `tools/loop-executor*`.
- The integration owner (the coordinating session or the owner) merges to `master`. You commit on your task branch only.

## 4. Where to work

- Base: current `master`. Check with `/usr/bin/git -C /Users/pankajdoharey/Development/Projects/janet log --oneline -1 master`.
- Suggested: branch `feature/pgo`, worktree `/private/tmp/bender-pgo`:
  `/usr/bin/git -C /Users/pankajdoharey/Development/Projects/janet worktree add -b feature/pgo /private/tmp/bender-pgo master`
- Build with `make -C /private/tmp/bender-pgo -j6 NATIVE_EXECUTORS=1`. A plain `make` leaves the precompiled linalg kernels out of the interpreter, which makes interpreter A/B rows look about 15× slower.
- Never edit, build or run agents in the main checkout (`/Users/pankajdoharey/Development/Projects/janet`).

## 5. Rules (from the owner and AGENTS.md; mandatory)

- **Shell:** the user's shell wrappers break `cd` and `git` in agent shells (`_safe_eval: command not found`, exit 127).
  - Never `cd`. Use absolute paths, `/usr/bin/git -C <path>` and `make -C <path>`.
  - Chain commands with `&&`. If `cat` or `rm` misbehave, use the Read tool or `/bin/rm`.
- **Files:** write files with the Write tool, not heredocs; heredocs have produced empty files.
- **Commits:** after every commit, check that `/usr/bin/git -C <worktree> log -1` is on *your* branch and that `show --stat HEAD` shows non-zero line counts. One earlier agent committed onto master in the main checkout, with empty files.
- **Tests and long jobs:**
  - Run `make test < /dev/null`.
  - Never start background pollers or `until …; sleep` loops. Run each long job once and wait for it.
- **Machine:** 16 GB, shared with ML jobs and other agents. Run at most one heavy build or test at a time.
  - Gate on **instructions retired** (`/usr/bin/time -l`).
  - Quotable millisecond panels only when the owner confirms the machine is quiet.
- **Gates per change:** clang `make test < /dev/null`, the PGO suites above, the targeted native suites, `make test-callgraph-golden` (explain any diff), and `make test-run-vm-inline`. GCC is compile-check only.
- **Merit:** A/B instructions and peak RSS vs the base master on the 11 extended programs (AOT `--native --no-auto-pgo --no-jit`, `BENDER_NO_PROFILE=1`), plus `perf.ben` and matrix_statistics_loops, native and interpreter. For P10, also compare profiled and unprofiled runs. Merge when the net result is non-negative; explain any row more than 3% worse by its cause.
- **Design rules:**
  - Automatic and on by default. Minimise env flags; a kill switch only if needed.
  - Linux, Windows, GCC and MSVC must still compile.
  - New code goes in new modules of at most 500 lines (1,000 maximum). Do not grow `vm.c` or `boot.ben` beyond small local edits.
  - Bender code is idiomatic Clojure-style (`let`, `reduce`, `->>`, `doseq`).
  - Compiled code stays VM-bit-exact. No benchmark-specific code.
- **Attribution:**
  - Commit subjects end with `(AI-authored)`.
  - Bodies end with `Co-Authored-By: <model> <noreply@anthropic.com>`.
  - Docs describe the work as agent-implemented.
- **Model tier:**
  - P10 touches the VM hot path and P4 touches deopt, so both use the strong tier (Opus), with an independent review.
  - Harness and panel work (P8) may use a cheaper model.

## 6. Handoff back

Report:
- branch, worktree, base and tip SHAs;
- files changed;
- every gate with its result;
- the A/B table (instructions, base vs tip, ratio, RSS; for P10 also profiled vs unprofiled);
- remaining dirty or untracked files;
- open follow-ups.

Tick the P-items in `todos.md` with their commits, and record decisions in tracked docs.
