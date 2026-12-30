# Whole-program optimization: integration ledger

The [AI-authored performance assessment](wpo-performance-report.md) preserves
the 28 December 2026 response verbatim, including historical local links.
See [site data](../benchmark-performance.md) and [Spec progress](wpo-spec-progress.md).
Keep follow-up measurements and implementation changes separate from this archive.

## Stage 1 after `e703669d1`

AI-authored changes through `6e99a7deb`, tested on Apple ARM64:

* `make test-wpo-scalar-cfg` eliminated 897 managed allocations versus
  both disabled and forced-VM controls in each call mode. The forward
  path proof stops at 48 original instructions or 192 replayed rows.
  Passing an aggregate to an arbitrary function still requires its identity.
* `make test-wpo-direct` recorded 11 direct calls on a captured arm and
  zero on the unknown alternatives. A second closure with identical
  bytecode and a different seed retained its own environment. Immutable
  descriptor keys prevent duplicate light-frame registrations; numeric
  constants compare by their binary64 bits.

* Slot SSA intersects bounded sets of dominating branch facts. Entry
  guards survive loop backedges; local definitions lose their old facts.
  `make test-wpo-notes` checks diagnostics and artifact identity.
* A numeric leaf can use a Boolean/number join as a predicate. The mixed
  fixture recorded 33 loop-strip calls and one boxed caller hit, zero
  with forced fallback. `make test-wpo-register-c` also passed with
  `REGISTER_ARCH='-arch x86_64'` under Rosetta.
* Independent guarded calls can contribute operands to the same raw
  expression, including arithmetic following the last call. The wide
  fixture recorded 48 linked transfers and 70 arithmetic operations
  with strips disabled. Run `make test-wpo-unboxed` and then
  `make test-wpo-unboxed-parity`.
* On macOS ARM64 in a fresh checkout, `make DIRECT_JIT_LOOPS=1
  test-direct-jit-regions` recorded 19 entries and 1,847 iterations on
  the descending fixture. `make DIRECT_JIT_LOOPS=1 test-direct-jit`
  compared 1,024 exits in each direction, checking the complete frame,
  resume PC and remaining poll credit. These are execution counts;
  elapsed-time improvements have not been established.

## Published implementation at 02bae21bb

