# Static analysis (cluster 2, S1–S9): handoff for a new agent

Historical record. Branch state, commands and proposed work below apply to the recorded revisions. See the [architecture](../architecture.md) and [build guide](../building.md) for current behavior.

AI-authored handoff note, written 2026-12-14 at the project owner's request so that
a separate agent can start the static-analysis track in its own worktree while
the coordinating session finishes the Goose table. Priorities and the order of work are the owner's; see
`todos.md`, section 2.

## 1. Goal

Stalin-style whole-program static analysis for Bender's AOT compiler, so that
idiomatic, untyped Bender code compiles to code as good as hinted code. The
north star is the fastest Lisp compiler: beat Julia, then SBCL, then C/Rust on
the extended suite (`bench/micro/extended`) and the Julia micro rows.

The items, from `todos.md` §2 ("Static facts"):

| Id | Analysis | Main consumers |
|---|---|---|
| S1 | Whole-program control-flow analysis: 0-CFA, then selective k-CFA. Known call sites become direct calls; single-target calls are inlined. | native tier call edges, inliner, S3 |
| S2 | Interprocedural type and shape inference over data: fixed-length arrays and tuples, record types, table key sets, element types, nil-unions (`node \| nil`). Replaces the number-only limits of `tools/infer.ben`. | native ABI (B1), record step 9, unboxing (B6) |
| S3 | Polyvariant specialisation: one copy per argument-type combination, a size budget, and a generic fallback. | native tier |
| S4 | Range and integer-width analysis: general bounds-check elimination, u32/i32, overflow-free loops. | BCE, sha256-style code |
| S5 | Escape and lifetime analysis, whole-program: stack and scalar replacement, region and arena inference. | Goose #7, #11 |
| S6 | Closure analysis: lambda lifting, closure flattening, dead-capture removal. | Goose #12, I2 |
| S7 | Effect and purity analysis: reordering, CSE and LICM across calls. | native tier |
| S8 | Alias and mutation analysis: never-mutated arrays and tables as immutable or unboxed layouts. | layouts, B6 |
| S9 | Interprocedural constant propagation and dead-code elimination. | callgraph DCE |

The agreed order (`todos.md` "Order of work", step 6) is S1–S3 together with
P4 (speculation with guards plus safe deopt), then P3 and P5–P7, then S4–S9.
**Start with S1 and S2.** They unlock almost everything else.

## 2. Who does what (avoid overlap)

- **This track (new agent):** S1–S9, in their whole-program form.
- **Coordinating session, Goose table:** the *local* (intraprocedural) versions
  only: #11 local escape analysis, #12 local dead-capture removal, #10 local
  ranges, #9 destination passing plus the shared deopt mechanism. These run
  after G1/#13, #7, G2, #2 step 9 and `defcolumns`, so they are weeks of work
  away. When you reach S4, S5 or S6, check master for what has already landed
  and build on it; do not duplicate it.
- **P4 deopt:** Goose #9 builds the deopt mechanism and P4 reuses it. If S3 or
  P4 needs deopt before #9 lands, coordinate through the owner rather than
  building a second mechanism. `docs/internals/typed-deopt-publication-design.md`
  and `tools/callgraph-tier-a-deopt.ben` hold what exists today.
- The integration owner (the coordinating session, or the owner) merges to
  `master`. You commit on your task branch only.

## 3. Where to work

- Base: current `master` (at least `d3878098a`). Check with
  `/usr/bin/git -C /Users/pankajdoharey/Development/Projects/janet log --oneline -1 master`.
- Suggested: branch `feature/static-analysis`, worktree
  `/private/tmp/bender-sa`:
  `/usr/bin/git -C /Users/pankajdoharey/Development/Projects/janet worktree add -b feature/static-analysis /private/tmp/bender-sa master`
- Never edit, build or run agents in the main checkout
  (`/Users/pankajdoharey/Development/Projects/janet`).

## 4. What exists today (read these first)

Analysis pipeline (driver `tools/callgraph.ben`; module map in
`docs/internals/callgraph-modules.md`; about 8,000 lines in
`tools/callgraph-*.ben`):

- `tools/callgraph-walk.ben`: bytecode walk, call resolution and the call map.
  This is where S1 would replace name/constant-based resolution with a flow
  analysis.
- `tools/callgraph-graph.ben`: contracts, duplicate-channel unification, the
  fixpoint and `reachable-from`.
- `tools/infer.ben` (888 lines) with `tools/callgraph-inference.ben`:
  whole-program numeric type inference.
  - Lattice: `:unknown` > `:number` > {`:long`, `:double`}, plus `:bool`/`:nil`
    and C widths.
  - Arguments narrow callee params at call sites; conflicting sites widen to
    `:number`; returns flow through RETURN and tail calls to a fixpoint.
  - It already records closed table shapes (`tshapes`, `taccs`, `topened`) and
    nonnegativity (`nnp`).
  - It is number-centric. S2 generalises it to data shapes and nil-unions.
- `tools/callgraph-dce.ben`: the current dead-code elimination (S9 extends it).
- `tools/callgraph-profile*.ben`, `docs/internals/pgo-auto.md`: profile facts
  (P1/P2 done). P7 says static and profile facts reach AOT and JIT through
  *one* interface; design S1/S2 output with that in mind (a facts sidecar).
- Native consumers:
  - `tools/native-gen*.ben` (B1 Step 1 light frames;
    `docs/internals/native-general-tier-design.md`);
  - `tools/native-spec*.ben`;
  - `tools/loop-executor*.ben`;
  - Tier-A `tools/callgraph-tier-a*.ben`.

  Their refusal reasons are what the analyses must remove. Get them with
  `BENDER_EXEC_DEBUG=1` and `native-light.txt` next to an AOT build. See also
  `docs/internals/binary-trees-native-refusal-analysis.md` and
  `docs/internals/extended-suite-gap-analysis-2026-12-07.md`.