The [architecture guide](../architecture.md) summarizes the deployed compiler
paths. Read [build profiles](wpo-build-profiles.md), [early capture](wpo-early-capture.md),
[diagnostics](wpo-diagnostics.md), [native jobs](wpo-native-jobs.md) and
[direct JIT allocation](auto-jit.md#linear-scan-in-direct-arithmetic-regions)
for implementation details. The [original proposal](wpo-plan.md) and
[progressive SSA recommendation](wpo-progressive-typed-ssa.md) describe a
broader scope than the verified subsets below.

The AI-authored `02bae21bb` change extends the unsigned magnitude check
to ordinary, chained and loop-strip numeric returns. Check both helpers and
callers: Clang can turn an exponent-mask comparison back into `ucomisd`.
`make test-wpo-register-c REGISTER_ARCH='-arch x86_64'` checks raw MXCSR.
The local macOS `make -j4 -k test` passed. The [recursion rerun](../benchmark-archive.md#stage-1-recursion)
used the published Stage 1 executable with the earlier and current planners.

### Stage 1 after `18c9415c6`: executed subsets

The [capability review](wpo-stage1-coverage.md) keeps the user's 13
compiler and 12 progressive SSA categories separate from measured timings.

AI-authored changes on `wpo/integration` extend the following paths:

* `97158d679`, `81e1e851d`: ARM64 counted and scalar loops keep stable
  register or stack locations across latches. In a clean build with
  `DIRECT_JIT_LOOPS=1`, the wide scalar fixture recorded 19 entries and
  the wide reduction recorded 14. Run `make DIRECT_JIT_LOOPS=1
  test-direct-jit-regions test-direct-jit-counted` in a fresh checkout.
* `f2a14f20e`, `42bf07b9b`: executable edges drive numeric leaf branches
  and join diagnostics. `4137013fc` adds guarded closure candidates from
  SSA joins. `make test-wpo-direct test-wpo-notes` recorded 20 direct hits
  and zero after rebinding on Apple ARM64.
* `994c13d75`: `make test-wpo-scalar test-wpo-aggregate-parity` recorded
  14,315 allocations for local array writes versus 14,957 disabled or
  forced to fall back. This covers straight-line aliases and up to four
  fields. Interprocedural elimination remains open.
* `4ff0a4b4a`, `a0f96a676`: early SSA and production numeric leaves
  support additional comparisons and checked int32 bitwise operations.
  `a50a635ee` carries arithmetic between guarded calls with recovery at
  the first unretired PC. Run `make test-wpo-register-c test-wpo-early-native
  test-wpo-early-live test-wpo-early-tier test-wpo-unboxed test-wpo-unboxed-parity`.

The AI-authored component selector follows mutually recursive static
edges among eligible light-frame definitions. Components of 2–128
definitions can seed the existing guarded frame emitter. Each call
checks the live descriptor and passes the actual closure. This path
keeps tagged slots; it does not provide an unboxed recursive ABI.
At `808124235` component selection requires `BENDER_WPO_MUTUAL=1` as
well as the recursive pass, following the [timed regression](../benchmark-archive.md#stage-1-mutual-recursion).
The two-peer fixture recorded 205 and 197 internal calls with the probe
enabled, and zero with forced fallback or continuations disabled.

On macOS ARM64 with Clang, Python 3, SBCL, Chez and the original
public-domain Gabriel `takr.sc` in the Stalin benchmark checkout, run:

```sh
make test-wpo-recursive
make test-wpo-evidence ARGS="--takr $HOME/Development/Projects/stalin/benchmarks/takr.sc --out build/component-trace"
make bench-wpo-mutual ARGS="--takr $HOME/Development/Projects/stalin/benchmarks/takr.sc --out build/component-time"
```

Use fresh output directories and run timing alone. General CFG allocation,
universal SSA lowering and whole-program representation selection remain open.

### Stage 1: consecutive calls and temporary storage

AI-authored changes after `a8135b222` follow the user's request to keep
numeric values in registers. `BENDER_WPO_UNBOXED` can pass raw doubles
along up to three consecutive edges between verified helpers. On refusal
the generated code publishes completed results and pending pushes, then
resumes at the first unexecuted PC. In `make test-wpo-unboxed` the
three-call case checks 20 successful transfers in ten iterations plus
separate interrupt and recovery cases. Other calls use ordinary dispatch.

`BENDER_WPO_SCALAR` admits dynamic entry indices for local constructors
of one to four fields. Numeric consumers keep intermediate arithmetic in
double locals. A non-arithmetic array-only path can borrow boxed payloads
from the rooted frame during a verified interval without collection.
Stack storage has no GC header and cannot escape. The dynamic fixture in
`make test-wpo-scalar` measured 12,067 managed allocations versus 12,581
with replacement disabled or forced fallback on macOS ARM64. The separate
fixed-index fixture eliminated 517 allocations. Run
`make test-wpo-aggregate-parity test-wpo-unboxed-parity` for VM checks
and `make test-wpo-notes` for the opt-in compiler explanations.

### Register allocation and generated C

The [direct JIT](auto-jit.md#linear-scan-in-direct-arithmetic-regions)
now uses an AI-authored linear scan based on the user's example. The
portable AOT path leaves physical register assignment to the C compiler.
On ARM64 and x86-64 Clang with `FLT_EVAL_METHOD == 0`, standalone SSA
and production numeric helpers use scalar C locals under strict floating
point pragmas. Other configurations retain volatile rounding barriers.
The v5 standalone plan identity rejects stale v4 code. On NaN-boxed
64-bit hosts, bit classification avoids extra floating-point comparisons
on exact subnormals. The safe boxer still handles SSA NaN results.

On Apple Clang 21.0.0, ARM64, the generated `leaf_compute` fixture went
from 18 static `ldr dN`/`str dN` instructions addressing `sp` at
`a8135b222` to zero. Arithmetic uses `d0` and `d1`; the function still
saves general registers. This is a code-generation check, not a timing.
Reproduce from a built macOS checkout (the x86-64 run on Apple Silicon
requires Rosetta):

```sh
make test-wpo-early-native test-wpo-early-live test-wpo-early-tier
make test-wpo-unboxed test-wpo-unboxed-parity
make test-wpo-register-c
make test-wpo-register-c REGISTER_ARCH='-arch x86_64'
cc -O2 -std=c99 -fno-fast-math -ffp-contract=off -Isrc/include -Isrc/conf \
  -S build/early-compute.c -o build/compute.s
grep -E '(ldr|str)[[:space:]]+d[0-9]+|fadd|fsub|fmul' build/compute.s
```

### Stage 1: typed control flow, calls and escape analysis

AI-authored changes following the user's Stage 1 direction, based on
`4b301eb5b`. [Public guide](../compiler.md#what-stage-1-can-specialize).

| Area | Implemented | Remaining boundary |
|---|---|---|
| Whole-program analysis | Original-PC CFG and slot SSA, lexical targets, effects, bounded summaries | Dynamic calls retain conservative summaries |
| Progressive typing | Executable edges in early SSA, reopening opaque entries, fixed points on compiled slot SSA loops | General early loop capture and replacement of arbitrary bodies remain open |
| SBCL-style storage selection | Minimum conversion cut across numeric joins in guarded standalone C; static/live key v5 | Costs are static; general interprocedural storage selection remains open |
| Chez-style calls | Guarded `call1`, `calli`, `callk` for unary lexical targets; verified resumable self-recursion | Arbitrary mutually recursive closures still require runtime dispatch |
| Stalin-style escape analysis | Bounded lexical summaries propagate read extents and returned aliases. Local length folding requires independent stack and visibility proofs | Cross-call summaries are diagnostic; no general interprocedural allocation removal |
| Portable C | Verified numeric helper branches, predicate moves and joins, strict fallback | Guarded leaf helpers reject cycles, mutation, suspension and unresolved effects |
| Parallel native compilation | Existing independent C partitions and host jobs | The analysis itself is not fully parallel |

The standalone emitter checks signed immediate operands against decoded
original words and keeps the boxed reassembler's admission unchanged.
`slot-types.ben` uses unguarded entry facts for reports; only checked
numeric helper calls can seed numeric entry slots. A join cannot turn
an unknown incoming value into a proven predicate.

On macOS arm64, the AI-run scalar fixture recorded 12,045 managed
allocations with replacement versus 12,562 disabled or forced to the VM.
Of the 517 eliminated allocations, 32 were the new length case. This
fixture and the 422 VM/C comparisons establish coverage, not throughput.
Reproduce on a native-executor host with Python 3 and a C compiler:

```sh
make -j4 all
make test-wpo-early-native test-wpo-early-live test-wpo-early-tier
make test-wpo-direct test-wpo-closure-parity test-wpo-recursive
make test-wpo-unboxed test-wpo-unboxed-parity test-wpo-scalar test-wpo-aggregate-parity
make test
```

### Follow-up: Stage 1 selection and mixed scalar joins

The [recursive selection experiment](wpo-executor-evidence.md) recovered
ordinary native performance on three workloads. The separate AI-authored
SSA change propagates scalar representations through verified acyclic
definitions, moves and joins. Numbers and Booleans stay in their own
representations on homogeneous paths. A mixed join boxes its incoming
values; it cannot authorize unboxed numeric use. Values that could return
nil still require fallback. This change introduced plan identity v3.
This standalone lowering does not account for the recursion measurements.

### Earlier follow-up: Boolean representation in standalone SSA

The AI-authored C emitter derives Boolean representations from constants,
guarded comparisons, forwards and all-Boolean phi inputs in topological
order. An inferred type alone cannot authorize this path. Static and live
plans initially used identity v2. Recheck with `make test-wpo-early-native
test-wpo-early-live test-wpo-early-tier` and the ordinary `make test` suite.
General loop lowering, cross-function representation selection, arbitrary
aggregate elimination and universal typed SSA lowering remain open.
This change does not alter the seven benchmark switches or establish a speedup.

AI-authored implementation record under user direction. Preserve [the original plan](wpo-plan.md) verbatim. Its 17 sections describe the architecture; section 13 orders the work. Only one phase may be active. Every worker owns a separate branch and worktree, commits tests with changes, and reports its base, tip, scope, validation and status. Review and test each branch before merging into `wpo/integration`, then test the combined result before proceeding. Keep local `master` at the integration boundary until all phases pass; retest on master before a fresh full benchmark.

See [build profiles, execution tiers and compiler bootstrap](wpo-build-profiles.md)
for CLI examples, architecture diagrams, implemented policy, recommended
eventual defaults and benchmark interpretation.

See the [parallel AOT compilation strategy](wpo-parallelization.md) for the
stage-by-stage scheduling plan, safety constraints and acceptance checks.

## Documentation handoff to master

- [ ] At final integration verify all tracked `docs/internals/wpo-*.md`
  files, both verbatim archive digests, and the architecture diagram in
  [From Bender to C](../compiler.md) on local `master`. Refresh the guide
  as phases land. Use the implementation on the integrated commit as the
  authority. Reconcile competing branch descriptions against code and tests;
  publish only the current architecture. Keep historical notes and proposals
  in Git. Reserve `--internals` for optional local archive builds.
- [ ] Run `make test-bender-doc` and generate the site with the source URL
  for the integrated commit. Check `g-compiler.html`, the diagram and links
  to the matching compiler sources. After an authorized push to `master`, verify the Pages
  workflow and [hosted guide](https://selfdotsend.com/Bender/g-compiler.html).

## Backend constraint (user direction)

Keep the existing portable C implementation and C emission path throughout WPO.
Borrow LLVM techniques such as SSA, sparse propagation and summary-based analysis.
Do not switch backends, require LLVM libraries or tools, or route WPO through LLVM
IR. Extend Bender's own C compiler/runtime where necessary. Keep the existing
optional backend separate. Validate the ordinary C path without enabling it.

## Final regression benchmark only (updated user direction)

Merge each reviewed worker after its tests pass. Build and test the combined
phase tip before proceeding. Use correctness, generated-code and execution
counter checks during development. Skip intermediate timing panels.
After all phases, integrate into local master, rebuild and retest master,
then run the full sequential `make bench` regression comparison. Use the
pre-WPO baseline `db4b19936` and final master with identical settings, five
blocks and the existing 150-second cap. If a clean baseline is missing,
measure it at that final stage. Preserve reports and review failed/missing cells.
Never run competing panels concurrently. Mark timing interference explicitly.

Run `make test-wpo-compare` (Python 3), then
`python3 -B bench/wpo_compare.py OLD/report/results.csv NEW/report/results.csv > NEW/delta.csv`.
Exit 1 flags any slower median, lost accepted Bender cell or load warning;
exit 2 means no matching data. Treat each flagged slowdown as a lead.
Repeat affected cases on both commits in alternating order on an idle host.
If reproducible, bisect the phase's scoped changes with the same workload,
fix or hold the culprit and repeat the gates before promotion. Preserve
commit IDs and results under `../wpo-runs/` beside the integration checkout.

The retrospective queue was canceled by user direction. Phase 0 passed its
build and tests; partial timings at `../wpo-runs/p0-df354b17f.6UgyUX83/`
are unscored. No Phase 1–3 panel is required. The older reader panel used
different source and overlapped other work; it cannot be the clean baseline.

## Phase 0 — baseline and existing native work (complete)

- [x] Archive the original proposal; base `000b7f623238663f07a9f07325dc670dfbc48c24`.
- [x] Review hotpaths through `63d620748`. Local master independently advanced to `db4b19936`; its existing documentation was retained when bringing master into integration.
  - [x] Worker A: `wpo/p0-vector` (`../bender-wpo-p0-vector`, `0f8c290d3`), 9/9 VM assertions.
  - [x] Worker B: `wpo/p0-mutation` (`../bender-wpo-p0-mutation`, `690266463`), 9/9 VM assertions. Both workers started at `6f1fa5dfd`, finished clean and merged locally.
  - [x] Coordinator: `wpo/p0-qualify` (`../bender-wpo-qualify`, `63d620748` → `a4082f03f`). Restrict string slice leaf admission to built-in byte receivers before any callback. Native commit probe, leaf-call gate, Linalg freshness and identity, and 81 hotpath suite assertions passed. Both fixtures matched VM/native/forced fallback, with positive native operations in all eight named functions.
- [x] Validate scoped branches, merge qualified changes locally and verify generated Linalg. Worker merges: `0f8c290d3`, `fbf6184e2`, `7c2f31ca0`. Integration checkout: `../bender-wpo` on `wpo/integration`.
  - [x] `make test-wpo-parity` at `df354b17f`: both integrated fixtures matched VM, native and forced fallback with positive native operations.
  - [x] `make test-callgraph-golden CALLGRAPH_GOLDEN_BASE=db4b19936` at `b6dcd299e`: 542 cases byte-identical. Only this ledger changed since `df354b17f`.
  - [x] Combined `make -j4 -k test` passed (268 test files including serial, 48 examples); `make test-clojure-compat` passed 143 assertions.
- [x] All three scoped tips integrated; no timing claim from the overlapping benchmark.

## Phase 1 — diagnostic SSA (complete)

- [x] A: `wpo/p1-cfg` in `../bender-wpo-p1-cfg`, `1424ffcf2` → `a0b662154`, clean and merged. `./build/bender test/suite-wpo-cfg.ben` passed 51/51. Captured parent frames are conservatively refused.
- [x] B: `wpo/p1-ssa` in `../bender-wpo-p1-ssa`, `1424ffcf2` → `a6bb6cbf1`, clean and merged. `./build/bender test/suite-wpo-ssa.ben` passed 35/35 before and after integration. Bounded pruned SSA includes entry versions, loop and join inputs, opaque conditional writes and reverse def-use links.
- [x] C: `wpo/p1-identity` in `../bender-wpo-p1-identity`, `1424ffcf2` → `1bbf5537b`, clean and fast-forwarded. `./build/bender test/suite-wpo-identity.ben` passed 99/99 before and after integration. Versioned diagnostic keys cover exact source/dependency bytes, compiler ID, lexical path and original PC. Bytecode comparison is separate; these keys alone cannot authorize persisted profile reuse.
- [x] Coordinator: [analysis-only reports](wpo-diagnostics.md), 20/20 integration assertions. The driver analyzed all 5 nbody-tvec and 9 FASTA children; both root frames explicitly refused due to captures. No emission changes.
- [x] Combined `afc6cdc5e`: `make -j4 test-install-aot`, `python3 -B test/meson-aot-manifest.py`, all 205 focused assertions, and `make test-wpo-parity` passed. Both parity fixtures matched across VM, native and forced fallback. `make test-callgraph-golden CALLGRAPH_GOLDEN_BASE=f6e37b744` passed 542 byte-identical cases. All three worker tips are ancestors of the tested commit.
- [x] `make -j6 -k test` exited successfully including serial checks (272 test files, 48 examples); six upstream files passed 143 assertions.

Worker contract: `cfg/build d` returns `{:rows rows :preds preds :reachable flags :slotcount n}` with arrays indexed by original PC, decoded `:uses :defs :may-defs :successors`, sorted unique predecessor PCs and boolean reachability. `ssa/analyze graph` returns `{:values values :phis phis :uses uses}`; uses indexed by PC. Unsupported inputs raise errors. `identity/site unit path pc` returns an immutable site key from a versioned unit identity, lexical child-index path and original PC. All analysis is diagnostic.

Rerun from the checkout root on a native-executor host with the usual build dependencies and a host C compiler: `make -j4 all`, `make test-wpo-parity`, `make -j4 test`. The VM assertions are ordinary `make test` suites. Run `make NATIVE_EXECUTORS=1 NATIVE_COMMIT_PROBE=1 test-native-commit-probe` separately for the C callback refusal check. Phase 0 qualification overlapped the older benchmark; do not use that timing run as a clean comparison.

## Phase 2 — interprocedural effects (complete)

- [x] A: `wpo/p2-effects` (`../bender-wpo-p2-effects`, `736fba3ce` → `1d3398a15`), clean and merged. `test/suite-wpo-effects.ben` passed 104/104. Reachable local effects include hidden callbacks and possible errors.
- [x] B: `wpo/p2-targets` (`../bender-wpo-p2-targets`, `736fba3ce` → `aa3622180`), clean and merged. `test/suite-wpo-targets.ben` passed 16/16. Self and lexical child targets resolve through SSA moves and agreeing joins; upvalues and conflicting targets stay unknown.
- [x] C: `wpo/p2-summaries` (`../bender-wpo-p2-summaries`, `736fba3ce` → `ec2ca5fe2`), clean and merged. `test/suite-wpo-summaries.ben` passed 34/34. Bounded reverse-edge propagation includes recursion and preserves known effects alongside `:unknown`.
- [x] Coordinator: merged reviewed branches and composed per-unit reports including variadic packing callbacks. All 395 assertions across ten WPO suites passed. The FASTA and nbody-tvec diagnostic still leaves all explicit child call sites unresolved (including callable containers); both roots refuse captured frames. Measure progress against this in Phase 3. No code generation changes.
- [x] `b022907c5` passed installation, native parity, 542 golden cases against `736fba3ce`, 143 upstream assertions and `make -j6 -k test` (276 test files and 48 examples including the serial gate).

## Phase 3 — constructor and binding provenance (complete)

- [x] A: `wpo/p3-bindings` in `../bender-wpo-p3-bindings`, `25e2ef131` → `2611e1491`, clean and merged after 74/74 binding assertions (default, legacy codegen and GC verification) and loader compile-GC checks. The coordinator ran 24/24 cross-check assertions using this compiler. FASTA and nbody-tvec yielded 69 and 81 declarations respectively and 76/76 combined capture reads matched by owner path, name and slot. These are diagnostic agreements only.
- [x] B: `wpo/p3-provenance` in `../bender-wpo-p3-provenance`, `25e2ef131` → `5cb9b75a4`, clean and merged. 29/29 provenance assertions passed. Intraprocedural candidate kinds only; unknown and conflicting evidence stays absent.
- [x] C: `wpo/p3-captures` in `../bender-wpo-p3-captures`, `25e2ef131` → `3a0d56a6d`, clean and fast-forwarded. `test/suite-wpo-captures.ben` passed 42/42 before and after integration. `captures/index-unit` tracks environment forwarding and possible `setu` across siblings. Its flag excludes owner-local writes and cannot prove immutability.
- [x] D: `wpo/p3-cross` in `../bender-wpo-p3-cross`, `c845351bc` → `60e1fa54f`, clean and merged after 20/20 tests. Local analysis sees only the store in `make-vec`. Cross-call analysis reports 33 candidate accesses in `advance`, 9 in `offset-momentum`, 15 in `energy`. These candidates do not authorize check removal. The combined 15 WPO suites passed 587 assertions.
- [x] Coordinator: integrated `98ab739af` passed build, installed AOT, parity, comparison tests, upstream compatibility, 542 golden cases against `25e2ef131`, 281 test files and 48 examples. Captured parents remain excluded from ordinary SSA; candidates remain diagnostic.
  - [x] Intermediate integration `177455f8c` (A–C only): `make -j3 all`, 564 assertions across 14 WPO suites and `make test-loader-compile-gc` passed. Legacy-codegen bindings passed 74/74 and GC/heap-verified origins passed 24/24. Two fresh processes produced byte-identical reports for both Phase 0 fixtures. The binding worker also reported a successful full suite on an earlier build; the final Phase 3 suite remains required.

## Pending, in order

The [Stalin optimization addendum](wpo-stalin.md) records user-proposed
extensions, the evidence for them and acceptance tests. Expand its numbered
items into the matching phase's task tree. Phase 9 is the only active
phase. Preserve the original 17-section proposal unchanged.

### Required across phases: PGO feedback on successive compilations

User requirement: when profile collection and reuse are enabled, persist observations from build N's execution and automatically use compatible evidence in build N+1's WPO decisions. Repeat this cycle after recompilation. Preserve the verbatim proposal separately.

- Phase 1: give functions and original-PC sites reproducible identities independent of slot versions, emission order and generated native addresses. Track bytecode, dependency, compiler and profile-format compatibility.
- Phases 2–7: separate observed facts from verified facts. Share the existing profile validation path where possible. Profile data may rank candidates; it cannot authorize removing guards, changing effects or skipping fallback.
- Phase 8 gate: commit a reproducible build/run/rebuild test with a constrained budget and two competing sites. Show that training A changes the next build's actual specialization selection, then training B redirects the following build. Record profile provenance, accepted/rejected evidence and decisions. Require identical program results under reversed inputs and forced fallback.
- Phase 9 gate: repeat across fresh compiler processes and warm caches. Include profile changes in plan cache invalidation. Test changed code at the same name/line, stale dependencies, ambiguous identities, malformed data, missing profiles and disabled reuse. No incompatible evidence may influence selection; retain deterministic static compilation without a usable profile and explicit errors for malformed user-specified profiles.

## Phase 4 — guard hoisting and nested-loop scalarization (complete)

- [x] A: `wpo/p4-bounds` in `../bender-wpo-p4-bounds`, `5543bc451` → `ec246d907`, clean and fast-forwarded. `BENDER_WPO_TVEC_BOUNDS=1` hoists proven typed-vector bounds to strip entry. Unknown and negative ranges retain checks. On a native-executor host with a C compiler, `make test-wpo-bounds` passed 25 assertions, generated C checks, native execution and entry refusal probes, forced fallback and GC verification. The coordinator also ran the script before integration.
- [x] B: `wpo/p4-nest` in `../bender-wpo-p4-nest`, `5543bc451` → `e13709054`, clean and merged after independent 48/48 assertions. `BENDER_WPO_NEST=1` caches up to eight invariant numeric reads after their first successful checks in a read-only nest. Stores, calls and typed receivers are excluded. A strip exit drops the cache.
- [x] Combined `make test-wpo-loop-parity` passed 14 cases with four executing kernels. Generated C contains each optimization only in the requested modes. Forced boxed execution and native execution match the VM.
- [x] C: `wpo/p4-parity` in `../bender-wpo-p4-parity`, `5543bc451` → `823ffd224`, clean and merged after independent rerun. On a native-executor host with a C compiler, `make test-wpo-loop-parity` passed 13 cases with A integrated, including emitted bounds guards only when enabled, disabled identity, native probes, forced boxed fallback, mutation order and error PCs. Repeat after B lands; its switch had no effect yet.
- [x] Coordinator: `ca0f83bb8` passed the combined build, installed AOT, Meson manifest, bounds and loop parity gates, native nests and WPO parity with both switches off and on, 542 byte-identical golden cases against `5543bc451`, upstream compatibility, 283 test files and 48 examples. The bounds worker's scoped GC timing failure passed in isolation and on the integrated run.

## Phase 5 — direct closure calls and captured state (complete)

- [x] A: `../bender-wpo-p5-direct`, `d9eaee7fa` → `wpo/p5-direct` `b54f19053` → `wpo/p5-direct-wiring` `783a7a77f`. The first commit alone failed the emission check as expected; the complete pair passed before and after integration. Run `make test-wpo-direct` on a native-executor host with a C compiler. `BENDER_WPO_DIRECT=1` guards plain calls to selected fixed-arity light-frame closures; the live closure supplies its environment. FASTA's upvalue writer remains outside this path.
- [x] B: `../bender-wpo-p5-state`, `wpo/p5-state` `d9eaee7fa` → `38b43fe35`, clean and merged after independent rerun. `BENDER_WPO_STATE=1` specializes a straight-line numeric prefix in one validated environment with immediate write-through. Run `make test-wpo-state` on a native-executor host with a C compiler and Python 3. Eight exact resume PCs passed; 11 writes versus zero under forced fallback. FASTA recorded 8,000 native entries and 104,000 retired words.
- [x] C: `wpo/p5-parity` in `../bender-wpo-p5-parity`, `d9eaee7fa` → `7cacfd207`, clean and merged after independent rerun. On a native-executor host with a C compiler and Python 3, run `make test-wpo-closure-parity`. Ten fixture/mode combinations passed including FASTA N=1000, mutation, park/resume, GC and fallback. Repeat after A/B with feature-specific execution checks; the base ignores both switches.
- [x] Coordinator: integrated `5b1e46730` passed both feature gates separately and together, installed AOT after correcting nested import validation, closure and loop parity, upstream compatibility, 542 golden cases against `d9eaee7fa`, 285 test files and 48 examples.

## Phase 6 — shared unboxed internal calls (complete)

- [x] A: `../bender-wpo-p6-leaf`, `wpo/p6-leaf` `399d6db52` → `0596d64c2`, clean and merged after independent rerun. `BENDER_WPO_UNBOXED=1` shares a guarded C helper for fixed-arity, capture-free straight-line numeric leaves. On a native-strip host with a C compiler run `make test-wpo-unboxed`. Three sites in two callers shared one helper; 126 strip hits, 126 boxed-executor hits with strips disabled, zero forced-deopt hits. This dedicated fixture supplies positive evidence absent from the general parity fixture.
- [x] B: `../bender-wpo-p6-rec`, `wpo/p6-rec` `399d6db52` → `176a01202`, clean and merged after 18 verifier checks and C recovery tests. Run `make test-wpo-recursive` on AArch64 with Clang (GCC execution unverified). `BENDER_WPO_RECURSIVE=1` completed 94,637 raw fib calls and 14,684 tak calls. Equivalent definitions shared one executor with both tiers enabled. Mutable cross-definition takr calls are excluded; optionally set `WPO_RECURSIVE_TAKR_SOURCE` to the canonical `takr.sc` with Python 3 available.
- [x] C: `wpo/p6-parity` in `../bender-wpo-p6-parity`, `399d6db52` → `5843c913f`, clean and fast-forwarded after independent rerun. On a native-executor host with a C compiler and Python 3 run `make test-wpo-unboxed-parity`. Ten fixture/mode combinations passed including repeated callers, recursion, exceptional numeric inputs, rebinding, GC, interrupts, forced fallback and disabled artifact identity. Both switches are inert on this base; repeat with execution checks after A/B.
- [x] Coordinator: integrated `43a1a09b0` passed build, installed AOT, Meson manifest, shared and recursive execution gates, parity, legacy private calls, 542 golden cases against `399d6db52`, upstream compatibility, 287 test files and 48 examples. The leaf worker's GC timing assertion passed on isolated reruns and in the combined suite.

## Phase 7 — escape analysis and scalar replacement (complete)

- [x] A: `../bender-wpo-p7-escape`, `wpo/p7-escape` `901572e3e` → `d352fb786`, clean and merged after 58/58 independent checks. Integrated report suite passed 23/23. The tree fixture reports escaping arrays. Callable aggregate access and ambiguous aliases remain conservative.
- [x] B: `../bender-wpo-p7-scalar`, `wpo/p7-scalar` `901572e3e` → `2f3e119d6`, clean and merged after independent rerun. On a native-executor host with Python 3 and a C compiler run `make test-wpo-scalar`. `BENDER_WPO_SCALAR=1` reduced fixture allocations from 12,428 to 11,943; forced fallback restored 12,428. The 20-check cross-suite verifies all eight definitions. General SSA classifies two callable reads as exposure; the independent verifier proves fixed built-in reads in these straight-line functions under numeric entry guards.
- [x] C: `../bender-wpo-p7-parity`, `wpo/p7-parity` `901572e3e` → `3ab0aab5e`, clean and fast-forwarded after independent rerun. On a native-executor host with a C compiler, run `make test-wpo-aggregate-parity`. Six combinations passed for objects and distinct tree nodes, including GC and forced fallback. The worker's optional full run timed out during C compilation. Repeat with scalar replacement and run the complete suite before closing Phase 7.
- [x] Coordinator: `240d774e2` passed build, installed tools with scalar replacement off and on, Meson manifest, allocation counts, aggregate/unboxed/closure parity, 542 golden cases against `901572e3e`, upstream compatibility, 289 test files and 48 examples.

## Phase 8 — profile-guided specialization budgets (complete)

- [x] A: `../bender-wpo-p8-budget`, `wpo/p8-budget` `80e6eb1e7` → `6bca5ba47`, clean and merged after 99/99 independent assertions. Integrated `BENDER_WPO_PGO=1 BENDER_WPO_SCALAR=1 BENDER_WPO_BUDGET=1` with `--no-auto-pgo` selected ID 1 over ID 2 in the cycle fixture and returned `2409 5925`. Counts only rank verified candidates. Default budget 64, hard cap 256; skip scalar selection above 16,384 definitions.
- [x] B: `../bender-wpo-p8-feedback`, `wpo/p8-feedback` `80e6eb1e7` → `bd1800db0`, clean and merged after `make test-wpo-feedback`. Newest compatible build epoch supplies call counts. Opaque dependencies force static ranking; see [feedback limitations](pgo-auto.md).
- [x] C: `../bender-wpo-p8-cycle`, `wpo/p8-cycle` `80e6eb1e7` → `beca75d99` reproduced the missing budget on the base. Coordinator integrated `0976ab96a` on `wpo/p8-cycle-epoch`, updated the test for stable output paths and per-build counts, then fast-forwarded `a5757e294`. `make test-wpo-pgo-cycle` (native host, C compiler, Python 3) verified tuple → array (1,000 vs 7 calls) → tuple (4,000 vs 11), generated registration, native operations, reversed inputs, forced fallback, stale rejection and disabled reuse.
- [x] Coordinator: integrated `a5757e294` passed the successive selection and feedback checks, installed AOT with both switches off and on, Meson manifest, scalar/aggregate parity, upstream compatibility, 542 golden cases against `80e6eb1e7`, 292 test files and 48 examples.

## Phase 8.5 — compiler profiling and scalability (complete with deferred work)

User direction: defer further memory optimization and proceed to Phase 9.
Retain the measurements and leave forced GC and parallel builds off by
default. Outstanding memory, PGO timing and wider parallelization work below
is follow-up. Require the integrated correctness run before merging Phase 9.

Parallel preparation: A instruments the callgraph driver, B builds the scaling
fixture, C evaluates independent native C compilation jobs. The coordinator
owns the end-to-end driver, Trinexraft reproduction and integration. Use
the measurements to assign the targeted optimization before closing this phase.

On macOS or Linux with Python 3.10+, a native host compiler and `make all`,
run `make test-wpo-compile`, then `python3 -B bench/wpo_compile.py /absolute/main.ben --out ../wpo-runs/compile-baseline`.
Use a fresh output directory. The driver clears Bender overrides, isolates
the cache and disables auto-PGO. `summary.json` records elapsed time, CPU
and peak RSS from `wait4` (not simultaneous process-tree memory).
`stages.tsv` contains elapsed seconds and work units; `callgraph.ben`
includes its nested stages, and `cc-link` includes C compilation and linking.
`build.log` retains compiler output. The driver does not run the application.

AI-authored plan requested by the user. Trinexraft's `./run.sh build`
with `BENDER_NO_PROFILE=1` and compiler `60c75ee09` took 1,585.70 s wall,
1,531.50 s user and 21.34 s system time. The `db4b19936` run was stopped
after 25 minutes. These observations establish a latency problem; they
cannot establish a WPO regression or identify the bottleneck.

- [x] **Profile the build.** `wpo/p85-stages` in `../bender-wpo-p85-stages`,
  `cf2b86f8f` → `f0f573a9c`, clean and merged after independent checks.
  `make test-wpo-stages test-wpo-compile` passed at integration. Added wall and CPU times, peak memory
  and work counters for loading, call graph construction, inference,
  specialization, C emission, C compilation and linking. Verify that
  disabling instrumentation preserves generated artifacts and CLI output.
- [x] **Scaling fixture.** `../bender-wpo-p85-scale`, `wpo/p85-scale`
  `cf2b86f8f` → `581ea84d8`, clean and merged after five independent tests.
  Run `make test-wpo-scale` with the same prerequisites as above. Generate
  inputs with `python3 -B bench/wpo_scale.py --out build/scale4096 --definitions 4096 --density 8`
  and pass `build/scale4096/main.ben` to the measurement driver.
- [x] **Reproduce scaling.** Vary function count and call density independently.
  Capture fresh-process, cache-disabled baselines with fixed compiler flags
  and host settings. Include Trinexraft when available.
- [x] **Reduce repeated work.** Rank stages by measured cost. Investigate
  repeated graph scans, inference iterations, serialization and allocation.
  Fix the highest-cost confirmed issue and add a work-count regression test.
  - [x] D: `wpo/p85-affine`, base `47b97ccb2`, tip `7a39c15d3` in
    `../bender-wpo-p85-affine`, clean, merged at `c9b398548` after 44 assertions.
    The AI-authored span index replaced per-definition
    full-text searches in the affine pass. AI-run serial cold builds at this
    base on macOS arm64, single observations in `../wpo-runs/47b97ccb2-*`:

    | Fixture | Total seconds | C transform seconds | C compile/link seconds |
    |---|---:|---:|---:|
    | scale512d1 (density 1) | 4.162 | 1.964 | 1.654 |
    | scale512 (density 8) | 4.328 | 1.984 | 1.625 |
    | scale4096 (density 8) | 145.056 | 124.256 | 12.159 |

    The transform stage includes scan, clip and affine passes. This table
    does not isolate an individual pass or establish Trinexraft's bottleneck.
    At `c9b398548` the respective transforms took 0.011, 0.017 and 0.122 s;
    the largest build took 21.935 s. `diff -qr` found identical `app-native`
    trees for all three pairs. These single runs overlapped a Trinexraft build.
  - [x] E: `4348619c3` removes repeated all-parameter updates for unknown
    calls during S1. The AI-authored regression passed 134 assertions.
    Treat concurrent Trinexraft probes as diagnostic only: the initial process
    can load later tools lazily from the changing integration checkout.
    AI-run `4348619c3` probe of Trinexraft `4c3c1c64b` (`main.ben` via
    `bench/wpo_compile.py`, macOS arm64) succeeded in 331.399 s wall,
    319.220 s user, 9.388 s system, 2,333,605,888 bytes peak RSS.
    S1 took 108.497 s (7,284 definitions), executor emission 96.112 s
    (571 executors), C transformation 0.229 s (38,173,190 bytes), and
    compilation/linking 121.446 s. The earlier `run.sh` build used a
    different invocation and compiler. No paired speedup is inferred.
    The concurrent `47b97ccb2` probe with the same driver finished in
    1,447.372 s (S1 1,023.378 s, emission 184.450 s, cc-link 229.312 s,
    peak RSS 2,665,594,880 bytes). `diff -qr` on the two `app-native`
    directories found no differences. The 4.37× elapsed ratio includes
    differing contention and late tool loading; it is diagnostic only.
  - [x] F/G: from `60de274af`, `wpo/p85-cfa` (`../bender-wpo-p85-cfa`,
    `ca199c2f8`) caches static call inputs while reading live analysis facts;
    `wpo/p85-emit` (`../bender-wpo-p85-emit`, `a023bc9ba`) indexes dominator
    membership. Both clean, 168 independent assertions passed, integrated at `e8a03c61e`.
    AI-run `e8a03c61e` Trinexraft probe with the same driver and auto-PGO
    disabled: 248.024 s wall, 237.358 s user, 7.605 s system. `diff -qr`
    matched the `4348619c3` native tree. S1 took 98.894 s, executor emission
    17.178 s, C compile/link 125.884 s. Peak RSS increased from 2,333,605,888
    to 3,357,720,576 bytes. Investigate memory before increasing concurrency.
    These single observations do not measure PGO or planner speedups.
  - [ ] **Trinexraft peak memory follow-up (deferred by user).**
    Peak RSS rose from 2.17 GiB at `4348619c3` to
    3.13 GiB at `e8a03c61e` (about 44%). Before raising concurrency:
    - [x] Repeat isolated clean serial builds with identical source, flags,
      compiler and disabled PGO. Compare baseline, CFA caching alone,
      dominator indexing alone and both changes. Record run-to-run variation.
      AI-authored harness: `make test-wpo-memory` on macOS/Linux with
      Python 3.10+, `ps`, `diff`, Git history including `4348619c3`, and
      `make all`. Run `python3 -B -u bench/wpo_memory.py /absolute/main.ben --out ../wpo-runs/memory-286d2152e --repeats 2`
      with a fresh destination. Alternate order, compare all native trees
      against the first, sample process-group RSS every 0.5 s (`rss.tsv`,
      shared pages may count twice), and use `summary.json` for `wait4`.
      All eight AI-run macOS arm64 builds of Trinexraft completed with
      byte-identical `app-native` trees. The baseline here retains the
      one-time parameter sweep and affine rewrite. Each pair lists the
      forward and reverse trials; group RSS is the mean of sampled peaks.

      | Tool changes | Wall seconds | `wait4` peak GiB | Group peak GiB |
      |---|---:|---:|---:|
      | Neither | 321.02 / 325.54 | 2.602 / 2.438 | 2.936 |
      | CFA cache | 303.08 / 311.68 | 2.807 / 2.538 | 3.048 |
      | Dominator index | 235.99 / 237.61 | 2.907 / 2.640 | 3.424 |
      | Both | 223.04 / 222.53 | 3.030 / 2.930 | 3.556 |

      Both changes together lowered mean wall time 31.1% and raised mean
      `wait4` peak RSS 18.2%. The earlier 44% difference did not reproduce.
      All sampled process-group peaks followed `mkimage.ben` during the
      compile/link interval. Compiler-only peaks varied by stage. Two runs
      per variant cannot identify which live allocations caused the increase.
      Check transient CFA cache lifetime and dominator storage independently.
      - [x] AI-authored storage changes from `3ae15906d`: `wpo/p85-dom-memory`
        (`../bender-wpo-p85-dom-memory`, `7107dc524`) packed membership
        indexes, and `wpo/p85-release` (`../bender-wpo-p85-release`, `21c53b520`)
        released transient CFA plans. Both clean at handoff; independent
        integrated checks passed 196 assertions at `0ace3d5bf`. The bounded
        fixtures reduced index payload from 1,190 to 170 bytes and retained
        cache entries from 281 to zero. These are local measures only.
        Repeat the serial comparison above with `--baseline 3ae15906d` and
        a new output directory to isolate these storage changes.
        AI-run results at `7bc48c6ef`, two serial builds per variant,
        `../wpo-runs/memory-7bc48c6ef`. All eight native trees matched.

        | Storage change | Mean wall s | Mean `wait4` peak GiB | Mean sampled group peak GiB |
        |---|---:|---:|---:|
        | Neither | 232.58 | 2.506 | 3.011 |
        | Release CFA caches | 228.10 | 2.729 | 2.958 |
        | Packed indexes | 225.94 | 2.632 | 3.088 |
        | Both | 226.88 | 2.699 | 2.908 |

        The earlier single-run 22% reduction did not reproduce. With both
        changes `wait4` peak rose 7.7% while sampled group peak fell 3.4%.
        Group peaks again followed `mkimage.ben`. Neither measure establishes
        a consistent whole-build memory saving with only two trials.
        To isolate GC immediately before spawning the C toolchain, run
        `make test-wpo-memory` and `python3 -B bench/wpo_memory.py /absolute/main.ben --gc-pair --repeats 2 --out ../wpo-runs/precc-pair`.
        Both arms use the current tools. Only the experimental arm sets
        `BENDER_AOT_PRE_CC_GC=1`; check `pre-cc-gc` time and group peak.
        AI-run `a27931c7f` comparison (two builds per arm, identical native
        trees): collection took 0.567 and 0.574 s. Mean wall time was
        234.69 s off vs 232.16 s on; mean `wait4` peak 2.498 vs 2.689 GiB;
        mean sampled group peak 2.437 vs 2.951 GiB. No observed memory
        benefit; keep forced collection disabled. For the planner comparison
        use `--jobs-pair` instead of `--gc-pair` with `--out ../wpo-runs/jobs-pair`.
    - [ ] Attribute peaks by stage and process. Track live and retained CFA
      tables, dominator buffers, generated C, GC and C compiler memory.
      Report simultaneous process-tree RSS separately from `wait4` peak RSS.
    - [ ] Test bounded storage or earlier release where justified. Add a
      reproducible regression check and verify artifact identity and latency.
    - [ ] Record before/after results, residual costs and a justified worker
      memory budget. Validate it across job counts before enabling more jobs.
  - [ ] Measure profile discovery, compatibility validation, merging and replay
    separately with fresh, compatible and stale evidence. Evaluate independent
    compiler analysis and emission jobs alongside C compilation; preserve ordered
    reductions and verify against the serial path.
- [x] **Evaluate multicore builds.** Compare one job with bounded parallel
  jobs for independent work in expensive stages. Preserve macro ordering,
  deterministic output, error reporting and a serial path. Record peak
  memory and retain parallelism only where measurements justify it.
  - [x] [Prototype](wpo-native-jobs.md): `../bender-wpo-p85-jobs`,
    `wpo/p85-jobs` `cf2b86f8f` → `5809ad673`, clean and merged after
    five tests. Run `make test-wpo-native-jobs` on a native host with
    Python 3 and a C compiler. The production CLI remains unchanged.
  - [ ] **[AOT compile planner](wpo-parallelization.md) (user requirement).** Schedule independent
    jobs from a dependency graph. Prioritize expensive ready work, bound
    concurrency and memory, and keep macro expansion and final linking ordered.
    H: scheduler. I: object compilation and staged linking. J: identify safe
    balanced native translation units. Preserve serial compilation for unsupported
    inputs and small builds. Test deterministic output, failure cleanup and
    actual overlap. Measure end-to-end wall time and peak memory at multiple
    job counts before changing defaults.
    - [x] H: `wpo/p85-planner` in `../bender-wpo-p85-planner`, clean,
      `e8a03c61e` → `0dbe7b446`. Independent rerun passed 49 assertions.
      The scheduler prioritizes ready tasks by cost with input-order ties.
      Each batch waits for its slowest process; optional memory limits use
      task estimates. End-to-end AOT qualification is still pending.
    - [x] I: `wpo/p85-objects` in `../bender-wpo-p85-objects`, `e8a03c61e`
      → `7ffd61267`, clean, 49 independent assertions. `make test-wpo-aot-jobs`
      passed on macOS with the integrated driver. `BENDER_AOT_JOBS=2` opts
      into launcher and native object compilation followed by ordered linking.
      Default builds remain serial. No end-to-end speedup claimed.
      AI-run `3849f398f` Trinexraft comparison (`../wpo-runs/jobs-pair`,
      `--jobs-pair --repeats 2`, no PGO, order 1/2/2/1): all four native
      artifact trees matched. Means below; CPU includes user and system.

      | Jobs | Wall trials (s) | Mean wall (s) | CPU (s) | CC/link (s) | `wait4` peak GiB | Sampled group peak GiB |
      |---|---|---:|---:|---:|---:|---:|
      | 1 | 231.31 / 268.30 | 249.80 | 244.62 | 134.83 | 2.27 | 2.50 |
      | 2 | 247.67 / 254.24 | 250.96 | 247.49 | 134.85 | 2.49 | 2.43 |

      The difference is smaller than run-to-run variation. Retain serial
      defaults. More jobs cannot increase concurrency on the current two
      independent C inputs. These runs do not measure parallel WPO or PGO.
    - [x] J feasibility: `wpo/p85-partition` in `../bender-wpo-p85-partition`,
      `e8a03c61e` → `554b09db8`. `make test-wpo-compile-partition` passed.
      The AI-authored analyzer found 108 recognized cross-bucket references
      in a hypothetical four-way Trinexraft split. No split is emitted.
    - [ ] Define emitter ownership of shared descriptors, TLS counters,
      cross-unit declarations, preprocessing state and registration order
      before allowing more than two simultaneous translation units.
- [x] **Gate Phase 9.** `3849f398f` passed 300 test files, 48 examples,
  542 byte-identical golden cases against `cf2b86f8f`, upstream compatibility,
  installed tools, planner, memory, scaling and PGO checks. Document before/after clean-build times and work
  counts, verify generated-code identity for behavior-preserving changes,
  run differential and full correctness tests, and record remaining costs.
  These targeted compiler measurements leave the full cross-language
  benchmark scheduled for final integration only.

## Phase 9 — incremental development builds (complete within documented limits)

AI-authored worker changes based on `d80888128`, independently reviewed and
tested before integration. All four worker trees were clean at handoff:

| Branch (worktree under `../bender-wpo-`) | Tip | Independent evidence |
|---|---|---|
| `wpo/p9-summary` (`p9-summary`) | `f9339369b` | selective inference, profile and dependency tests with shared cache |
| `wpo/p9-objects` (`p9-objects`) | `0350313ea` | 49 object and link assertions with shared cache |
| `wpo/p9-cycle` (`p9-cycle`) | `2b1854097` | serial and two-job baseline fixture, edits and disabled parity |
| `wpo/p9-partition` (`p9-partition`) | `ea6167bbc` | 32 executor bodies across four units, native and forced fallback |

On macOS with Apple Clang, Xcode linker, `/usr/bin/openssl`, Python 3 and
`make all`, run `make test-wpo-incremental-summary test-wpo-native-partition test-wpo-incremental test-wpo-incremental-parts`.
Integrated tests observed zero compiler and linker launches on warm builds,
one launcher rebuild on a leaf edit and two object rebuilds on a shared edit.
The 512-definition split fixture reused all five objects and the executable,
then reused two of three secondary units after a kernel edit. It avoided
7,428 inference instruction visits warm; unsupported functions still scan.
These are work counts, not elapsed-time measurements. The cache still runs
dependency preprocessing and toolchain probes. Other toolchains currently
compile without object reuse. Use only a trusted private local cache.

With the same prerequisites, `make test-wpo-rebuild` runs the AI-authored
five-build probe on a small fixture. For large builds use
`python3 -B bench/wpo_rebuild.py /absolute/main.ben --out ../wpo-runs/p9-rebuild --jobs 4`
in a quiet checkout with a fresh output directory. It compares monolithic,
serial split, parallel split, cold incremental and warm incremental builds
at one output path. The script verifies scheduler and cache selection and
does not launch the application. Cache checks and preprocessing are included
in elapsed times. A cache hit can still be slower than a small clean build.

The AI-authored `make test-wpo-edit-timings` uses the same prerequisites.
Run separately from the large-build probe. It times fresh compiler processes
with one and two jobs, excluding fixture edits, VM oracles and application
execution. Compare `leaf` with `leaf-clean` and `shared` with `shared-clean`:
each clean reference uses an empty cache with reuse enabled and must produce
identical artifacts. The `cc_link_s` column includes dependency validation.
Set `BENDER_AOT_TEST_ROOT` to an existing directory to retain `rebuild.tsv`
and per-build logs. Each row is a single observation, with no speed threshold.

After deferring partition eligibility checks to native emission (`974cdd56a`),
the combined Phase 9 run passed 303 test files, 48 examples, 542 byte-identical
golden cases against `d80888128`, Clojure compatibility and native partition,
incremental and rebuild tests. The initial ten generated-name differences
were resolved without normalizing the golden outputs.

AI-run Trinexraft `main.ben` probe at checkout `84941fc8a` (four jobs,
`../wpo-runs/p9-rebuild-84941fc8a`, one sequential observation per mode):

| Build | Wall seconds | Analysis and emission | C compilation, validation and link |
|---|---:|---:|---:|
| Monolithic serial | 249.99 | 121.37 | 127.72 |
| Four units serial | 242.13 | 118.19 | 122.98 |
| Four units parallel | 167.54 | 119.15 | 47.50 |
| Incremental cold | 172.87 | 118.56 | 53.58 |
| Incremental warm | 125.88 | 117.86 | 7.03 |

Warm reuse skipped five object tasks and the link. The 824 summary hits
avoided 8,968 of 2,534,832 inference visits; 57,448 scans declined reuse.
Analysis and emission remain the dominant warm cost. This measures builds
only; the probe did not run the game.

`make test-wpo-edit-timings` passed both cycles at `0c253dd8d`. In seconds
(one job / two jobs): leaf edit 1.068 / 0.953 versus clean 1.078 / 1.002;
shared edit 1.101 / 0.995 versus clean 1.061 / 1.068. The leaf reused one
object; the shared edit rebuilt both. Warm 0.816 / 0.810 still included
cache validation. The small fixture shows no consistent shared-edit gain.

AI-authored implementation tasks under user direction. Opt in via
`BENDER_WPO_INCREMENTAL=1`; keep caches under the user's local cache root
and test with isolated `XDG_CACHE_HOME`. Preserve clean builds by default.

- [x] A: cache parameterized function summaries, validate code, capture
  layout and dependencies, and import only summaries needed by consumers.
  Require real avoided analysis work and conservative misses.
- [x] B: reuse compiler objects through the AOT planner after validating
  compiler, flags, source, headers and dependencies. Publish atomically;
  preserve the previous executable on failure.
- [x] C: fresh-process regression for cold/warm, leaf/shared edits,
  stale evidence, changed options, corrupt entries and disabled reuse.
  Compare clean output, native execution, forced fallback and work counts.
- [x] D (user direction): generate [independent native C translation units](wpo-parallelization.md#phase-9-independent-native-c-translation-units)
  under `BENDER_AOT_PARTITIONS=N`. Share declarations, give descriptors,
  registration and mutable state a single owner, and schedule the resulting
  objects with `BENDER_AOT_JOBS`. Verify actual concurrent compilation and
  selective reuse after edits. Preserve monolithic emission when disabled or
  unsafe. Textual inclusion of all bodies in one source does not qualify.
- [x] Coordinator: connect cache identities, reports, planner and manifests.
  Validate one- and two-job paths, unchanged relink avoidance and PGO
  compatibility. Measure isolated rebuilds and run full correctness gates.

- Reuse the [AOT planner](wpo-parallelization.md): remove validated cache hits from the work queue,
  schedule invalidated units and relink only when inputs change. Verify
  identical dependency decisions with one and multiple workers.

- Use the Phase 8.5 fixture and stage counters to measure rebuild latency
  separately from executable runtime. Keep the ordinary VM edit/run path available.
- Test cold, unchanged, leaf-edit and shared-dependency builds in fresh
  processes. Reuse compatible summaries and native objects; report exactly
  what was invalidated and why. Verify results against a clean build and
  exercise cache corruption, changed flags, compiler and profile identities.

## Phase 10 — sealed compilation research gate (complete for numeric subset)

AI-authored plan based on the [sealed compilation requirements](wpo-stalin.md).
Begin with a single module and no imports. Only the verified region may
use the seal. Keep the default build and all unrelated guards unchanged.

- [x] A: derive a manifest of bindings, exports, imports and effects from a
  restricted source grammar. Reject unknown forms, aliasing writes, callbacks,
  macros outside the approved subset, dynamic loading, eval and foreign calls.
  Never evaluate source to decide whether it is admissible.
  AI-authored `wpo/p10-manifest` in `../bender-wpo-p10-manifest` at
  `81d435716` (base `d61764584`, clean handoff) passed 71/71 assertions on
  independent rerun. The coordinator verified `sh test/wpo-sealed-aot.sh`
  after integration: input replacement, VM/native/forced output, refusal
  before macro/import evaluation, and preservation of the existing output.
  `make test-callgraph-golden CALLGRAPH_GOLDEN_BASE=d61764584` passed 542
  cases after removing a gensym-consuming macro from source selection.
  The manifest alone cannot authorize guard removal.
- [x] B: identify one redundant hot guard in emitted portable C. Require
  independent bytecode evidence for the precise operation, preserve recovery
  PCs and test an ordinary guarded path alongside the sealed path.
  AI-authored `wpo/p10-guard` in `../bender-wpo-p10-guard` at `b436d833b`
  (base `d61764584`, clean handoff) passed 38/38 assertions independently.
  The instrumented boxed executor ran the slot 3 number check at PC 2
  1,001 times ordinarily and zero times sealed, including interrupt/resume.
  The integrated CLI resolved actual IDs and retained the external limit
  guard. Both modes executed 10,004 native operations and returned 500000.
  `test/suite-wpo-seal.ben` passed 77 assertions including branch validation
  and source identity. See [the experiment](wpo-stalin.md#sealed-reduction-experiment).
- [x] Coordinator: bind source and bytecode checks to the actual emission,
  reject unverifiable requests, install tools, and isolate cache decisions.
  Exercise positive native work, guard counts, forced fallback, mutation and
  refusal cases. Preserve GC roots, polls, fiber behavior and strict arithmetic.
- [x] Independently review and rerun worker tests. Qualify the integrated
  compiler with disabled-mode golden comparisons, installed AOT, full suites
  and compatibility checks. Defer runtime timing to the final panel.
  Integrated `f94a1e2dd` passed 305 test files, 48 examples, 542 golden
  comparisons against `d61764584`, installed AOT, native parity, sealed
  AOT, incremental partitions and upstream compatibility.

## Implementation order

1. SSA identities and def-use diagnostics.
2. Interprocedural function and effect summaries.
3. Constructor provenance and typed vectors.
4. Guard hoisting and nested-loop scalarization.
5. Direct closure calls and captured state.
6. Shared unboxed internal calls.
7. Escape analysis and scalar replacement.
8. Profile-guided specialization budgets.
   - **Phase 8.5 (required):** compiler profiling, clean-build scalability and multicore evaluation.
9. Cached summaries, selective import and incremental native builds.
10. Research gate: opt-in closed-world compilation with verified module boundaries and strict runtime semantics. Evaluate correctness after Phases 1–9; defer timing to the final comparison.
11. Early semantic IR and typed SSA construction.
12. Unified interprocedural type and escape inference.
13. SSA optimization passes and specialization.
14. SSA-to-bytecode lowering.
15. Direct SSA-to-portable-C lowering.
16. Shared SSA infrastructure for JIT and AOT.
    - **Phase 16.8:** evaluate native specialization of Bender's own optimizer after compilation units and library support.

For each phase expand its task tree before implementation. Apply sections 14–16 throughout. Require positive optimization evidence, fallback and differential tests, disabled-mode identity and full integration tests. Record refusal or blockers explicitly; a diagnostic alone cannot qualify an optimization.

## Progressive typed SSA — accepted follow-on tasks

The user accepted the [AI-authored architecture recommendation](wpo-progressive-typed-ssa.md).
Keep that verbatim archive unchanged (commit `e195be102`, SHA-256
`e52e0dd8aeff2b0f51d2821ffbc5148ac85973f094ac0589d043a6974856b6ce`).
Track implementation here, one phase at a time after Phase 10. Start in
shadow mode and retain existing executable bytecode as reference and fallback.

### Phase 11 — early semantic IR and typed SSA construction (complete for shadow subset)

AI-authored task split. Shadow mode only: no code generation decisions.

- [x] A: construct semantic values in the original compiler before slot
  assignment for a bounded subset. Track source, binding identity, captures,
  operations and control flow. Roll back discarded scopes and failed compiles.
  Publish only through an explicit per-compilation `:wpo-ssa` array sink.
  AI-authored `wpo/p11-capture` in `../bender-wpo-p11-capture` at
  `9d67fcab8`, base `361cb90e2`, clean handoff. The initial worker build
  passed the full test run; the final worker tip passed a clean rebuild,
  81 capture assertions in four modes and loader GC checks. See the
  [capture schema and limits](wpo-early-capture.md).
- [x] B: independently verify per-function value IDs, semantic types, block
  successors, dominance, use links and phi edges. Reject malformed graphs.
  AI-authored `wpo/p11-verify` at `b3ada59bd`, base `361cb90e2`, clean
  `../bender-wpo-p11-verify` handoff. Independent rerun: verifier 62/62,
  slot SSA 35/35 and CFG 51/51. The integrated shadow report distinguishes
  unsupported capture, invalid graphs, unmapped sites and matched operands.
  Synthetic graphs against real bytecode passed 7 report and 8 comparator
  checks. Compiler-generated graphs require separate qualification.
- [x] Coordinator: compare shadow graphs to final disassembly, integrate
  diagnostics and build lists, test macro side effects and unchanged VM
  results. Report unsupported constructs and ambiguous PC mappings.
  Integrated `5ed151f65` passed 165 focused assertions with heap and GC
  verification enabled. Legacy mode passed 81 capture and 14 shadow checks.
  The subtraction fixture matched PCs 0 and 1; the conditional's split
  returns remained explicitly unmapped. Neither result affects execution.
- [x] Review and qualify integrated changes against Phase 10 with full
  suites, disabled golden output, installed tooling and native parity.
  `5ed151f65` passed 309 test files, 48 examples, 542 byte-identical golden
  cases against `361cb90e2`, installed AOT, Meson manifest, native parity,
  incremental partitions, sealed AOT and Clojure compatibility checks.

- [x] Capture resolved bindings, captures, source locations and provenance during the original compilation without replaying macro expansion. Build per-function SSA before slot assignment, allowing `Any` and unreachable `Bottom`.
- [x] Verify dominance, joins, def-use links and mapping to final PCs. Compare shadow facts with bytecode SSA; require unchanged output and macro side effects.

### Phase 12 — unified interprocedural type and escape inference (complete for shadow subset)

AI-authored implementation tasks, still shadow-only:

- [x] A: capture ordinary positional calls in semantic SSA, preserving
  callee and argument identities, tail calls and explicit unsupported cases.
- [x] B: implement bounded semantic facts and monotone joins, including
  constant, numeric range, union, tuple shape and closure target tracking.
- [x] C: propagate aliases and escape through verified call edges and
  captures. Keep unknown calls and externally observable objects materialized.
- [x] Coordinator: verify graphs, resolve unique lexical callees, run a
  bounded worklist, and unify value, effect and escape reports. Test actual
  captured calls, recursion, refusal and edits without rerunning expansion.
  AI-authored workers based on `f2ac61d1e`, clean at handoff, reviewed
  and independently tested before merge into `wpo/integration`:
  `wpo/p12-calls` (`../bender-wpo-p12-calls`, `8a3100779`),
  `wpo/p12-facts` (`../bender-wpo-p12-facts`, `a0d96ad21`), and
  `wpo/p12-escape` (`../bender-wpo-p12-escape`, `a0e1ad4d9`).
  At `72de31b21` all 435 assertions in `test/suite-wpo-early-*.ben`
  passed with `BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1`. The unified
  report retains numeric facts for host-visible results. Unknown callback
  arguments require materialization. The solver starts fresh per sink;
  it does not persist Phase 12 facts in the Phase 9 cache. Recursive
  escape propagation uses supplied edges in tests; automatic target
  resolution currently handles direct lexical closures and immutable aliases.
- [x] Review worker commits independently, install the new modules and
  rerun integrated correctness, golden, GC and native checks.
  Integrated `72de31b21` passed 314 test files, 48 examples and 542
  byte-identical golden cases against `f2ac61d1e`, installed AOT, native
  parity, sealed builds, incremental partitions and upstream compatibility.
  The legacy call, inference and worklist suites passed 90 assertions.

- [x] Refine local facts across call boundaries with bounded dependency-driven worklists. Track unions, ranges, constants, shapes, callable targets, aliases, effects and escape separately from machine representation.
- [x] Test convergence on recursion, invalidation on incremental edits, and preservation of known types across escapes. Check materialization for callbacks, global stores, shared closures and fiber suspension.

### Phase 13 — SSA optimization passes and specialization (complete for shadow subset)

AI-authored task split. Transform copies of verified SSA; keep the reference
bytecode executable. No production substitution before lowering qualification.

- [x] A: inline selected direct lexical calls to bounded pure leaves, with
  distinct call-site contexts, provenance and refusal of dynamic targets.
- [x] B: propagate proven constants and remove dead pure values while
  retaining effects, captures, exceptional paths and source anchors.
- [x] C: capture and scalar-replace a bounded local immutable pair read;
  preserve evaluation, identity and recovery metadata. Refuse opaque uses.
- [x] Coordinator: rank proven candidates under a hard budget, bind counts
  to current inputs, reverify and reinfer between passes, and compare shadow
  execution with the VM. Report work, graph growth and storage limits.
  AI-authored worker branches `wpo/p13-inline` (`b7cfe92ab`), `wpo/p13-fold`
  (`06e6b2c8b`) and `wpo/p13-pair` (`a58a02651322`) started at `00edde246`
  in `../bender-wpo-p13-{inline,fold,pair}`. Independent GC-verified reruns
  passed 70, 87 and 54 assertions respectively. At `abd480124` the pipeline
  runs pair replacement last so recovery operands index the final graph.
  The combined suite passed 24 assertions using the pair worker binary.

  For the two square calls in `test/suite-wpo-early-optimize.ben`, budgets
  0/1/2 grew 17 initial rows to 17/23/29 after inlining and 17/22/27 after
  folding. Summed inference work was 147/149/139 units. One macOS
  `/usr/bin/time -l` process running all three budgets with the pair worker
  binary peaked at 17,629,184 bytes RSS including startup and imports.
  These are shadow graph sizes; executable code remains unchanged.
  Limits: 256 selected sites, 32 rows per leaf, 1,024 added rows and
  32,768 batch rows. Reuse requires the caller's complete input key;
  the test supplies counts explicitly. No production SSA profiler runs.
- [x] Independently review worker changes and run integrated regression,
  installed AOT, golden, GC, fallback and compatibility checks.
  `abd480124` passed 320 test files, 48 examples, 542 byte-identical cases
  against `00edde246`, GC-verified early suites, native parity, sealed and
  incremental AOT, installation, Meson manifest and Clojure compatibility.

- [x] Combine closure resolution, bounded polyvariant specialization, inlining, scalar replacement, constant propagation and dead code elimination. Revisit affected facts and measure work, code size and memory.
- [x] Require static proof or dominating guards. Test generic dispatch, misleading profiles, budget exhaustion, identity, mutation order and recovery of eliminated aggregates. Reuse Phase 8 ranking and Phase 9 dependency checks.

### Phase 14 — SSA-to-bytecode lowering (complete for opt-in leaf subset)

AI-authored task split, initially opt-in fixed-arity acyclic leaves:

- [x] A: assign boxed slots, schedule phi copies on edges and lower
  verified leaf graphs to executable VM assembly with source maps.
- [x] B: independently qualify reference bytecode for replacement, reject
  hidden effects, captures, suspension, polls and ambiguous provenance.
- [x] Coordinator: bind both paths to a single compilation, retain the
  original thunk for fallback, test selection and differential execution,
  install modules and qualify the integrated result.
  AI-authored branches `wpo/p14-lower` (`../bender-wpo-p14-lower`,
  `52753b632`) and `wpo/p14-admit` (`../bender-wpo-p14-admit`, `55e0bcc5f`)
  based on `d7bc9bd23` were clean at handoff. Independent GC-verified
  reruns passed 378 and 81 checks. The selection suite at `8518a7702`
  passed 25 checks with GC verification and again with legacy codegen.
  It exercises an overloaded subtraction that yields during dispatch,
  survives collection, resumes and preserves mutation order.

  From the repository root after `make all`, try:

  ```sh
  ./build/bender -e '(import ./tools/wpo/early-bytecode :as bc)
    (def choice (bc/compile-form (parse "(fn [x y] (- x y))") "leaf.ben" :ssa))
    (print (choice :mode))
    (print ((bc/instantiate choice) 11 4))'
  ```

  Omitting `:ssa` keeps the reference compiler. This API accepts standalone
  forms in a fresh standard environment. Selection happens before execution.
  A second admission check binds final SSA IDs to reference PCs after
  optimization. Split returns keep multiple PCs. Synthetic instructions
  have source provenance only; there is no mid-frame transfer between VMs.

- [x] Lower joins and assign slots while preserving source maps, recovery PCs, polls, GC roots and suspension state. Keep the existing bytecode path independently selectable.
- [x] Differentially test VM results, overloads, errors, strict arithmetic, observable effects and forced fallback against the reference compiler.
  `8518a7702` passed 323 test files, 48 examples, 542 byte-identical golden
  cases against `d7bc9bd23`, GC-verified early suites, installation, parity,
  sealed AOT, incremental partitions and Clojure compatibility.

### Phase 15 — direct SSA-to-portable-C lowering (complete for opt-in leaf subset)

AI-authored task split for the opt-in leaf backend:

- [x] A: emit strict portable C from verified numeric SSA, including joins,
  boxed entry guards and allocation-free scalar results.
  AI-authored `wpo/p15-emit` in `../bender-wpo-p15-emit`, base `945a5fd68`,
  tip `889e8b632`, clean at handoff. Independent GC-verified rerun passed
  52 checks. The emitter declines ambiguous floating-point operations
  before writing the output. All fallbacks restart at entry.
- [x] B: independently qualify local pair elimination against original
  bytecode and the semantic recovery recipe.
  AI-authored `wpo/p15-pair` in `../bender-wpo-p15-pair`, base `945a5fd68`,
  tip `51267fcb3`, clean at handoff. Independent GC-verified rerun passed
  125 checks. The proof accepts a bounded exact-integer sum and product
  projected at constant index 0 or 1, with the matching seven-instruction VM
  sequence. The integrated projection fixture qualified for one allocation
  removal. This proof alone does not measure native execution.
- [x] Coordinator: bind admission and emission to one capture, execute the
  generated C against the VM, check fallback, install and measure scaling.

  Run `make test-wpo-early-native` with the default native executor build,
  telemetry enabled and a C99 host compiler supporting `-ffp-contract=off`.
  The AI-authored runner compiles three standalone leaves and checks 205
  native results against the VM. A rejected overloaded subtraction left
  the output untouched and ran the VM method once. Over 100 projections,
  native execution allocated zero managed objects. Protected VM calls
  allocated 200 versus 100 for a constant-return control. The same checks
  passed with heap and GC verification. This opt-in API emits C separately
  from the standard AOT driver; the runner performs the fallback call.

  AI-authored Phase 8.5 scaling rerun at `945a5fd68`, macOS 26.6.2 arm64.
  `make test-wpo-scale` passed five tests. Each row below is one fresh
  `--aot --native --no-auto-pgo` build with the existing AOT driver.
  These measurements exclude the experimental SSA leaf emitter and do
  not establish a runtime speedup.

  | Definitions | Call density | Wall seconds | Peak RSS (bytes) |
  | ---: | ---: | ---: | ---: |
  | 128 | 4 | 0.813 | 123535360 |
  | 128 | 8 | 0.815 | 122814464 |
  | 4096 | 8 | 19.857 | 1747140608 |

  Reproduce after `make all` with fresh output directories:

  ```sh
  set -e
  for spec in 128:4 128:8 4096:8; do
    base=build/p15-scale-$spec
    python3 -B bench/wpo_scale.py --out "$base" --definitions "${spec%:*}" --density "${spec#*:}"
    python3 -B bench/wpo_compile.py "$base/main.ben" --out "$base-measure"
  done
  ```

- [x] Select boxed, unboxed and aggregate representations from verified facts. Emit portable C from structured IR without an LLVM dependency.
- [x] Verify actual native execution, allocation elimination and exact recovery on guard failure. Compare with VM and existing native paths; repeat the Phase 8.5 scaling checks.
  `96b1d9d54` passed 325 test files, 48 examples, 542 byte-identical golden
  cases against `945a5fd68`, GC-verified early suites, installation, native
  parity, direct SSA C execution, incremental and sealed AOT and Clojure checks.

### Phase 16 — shared SSA infrastructure for JIT and AOT (complete for opt-in leaf subset)

AI-authored task split for opt-in standalone leaves:

- [x] A: build an immutable same-compilation plan containing identity,
  verified summaries, guards, recovery and materialization for both consumers.
- [x] B: compile the emitted leaf on demand in a live VM and test safe
  guard misses, invalidation and native entry.
- [x] Coordinator: integrate static and live consumers, compare against VM
  including edited dependencies, GC and suspension, qualify the combined
  tree and reconcile the roadmap before local master integration.
  AI-authored branches `wpo/p16-plan` (`../bender-wpo-p16-plan`, `a5823abd5`)
  and `wpo/p16-live` (`../bender-wpo-p16-live`, `830951651`) were clean at
  handoff, based on `95e603246`. Independent plan checks passed 101 assertions.
  Run `make test-wpo-early-native test-wpo-early-live test-wpo-early-tier`
  with the default telemetry-enabled runtime, `/usr/bin/cc`, `mktemp` and
  `/usr/bin/openssl` on macOS arm64. Linux loading remains unverified.
  The tier test checks fresh-process count reuse, VM warmup, native entry,
  stale dependencies, revocation and resuming a suspended fallback across GC.
  Callers supply dependency bytes, call `:validate` when inputs change and
  `:save` at workload boundaries. Each installation compiles a fresh image;
  invalidation revokes its handle but the image stays mapped until exit.

- [x] Share validated summaries, specialization plans, guards, profile identities, materialization and invalidation rules across AOT and JIT consumers.
- [x] Verify VM/AOT/JIT parity after dependency edits, stale feedback, deoptimization, GC and fiber resumption. Require full integration checks before replacing any production path.
  `e6d8ce4c6` passed 326 test files, 48 examples and 542 byte-identical
  golden cases against `95e603246`, GC-verified early suites, static and
  live SSA runners, tier transitions, installation, native parity, sealed
  and incremental AOT, and Clojure compatibility. Recovery is entry-only.
  Production defaults remain unchanged. The available integration history
  contains the 16.5 proposal; no 16.6–16.8 text was located for review.

### Phase 16.5 — compilation units, explicit entry points and module initialisation (complete for explicit manifests)

User-supplied numbering supersedes the earlier bootstrap proposal's number.
AI-authored task split, separate from the pinned `24d35b3f5` benchmark:

- [x] A: compile each unit into a marshalled initializer without running
  its top-level code. Resolve explicitly declared imports and exports.
- [x] B: provide per-runtime initialization state, dependency ordering,
  cycle and failure handling, GC roots and explicit entry invocation.
- [x] Coordinator: validate the unit graph, emit portable C descriptors
  and an optional launcher, integrate tooling, test linked execution and
  confirm existing script and AOT defaults remain unchanged.

  AI-authored branches `wpo/p165-compile` (`../bender-wpo-p165-compile`,
  `1fd3049dd`) and `wpo/p165-runtime` (`../bender-wpo-p165-runtime`,
  `3be9da50a`), base `69738b35e`, clean at handoff. Independent checks:
  58 compiler, 13 graph and 6 emission assertions; GC-verified runtime
  and linked diamond dependency passed `make test-wpo-units NATIVE_TEST_RUNTIME=`
  using the existing default build. Rerun `make test-wpo-units` with the
  project C99 toolchain. Full regression qualification follows the isolated
  benchmark. The new driver is separate from ordinary script and AOT paths.

  `build/bender tools/wpo/unit-build.ben test/fixtures/wpo-units/manifest.ben out.c`
  reads one data manifest. Sources are relative to that manifest. Each import
  is `[unit export local-alias]`; declaration order determines export slots.
  `:entry [unit export]` receives command-line strings, excluding argv[0].
  Omitting it emits a factory without `main`. Use trusted sources and images.
  Each program instance owns its initialization state in one VM. Failed
  initialization is sticky. The protected call API rejects suspension.

### Phase 16.6 — relocatable objects, symbol visibility and static libraries (complete for explicit units)

- [x] A: emit separate portable C translation units for the initializer
  images and a namespaced factory. Hide internal symbols and omit `main`.
- [x] B: build PIC objects and a static archive with a host toolchain.
  Reject invalid inputs and stale members, publish only on success.
- [x] Coordinator: connect the manifest driver, test linking two archives
  with one runtime, inspect symbols, verify relocation and document usage.

  AI-authored branches `wpo/p166-objects` (`../bender-wpo-p166-objects`,
  `f86ad4917`) and `wpo/p166-archive` (`../bender-wpo-p166-archive`,
  `d18e4b21e`), base `b46cc8c62`, clean at handoff. Independent tests:
  62 emitter checks and archive failure, replacement and cleanup checks.
  `make test-wpo-static NATIVE_TEST_RUNTIME=` passed using the existing build.
  Rerun `make test-wpo-static` with Python 3.9+, `/usr/bin/cc`, `/usr/bin/ar`
  and Darwin `nm` or ELF `readelf`. The deliberate negative compilation
  checks preservation of a previous archive. Two relocated archives (2 and
  5 objects) each exposed one factory and shared the VM under GC verification.
  Example: `build/bender tools/wpo/unit-static.ben test/fixtures/wpo-units/library.ben demo build/demo.a build`.
  Link `tools/wpo/unit-runtime.c` once in the host with the Bender runtime.
  The generated objects contain initializer images, not native user bodies.

### Phase 16.7 — shared libraries, C ABI and header generation (complete for boxed unit exports on macOS arm64)

- [x] A: generate a namespaced C/C++ header and C wrappers for versioned
  VM-owned handles and explicitly exported function calls.
- [x] B: link PIC units and wrappers into a shared library with a restricted
  export list, using the host's VM and rejecting failed builds.
- [x] Coordinator: drive generation, verify header and library agreement,
  direct linking, dynamic loading, failure paths, ownership and GC.

  AI-authored branches `wpo/p167-abi` (`../bender-wpo-p167-abi`,
  `6ebbc05e4`) and `wpo/p167-shared` (`../bender-wpo-p167-shared`,
  `d56258f95`), base `f66bec7fa`, clean at handoff. Independent ABI suite
  passed 75 checks. `make test-wpo-shared NATIVE_TEST_RUNTIME=` passed with
  the existing default build, including direct linking and `dlopen`, ABI
  mismatch and foreign-handle rejection, and GC verification. Negative
  compile/link cases deliberately print errors. Linux remains unverified.
  Rerun `make test-wpo-shared` with `/usr/bin/cc`, `/usr/bin/nm` and C++11.
  Example: `build/bender tools/wpo/unit-library.ben test/fixtures/wpo-units/manifest.ben demo build/demo-api build`.
  Use a new destination. The host exports Bender symbols (`-rdynamic`),
  initializes the VM and passes its exact build config. Close live handles
  before VM teardown. The generated header uses boxed Bender values.

### Stage 1 library CLI

The AI-authored [library commands](../compiler.md#build-a-library-without-main)
expose the unit drivers through `build`. For macOS or Linux with Python 3,
`/usr/bin/cc`, `ar`, `nm`, a C++11 compiler and the Bender development
headers, run `make -j6 all` then `make test-build-libraries test-wpo-static
test-wpo-shared test-build-profiles`. The CLI check links a single-source
archive with a multi-unit PIC object in one VM. The shared check exercises
both direct and dynamic calls. Native lowering of exported bodies, library
WPO and Windows DLLs remain open.

### Phase 16.8 — native compiler self-specialisation using these capabilities (experimental)

Stage 1 remains the default, reference and recommended compiler under user
direction. Keep Stage 2 experimental and opt-in. In the AI-run four-block
`18a504548` fixture, median analysis fell from 97.55 to 95.34 ms, while
median total compilation rose from 525.18 to 552.90 ms. This single fixture
does not establish an end-to-end benefit. Require repeatable total build
improvements across representative projects and correctness parity before
reconsidering the default.

The bootstrap interpreter runs `src/boot/boot.ben` to embed a serialized core
environment in `build/c/bender.c`. Compiling that C embeds the bytecode.
The AOT driver separately loads `tools/callgraph.ben` through `aot-run-tool`
and `dofile`. Emitting native C for an application does not specialize the
analysis functions that produced it.

- [x] Use Phase 8.5 evidence to select a hot graph traversal or inference
  routine. Distinguish VM dispatch from allocation, formatting, native
  primitives and repeated analysis before expanding to other passes.
- [x] Preserve the current clean bootstrap as Stage 1. Use that compiler to
  emit portable C for selected optimizer functions, then build linkable
  objects or a static archive without a second `main`. Link these into one
  Stage 2 `bender` executable sharing the runtime and GC. Keep this opt-in
  and ensure Stage 1 never depends on Stage 2.
- [x] Embed the selected tools' bytecode and dependencies for fallback.
  Register executors against restored functions after checking code identity,
  captures and runtime ABI. Exercise stale objects, registration refusal and
  disabled mode. Preserve fresh tool environments and argument handling.
- [ ] Prove native execution with counters. Compare Stage 1 and Stage 2
  analysis decisions, diagnostics, generated code and program behavior on
  identical inputs. Test clean builds without an installed Bender and run
  the bundled passes without external tool sources.
- [ ] At the authorized final comparison, report optimizer and end-to-end
  compile times separately, peak memory, binary size and extra bootstrap
  cost. Require reproducible gains and semantic parity before enabling by
  default. Record a deferral if the evidence favors algorithmic work.

AI-authored implementation: `wpo/p168-kernel` (`../bender-wpo-p168-kernel`,
`af92de1a2`) and `wpo/p168-host` (`../bender-wpo-p168-host`, `637daf062`),
base `a68bd21bb`, both clean at handoff. `make wpo-stage2` produces
`build/bender-stage2`. Only the dominator intersection helper in
`native-tvec-cfg.ben` is bundled. Other passes still need the tools tree.
The helper loops over PCs, probes a buffer and appends matches; counters
show executor work but cannot attribute time in allocation or primitives.
`BENDER_STAGE2_DISABLE=1` disables attachment; `BENDER_STAGE2_TRACE=1`
reports counters at normal shell teardown.

Run `make test-wpo-stage2` with the executor-enabled runtime, Python 3.9+,
and the Phase 16.6 toolchain. On macOS arm64 with existing build products,
the generator and eight host cases passed. The isolated helper recorded
7 entries and 58 operations, both zero when disabled. Live analysis of
`test/fixtures/wpo-stage2.ben` recorded 2,772 entries and 21,096 operations.
Diagnostics and emitted files matched across all three modes; both AOT
programs matched the VM. Clean qualification and timing remain pending.
After `make all`, run `python3 -B bench/wpo_stage2.py --out FRESH_DIR`
on an idle machine. The default fixture checks overhead on a small input;
use `--source PATH` for a larger deterministic application.

## AI-authored Stage 1 extensions through 591194daf

`make test-wpo-unboxed` recorded 80 predicate transfers in loop strips,
80 through boxed callers with strips disabled and zero under forced
fallback. Numeric chains ending in a predicate linked 30 calls and
recovered 15 nonfinite cases. `make test-native-kernel-executor` verified
plain and PGO attachment with a nested lexical kernel. The earlier image
prelude had shifted captured slots and caused three registration refusals.

`build/bender test/suite-wpo-nest.ben` passed 51 assertions, including
48 reads with entry-proven tags. `make test-callgraph-golden
CALLGRAPH_GOLDEN_BASE=1ec6ada4d` matched 542 cases. The
[N-body qualification](../benchmark-archive.md#stage-1-n-body-qualification)
records the timing and alias checks. ARM64 `otool -tvV` showed one
`fsqrt` and one `fdiv` in `_nxls_nx_3_2` in both timed binaries.
These bounded paths leave general representation and call lowering open.

## AI-authored branching inlining and raw peer calls through c376c0929

The early SSA inliner remaps caller and callee phi edges. Its executable
subset checks both definitions and accepts one local forwarding tail call
to a branching child. `WPO_TIER_EXPECT_INLINE=1 make -j4 NATIVE_EXECUTORS=1
test-wpo-early-tier` required two native hits and passed on macOS ARM64.

`make NATIVE_EXECUTORS=1 test-wpo-recursive` passed separately, including
interrupts before and after replacing a virtual tail frame, collection
with reconstructed frames, peer rebinding, and forced fallback. The
[Takr comparison](../benchmark-archive.md#stage-1-mutual-recursion) records timing
and work separately. The experimental raw path still needs qualification
on other recursive workloads before ordinary WPO enables it.

## AI-authored captured numeric continuation qualification

The VM can enter validated captured numeric descriptors through ordinary
native call edges. The pushed frame roots the live closure before collection;
the executor checks the environment afterwards. An unsupported environment
resumes at callee PC zero. Existing guards still own tracing, arity, stack
limits, suspension, profile events and the no-continuation switch.

Run `make test-wpo-state`, `make test-native-call-edges` and
`make test-native-call-resume` separately. For matched timing, build
`ba0a36129` with `make -j4 all` in a sibling checkout named `bender-wpo`
and run `make bench-wpo-state ARGS="--reference ../bender-wpo --compare-codegen --out build/state-time"`
in the candidate checkout. Requires Python 3, a native executor build and
a fresh output directory. The runner records WPO executor C hashes,
profiles 1,000 steps separately and verifies every 700,000-input output
against the repository digest.

`BENDER_WPO_STATE` also marks ordinary executors that read captured
slots through guarded loads. The registry rejects combining this contract
with upvalue stores or light frames. The numeric prefix shares the VM's
exact remainder rule for integers with magnitude below 2^53.

## AI-authored Stage 1 execution diagnostics

Build with `BENDER_WPO_SITES=1` and `--native --native-telemetry`, then run
`BENDER_NO_PROFILE=1 BENDER_WPO_SITES=1 ./app --work-profile work.json`.
The additional `work.json.sites.json` is a main-VM snapshot at teardown.
Use separate uninstrumented binaries for timings. The ordinary work report
still counts chained entries; `entries` here counts VM-to-trampoline entries.
`exits` uses the returned frame's PC, including when the trampoline changed
frames. `dispatches` counts interpreter dispatches, `interrupts` counts
trampoline interrupts. The generated boxed executor additionally records
label visits, explicit VM boundaries, number and int32 guard exits and
ordinary backward jump polls. A visited label may fail a guard or run a
whole strip. Other tiers and internal retries have no label census.
Allocation rows use `BenderMemoryType` and requested bytes across the VM;
add the prior counts for initialization. No allocation is attributed to
the last dispatched PC. Labels group by source site and word; names and
paths are byte strings escaped into JSON. `truncated` counts rows exceeding
the label limit. `dropped` reports overflow or exhaustion of the bounded
16,384-site table. These diagnostic groups cannot identify a live closure.

Reproduce with `make test-wpo-sites ARGS=--all` on a native executor host
with Python 3 and a C compiler. The runner uses the nine Game reference
inputs, both WPO modes, checks stdout and reconciles counts with the work
report; FASTA also runs with forced fallback and continuations disabled.

## AI-authored shared Stage 1 SSA pipeline

The original compilation now records supported `while` graphs. Header
phis carry mutable lexical values. The compiler discards redundant phis
and refuses ambiguous deferred reads, captured mutation and unsupported
control transfers. The slot solver applies incoming constraints before
phi assignment and invalidates them at each new dynamic definition.

The early optimizer solves arguments and results over verified calls,
checks visibility and unknown effects, and repeats inference after rewrites.
It prices conversions across closed calls and recursive components within
one batch. General executable cross-function ABI selection remains open.
The guarded C emitter consumes per-function cuts after independently
checking scalar operands. Both the C and boxed lowerers schedule parallel
copies on the selected edge, including swaps.

Only the opt-in standalone tier admits native semantic loops. The
coordinator bypasses the adapter under time slicing, including after warm-up.
The proof
matches the original VM instructions, predecessor-specific operands and
backedge polls. The live guard checks the original function, bytecode,
frame headroom and runtime state. A private scalar body can defer at most
65,536 successful polls before returning to the VM. A miss restores FP
state, leaves the output and poll budget untouched and reuses the boxed
arguments at PC zero. This requires an effect-free body. Calls, constant
pools and unproved effects stay out. Standard application compilation
continues to use its existing executor selection.

Run separately on macOS arm64 with Clang, native executors, interpreter
interrupts and a fresh build directory:

```
make -j4 NATIVE_EXECUTORS=1 all
WPO_TIER_EXPECT_LOOP=1 WPO_TIER_EXPECT_INLINE=1 make NATIVE_EXECUTORS=1 test-wpo-early-tier
make NATIVE_EXECUTORS=1 test-wpo-loop-polls
make NATIVE_EXECUTORS=1 test-wpo-early-native
make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
```

The default paired benchmark alternates order across twelve blocks after
one warm-up per arm. Both arms run through the same coordinator with the
JIT disabled.
Each timed arm performs 64 calls with inputs 20,000 down to 19,937. It
checks the hexadecimal binary64 checksum and requires every optimized
call to hit native code. The benchmark disables time slicing in both arms.
These are controlled kernel timings; they do not
change canonical benchmark scores.

### AI-authored aggregate lifetimes and machine CFGs

`early-pair` checks fresh `early-lifetime` results before replacing an
immutable pair. A call between construction and projection can require
materialization for recovery. A call confined to a disjoint branch leaves
the projection eligible. The analysis tracks containment, capture, escape
and loop-carried aliases across a batch. It does not allocate stack objects.

`physical-cfg/plan` runs `early-machine/lower`, solves backward liveness
on the CFG including synthetic phi edges, and allocates inclusive interval
hulls for ARM64 or SysV x86-64. Boxed roots require distinct scanned frame
slots while live together. Other values live across calls spill. The plan
includes scalar reloads and stores, simultaneous ABI moves and phi copies.
The AI-authored AArch64 emitter resolves the moves for acyclic scalar
regions with no safepoints. Other targets and calls requiring scanned
roots still need a machine consumer. Existing direct JIT paths retain
their own allocators.

After `make all`, run `build/bender test/suite-wpo-lifetime.ben`,
`build/bender test/suite-wpo-machine-cfg.ben` and
`build/bender test/suite-wpo-physical-scan.ben` from the checkout root.

### Live physical code, tail calls and loop arrays

For acyclic leaves, the AI-authored `early-physical-entry` adapter takes a
verified standalone leaf from the guarded global cut through machine
lowering, CFG liveness, linear scan and AArch64 assembly. It checks the
generated ABI against the numeric parameter demands and verifies the
original closure's words, arity, flags and empty constant pool. The
assembler uses AAPCS64 argument locations, caller-saved registers,
separate scratch registers and a 16-byte aligned frame. Overlapping
parallel phi copies snapshot their sources before writing destinations.
No managed pointer has to survive a safepoint in this subset. A miss
restores floating-point status before boxed replay.

`BENDER_WPO_MACHINE_TAIL=1` keeps a verified forwarding caller and its
capture-free numeric child separate. The child ABI comes from a guarded
storage cut on the child. The caller passes a private stack token for the
elided closure. Both original definitions remain reachable through the
rooted caller. The adapter checks their bytecode and reserves the original
tail call and backedge polls. The C compiler may implement the transfer
as a call. No native tail jump is assumed.

`BENDER_WPO_LOOP_ARRAY=1` independently enables a linked AOT executor for
up to four preheader arrays of one to four numeric elements each. It requires
a common loop header, unambiguous aliases and no escape. Fixed indices
use direct fields. A variable index is checked against the binary64
encodings of the available fields, treating either sign of zero as
index zero without changing the key or floating-point status.
Multiple conditional and unconditional jumps can return to the header.
Only taken transfers with nonpositive offsets poll. The linked latch test
compares the original PC, remaining budget, alias identity across collection
and resumed result with the VM. Bytecode analysis tracks slot aliases to a
fixed point. The executor
stores fields as raw doubles on the fast path. At an interrupted latch
or after an overflowing operation it boxes the fields of each array
already constructed and materializes one object for all aliases of that
array. Recovery resumes at the unexecuted jump or the instruction after
the arithmetic, respectively. A failed index guard materializes from the
state before the access. The VM executes the original read or write,
including nil results, errors and array growth. The original linked fixture avoided 291
allocations. The separate two-array fixture avoided 132 across 66 calls.
Forced fallback restored the baseline counts. A sequence of pushes that
could exit with pending arguments still requires ordinary execution.
This local analysis does not place arbitrary cross-function object graphs.

For the AI-authored two-array comparison, use a native-executors build
on a POSIX host with Python 3, a binary64 C11 compiler and a new output
directory:

```sh
make NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--out build/layout-run"
make NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--indexed --out build/layout-indexed-run"
make NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--reuse-indices --out build/layout-reuse-run"
make NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--local-frame --out ../layout-local-run"
python3 -B bench/wpo_layout_report.py ../layout-local-run/results.json ../layout-local.csv
```

The runner checks the JIT-disabled VM, ordinary production, loop-array
production, forced fallback and strict C using binary64 checksums. It
requires separate allocation and execution probes before measuring 12
balanced blocks. The AI-authored `--reuse-indices` experiment adds a
fourth arm, `BENDER_WPO_LOOP_ARRAY=1 BENDER_WPO_LOOP_INDEX_REUSE=1`,
and exercises all 24 launch orders twice. Within a basic block an earlier
successful index check covers a later access to an equally wide or wider
array until the index slot changes. The alternating-index fixture must
retain two checks and reuse nine. The runner compares retired work,
allocation counts and forced fallback before timing. Both switches
default off. Use `--verify-only` in `ARGS` to omit timing.
The AI-authored `--local-frame` control holds both index optimizations
constant and compares writing through to the VM with
`BENDER_WPO_LOOP_LOCAL_FRAME=1`. Its other arms are ordinary production
and strict C. Use a clean native-executors build on macOS ARM64 with
Apple Clang and Python 3. The runner requires distinct generated bodies,
matching checksums, matching work and allocation counts, and forced
fallback before collecting timings.
The separate AI-authored `--indexed` variant swaps the two indices after
each iteration, keeping the same seed sequence, operation order and timed
loop sizes. It checks for 11 guarded accesses and two avoided allocations
per probe call. Compare each variant against its own C and VM results.

Run separately after `make -j4 NATIVE_EXECUTORS=1 all`. The physical
tests and benchmark require little-endian AArch64, NANBOX64, macOS or
Linux, and Clang as the system C compiler. The loop-array check also uses
Python 3. The benchmark requires successful live hits in both native arms.

```sh
make NATIVE_EXECUTORS=1 test-wpo-physical-arm64
make NATIVE_EXECUTORS=1 test-wpo-machine-c
make NATIVE_EXECUTORS=1 test-wpo-loop-array
make -s NATIVE_EXECUTORS=1 bench-wpo-physical
```

### Standalone physical loops and cross-call pair proofs at `78eac37bd`

* **AArch64 standalone loops** (`18e6f26ea`, `97efb232b`): the AI-authored
  `BENDER_WPO_MACHINE_ARM64_LOOPS=1` path requires the existing scalar-loop
  proof and rechecks the exact original edge-to-PC poll map and the
  chosen guarded ABI. Physical lowering applies CFG liveness, AArch64
  register allocation, aligned spills and parallel phi transfers.
  Validated VM counts feed storage costs and can order whole blocks after
  allocation. All edges still execute their original transfers. This is
  a call-free scalar subset without scanned roots or partial-frame
  recovery; the generated private frame is capped at 4,096 bytes.
  On entry the adapter checks the original function and bytecode,
  VM and native stack headroom, pending GC, profiling, debugging and
  forced fallback. The entry also checks the numeric operands and FP mode.
* **Deferred polling** (`5e7d5fb97`, `1bb0acee5`): the default ARM64
  loop plan calls the cumulative room check at each verified poll and
  spills values live across the callback. With `BENDER_WPO_MACHINE_POLL_VIEW=1`,
  assembly reads the current VM's suspension flag and quantum state
  using the versioned view. It uses a private count, requires strictly
  more remaining credit than polls when a quantum is active, and leaves
  VM state untouched during the attempt. This avoids the per-edge C
  call. In both modes, comparisons whose result dies at the branch can
  use flags directly, and independent phi moves can avoid stack snapshots.
  Both poll modes cap successful deferred polls at 65,536 and recheck a
  nonzero total before committing and boxing the result. A guard or
  poll refusal restores FP status, publishes no result and debits no
  credit; the coordinator replays the original boxed arguments from
  PC zero. It bypasses deferred native plans entirely under time slicing.
* **Forwarding child training** (`bd587c65c`): the AI-authored
  `BENDER_WPO_MACHINE_TAIL=1` adapter trains by invoking the original
  caller once per sample. The caller roots the sole child definition
  even if its freshly created closure is collected. `early-plan/train`
  matches a unique child VM row by source, line and exact words and checks
  sample coverage. Replanning validates the row against the build and
  verified child graph, codegen and original conditional PCs. Hot and
  reversed samples can change child branch hints without changing its ABI,
  poll sites or guards. Stale or inconsistent evidence retains the
  static artifact. The live adapter still checks both definitions and
  commits the original call poll together with any child backedge polls.
* **Semantic pairs at dead arguments** (`3ae670c53`, `5f7bc2080`): the
  AI-authored pass recomputes backward argument demand on the exact
  batch through aliases, joins and verified parameter edges, including
  closed relay cycles. It erases eligible immutable pairs and substitutes
  `nil` only for proven unobserved arguments, preserving element
  evaluation, the call and its original PC. Recipes retain element
  values and original call operands for semantic recovery. An observable
  use, open or opaque call, capture, typed formal or live alias at a
  recovery boundary can require the original pair. The oracle checks
  results, pair counts and call order; standalone native admission
  refuses cross-call recipes and retains the original bytecode at this
  base. General interprocedural allocation elimination remains open.

On macOS AArch64 with Clang, the AI-authored assembler suite passed
24/24 assertions. The loop suites passed 106/106 with callback polls
and 115/115 with the poll view, with native hits required under stock
guards. The poll-view fixture had no spills or private stack frame;
the callback fixture required spills.
The child suite passed 133/133 with required native hits and heap/GC
verification, and 105/105 under forced fallback. The semantic argument
suite passed 90/90 with heap/GC verification. To reproduce the focused
checks from a matching build:

```sh
make NATIVE_EXECUTORS=1 test-wpo-physical-arm64 test-wpo-machine-c
BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 build/bender --no-jit test/suite-wpo-lifetime-arguments.ben
```

See [Stage 1 physical execution](../benchmark-archive.md#stage-1-physical-execution)
for timing methodology. These checks qualify supported paths and
fallback; they do not establish a throughput change or alter phase status.

### Live argument removal and shared C polls

At `542167849` the AI-authored private machine C adapter began using
the same backward argument demand analysis as the semantic optimizer.
It independently simulates the original pushes, tuple allocations and
tail transfer and checks their order and operands against the captured
caller. A guarded child may observe other arguments. Each removed pair
has a constructor PC and ordered caller parameters, and all its uses
must flow to unobserved parameters. The runtime rejects nonnumbers,
NaNs and subnormals before elision because tuple hashing can call user
code or change FP flags. Recovery is a restart from the original boxed
entry. This proof does not permit general frame reconstruction.

`ce590bfad` connects the private C poll view to both bodies. The call
and loop backedges share one reservation counter. A successful final
room check precedes the only debit. Direct AI-run macOS ARM64 checks
passed for callback (137/137) and view (140/140) forwarding calls,
including the 65,536-poll boundary. Run `make NATIVE_EXECUTORS=1
test-wpo-machine-c` on the host described above. The ordinary suite
also covers bytecode mismatches in `test/suite-wpo-tail-pair-proof.ben`.

The AI-authored `test/suite-wpo-tail-arguments.ben` uses the same
child and forwarding control with and without a pair. Across 32 calls
the VM allocated 32 extra managed blocks (1,536 bytes on macOS ARM64).
The two native paths had equal allocation counts. The target above
includes the exact census with `BENDER_GC_SCOPED_FULLROOTS=0`, plus
ordinary GC verification and forced fallback.

### Physical leaves and profile decisions

The AI-authored SysV backend (`b5084c6c0`, `bc93fa5f0`) replays
physical allocation against a fresh liveness analysis. It handles
independent integer and SSE argument registers, stack arguments, spills
and simultaneous moves. The macOS Rosetta differential at `c2c8a2d87`
checked results and SSE status from identical initial flags. It passed
28 checks, plus 49 live and 49 forced-deoptimization checks. Rerun on
Apple Silicon with Rosetta and Clang using
`make NATIVE_EXECUTORS=1 test-wpo-physical-rosetta`. The backend has
no managed calls or loops. A successful leaf reports zero polls.

The same 126 assertions passed against the `e51d6bca2` amalgamation
on Debian amd64 with Clang 14, running under translation on Apple
Silicon. The AI-authored `test-wpo-physical-linux` target rebuilds the
ELF runtime with JIT disabled. This checks ABI and loader correctness;
translated execution is unsuitable for native x86-64 timing claims.

The independent Win64 portability change supplies a MASM context switch
for `build_win`. The AI-run Wine check compared the switch against the
GNU implementation, including nonvolatile registers and floating-point
controls. On Windows use an x64 Visual Studio Developer Command Prompt,
run `build_win`, then `build_win test-context`. Microsoft toolchain
qualification is separate from the Wine checks.

`d223b81e5` uses a lower bound on traversals when a join has exactly
one unmeasured input. It bounds costs after calls by earlier observed
progress, filling missing call attempts or returns only when their
bounds agree. These weights never authorize a type or target.

`04e83adf7` uses exact one- or two-length histograms from `44ee4f314`.
The optional two-size guard checks each live length with its own index
bound. In the linked regression, both trained string sizes and a buffer
resized across collection produced 3,000 hits apiece. With string
training, a held-out bounds test produced 26 hits, 19 misses and 15
ordinary byte reads. Training on three lengths produced no variant.
The linked diagnostics in `ad169c801` explain ranked-inline ownership,
budget and operand decisions while retaining generated C byte for byte.
See [profile compatibility and rerun commands](pgo-auto.md).

### Linked Stage 1 AOT machine execution

The AI-authored [machine frame adapter](../../tools/wpo/aot-machine-frame.ben)
installs a PC-zero body in an eligible registered Stage 1 executor.
`BENDER_WPO_AOT_MACHINE=1` uses original semantic capture, the guarded
storage planner and a separate check of the lowered ABI against the
original fixed-arity, call-free scalar loop. Profile counts can guide
storage and branch layout. At entry the adapter checks the live frame,
descriptor, exact bytecode, numeric inputs and floating-point controls.
The [constant-pool check](../../tools/wpo/aot-machine-plan.ben) compares
the length and exact boxed binary64 words before speculative execution,
including signed zero. It admits up to 64 finite normal numbers or
signed zeros. On a normal hit the helper publishes the numeric result
and goes to the original return.

* `BENDER_WPO_AOT_MACHINE_ARM64=1` uses the physical backend for eligible
  loops on supported little-endian AArch64 Clang targets. It uses
  allocated registers, aligned spills, checked parallel phi transfers
  and inline poll-view checks. If physical planning or the compile-target
  check declines, machine C is available. Both deferred modes refuse
  active time slicing and recheck poll room before committing.
* `BENDER_WPO_MACHINE_NAN_CHAIN=1` coalesces guards only along verified
  block-local binary64 arithmetic chains that reach a retained guard
  before observation. `BENDER_WPO_MACHINE_COPIES=1` tries raw copy
  propagation and fresh liveness before physical allocation, with the
  original body as a fallback. `BENDER_WPO_MACHINE_ARM64_FAST=1` selects
  more compact arithmetic checks and range-checked short branches.
* `BENDER_WPO_AOT_REGIONS=1` independently lifts bounded scalar arithmetic
  spans inside eligible otherwise boxed WPO executors. Each span is a
  straight-line run ending before a control-flow or effect boundary. It
  publishes every last slot write only on success and resumes at the
  first instruction after the run. A late refusal restores FP state and
  falls through to the original start label with every input unchanged.
* `BENDER_WPO_AOT_RECOVERY=1` requires full-frame recipes and selects
  machine C even when physical AArch64 is requested. Each taken backward
  edge polls with the live suspension flag and a private quantum
  countdown. If the poll interrupts, the helper materializes all slots,
  including debugger-visible dead slots, before the edge copies. It
  keeps FP flags from completed work, commits the countdown once and
  reports the ordinary native interrupt at the still-unexecuted original
  jump. A successful return also commits the countdown once. A late
  arithmetic or conversion miss restores FP state, discards the private
  countdown and replays from PC zero.

At `f3dedfc25`, the C consumer checks the recipe against the exact slot
count, original PC and ordered slot-to-value bindings retained in the
admitted lowering. Each slot names a pre-copy SSA value or an exact
literal, with numeric literals compared as binary64 bytes. The
[planner suite](../../test/suite-wpo-aot-machine-plan.ben) rejects swapped
sources with the same live ID set, an added slot, and changing a
`-0.0` literal to `+0.0`.

Build and run with site events enabled as [described above](#ai-authored-stage-1-execution-diagnostics).
In the original-PC sidecar, successful machine returns and refusals are
attributed to the entry PC (zero) as `machine_hits` and `machine_misses`.
`machine_recoveries` counts machine interrupts at the original jump PC,
where they also contribute to `interrupts`. `span_hits` and `span_misses`
belong to the span's starting PC. Build logs report emitted candidates
separately. Check `dropped` and `truncated` before interpreting absence.

On macOS ARM64 at `6ea28286d`, the AI-authored
[linked C recovery harness](../../test/wpo-aot-live.c) passed the full
frame, original PC, FP flags, quantum, resume and late fallback
differentials. The scheduled fiber regression recorded 16 recoveries at
`rotate` PC 9 and matched VM output, including the forced fallback
control. The same revision passed 542 byte-identical callgraph golden
cases.

On a native-executors Clang build with Python 3, the focused gates are:

```sh
make NATIVE_EXECUTORS=1 test-wpo-aot-machine
make NATIVE_EXECUTORS=1 test-wpo-aot-arm64
```

The first target covers the recovery harness and scheduler fixture,
constant-pool mutation, planner refusals, and linked span rollback and
boxed replay. The second requires a supported AArch64 macOS or Linux
host and compares the physical body, including its combined opt-in
instruction and copy changes, with C fallback and VM results.

The check-size combined panel passed at `fb49580f0`:

```sh
make -s NATIVE_EXECUTORS=1 test-wpo-sites ARGS='--all --extended --machine --regions --out build/sites-combined-fb49580f0'
```

Across the panel there were zero whole-loop machine attempts. The 201
interior span hits all came from Mandelbrot `main`. This panel checks
output and site accounting with time slicing off. The focused linked
tests establish execution on supported fixtures; the panel provides
no basis for default enablement.

### Arithmetic in unboxed strips and guarded helpers

At `1ba4f6a5d` two AI-authored Stage 1 consumers reuse the same checked
[machine graph](../../tools/wpo/aot-machine-span.ben) as boxed spans.
`BENDER_WPO_AOT_STRIPS=1` splits at integer shadow updates and inlined
call sites. Existing strip guards, lazy slot publication and original
polls still apply. `BENDER_WPO_AOT_HELPERS=1` requires numeric inputs on
every incoming edge and retains the helper's live identity and stack
checks. These switches are independent. The ordinary C compiler assigns
physical registers. The sidecar counts arithmetic separately at each
original PC, including work in helpers that later refuse.

The AI-run check-size comparison with both enabled observed 290,030
`strip_ops` in N-body, 800,400 in spectral norm and 9,765,750 `helper_ops`
in Mandelbrot. Output matched the VM, canonical fixtures and forced
fallback. The separate linked strip fixture covers a scheduler park,
collection, array aliases and a late exit. On an AArch64 native-executors
Clang build with Python 3, use fresh output directories and run separately:

```sh
make NATIVE_EXECUTORS=1 test-wpo-machine-strips
make NATIVE_EXECUTORS=1 bench-wpo-machine-strips ARGS='--verify-only --out build/strip-check'
make NATIVE_EXECUTORS=1 bench-wpo-machine-strips ARGS='--large --out build/strip-large'
```

The independent [boxed span ranker](../../tools/wpo/aot-region-cost.ben)
selected six of twelve candidates in the linked VM-trained test. The
selected PCs recorded 102 hits on a shorter input and 102 refusals
under forced deoptimization. Notes preserved generated C byte for byte;
`--no-pgo` restored the original selection. See the
[profile guide](pgo-auto.md) for the switches and limitations.

## Phases 17–22 — optional future expansions (deferred)

The user may revisit these much later after Phase 16. See the
[verbatim roadmap and separate frontend feasibility notes](wpo-future-expansions.md).
These items do not gate the Phase 16 integration or benchmark comparison.

| Phase | Objective |
|---|---|
| **17** | Formal bytecode specification and compatibility |
| **18** | Public language-neutral IR and builder APIs |
| **19** | Common runtime types and interoperability |
| **20** | Frontend development SDK |
| **21** | Independent reference language implementations |
| **22** | Verification, fuzzing and production qualification |