- Earlier designs to reuse or supersede explicitly:
  - `docs/internals/aot-typed-inference-design.md` (T2: guarded typed opcodes,
    whole-program AOT fixpoint, closures, type-facts sidecar, staleness) and
    its review `aot-typed-inference-review.md`. Check what of T2 landed
    before designing S2.
  - `docs/internals/annotation-advisor-spec.md`, `native-spec-s4.md`.
- Records (`defrecord`, Goose #2): record types are per-module identities.
  S2 should infer "this slot is record type R" so that step 9 (native typed
  field reads) can use it.

## 5. First deliverable: design doc, then a probe

1. **Design** `docs/internals/static-analysis-design.md`, covering S1 + S2 (+
   how S3 consumes them):
   - abstract domain;
   - contours and k-CFA policy, with selective k where profiles or the
     size budget justify it;
   - treatment of `def` vs `var`/`:redef` bindings;
   - `eval` and dynamic `require` / unanalyzed code (fail closed: unknown
     callers make facts unknown);
   - closures and fibers;
   - FFI;
   - the facts format and its consumers;
   - staleness (cache keyed the way P2 keys profiles);
   - analysis cost budget;
   - the no-go list.

   Owner decisions that bind the design:
   - keep correctness under redefinition: `def` constants get an identity
     check at attach time, `var`/`:redef` bindings keep a per-call guard;
   - native functions stay ordinary functions (`(type f)` is `:function`);
   - compiled code is VM-bit-exact;
   - no benchmark-specific code.
2. **Strong-tier review** of the design (`claude-opus-5-5`) before
   implementation.
3. **Probe:** a cheap upper-bound measurement before building the full thing.
   For example, hand-feed perfect S1/S2 facts for binarytrees, lru and the
   idiomatic I1 ports and measure what the native tier gains (instructions
   retired). Kill or reshape the plan if the bound is small.
4. Implement in gated steps, as new modules (`tools/sa-*.ben` or
   `tools/callgraph-sa-*.ben`), wired into `tools/callgraph.ben` and the build
   lists (Makefile, `meson.build`, amalgamation, `BENDER_INSTALLED_TOOLS`).

## 6. Rules (from the owner and AGENTS.md; mandatory)

- **Shell:** the user's shell wrappers break `cd` and `git` in agent shells
  (`_safe_eval: command not found`, exit 127).
  - Never `cd`. Use absolute paths, `/usr/bin/git -C <path>` and `make -C <path>`.
  - Chain commands with `&&`, not `;`. If `cat` or `rm` misbehave, use the
    Read tool or `/bin/rm`.
- **Files:** write files with the Write tool, not heredocs; heredocs have
  produced empty files.
- **Commits:** after every commit, check that `/usr/bin/git -C <worktree> log -1`
  is on *your* branch and that `show --stat HEAD` shows non-zero line counts.
- **Tests and long jobs:**
  - Run `make test < /dev/null`; without the redirect a suite hangs.
  - Never start background pollers or `until …; sleep` loops. Run each long
    job once and wait for it.
- **Machine:** 16 GB, shared with ML jobs and other agents. Run at most one
  heavy build or test at a time.
  - Gate on **instructions retired** (`/usr/bin/time -l`), not wall time.
  - Quotable millisecond panels only when the owner confirms the machine is
    quiet.
- **Gates per change:**
  - clang `make test < /dev/null`;
  - the targeted native suites;
  - `make test-callgraph-golden`; any golden diffs must be explained as
    intended.
  - No GCC or full test-executors run per change (batched later).
- **Merit:** A/B instructions and peak RSS vs the base master on the 11
  extended programs (AOT `--native --no-auto-pgo --no-jit`, run with
  `BENDER_NO_PROFILE=1`), plus `perf.ben` and matrix_statistics_loops, native
  and interpreter. Merge when the net result is non-negative; explain any
  row more than 3% worse by its cause. Also track the I1 idiomatic ports
  (`todos.md` I1; branch `bench/idiomatic-i1` at `263e4e944` if not yet on
  master), because idiomatic speed is the point of S1–S3.
- **Design:**
  - Optimisations are automatic and on by default; no new env flags beyond a
    kill switch.
  - Keep it compiling on Linux and Windows, with GCC and MSVC.
  - Source files at most 500 lines preferred, 1000 maximum. Do not grow
    oversized files; add modules.
  - Bender code you write is idiomatic Clojure-style (`let`, `reduce`, `->>`,
    `doseq`), not `var`/`set`/`while`. Existing `tools/` code is often
    imperative; don't copy that style into new modules.
- **Attribution:**
  - Commit subjects end with `(AI-authored)`.
  - Bodies end with `Co-Authored-By: <model> <noreply@anthropic.com>`.
  - Docs describe the work as agent-implemented.
- **Model tier:** compiler-semantics work and its reviews use the strong tier
  (Opus). Mechanical steps (builds, measurement runs, inventories) may use
  cheaper models.

## 7. Handoff format back to the integration owner

Report:
- branch, worktree, base and tip SHAs;
- files changed;
- every gate with its result;
- the A/B table (instructions, base vs tip, ratio per row, plus RSS);
- remaining dirty or untracked files;
- open follow-ups.

Record decisions that matter later in tracked docs (the design doc, `todos.md`
S-items with their commits), not only in temporary files.
