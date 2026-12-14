# P10: cheap profiling (design and measured breakdown)

AI-authored design and measurement note under user direction
(`docs/internals/pgo-handoff.md` item P10, `todos.md` §2). Base
`ad6688016`. Goal: profiled runs cost at most ~+10–15% instructions
(today +70–300%), with recorded data equivalent for downstream
decisions — or every changed decision documented with its measured
effect (handoff constraint).

## Measured baseline (agent-measured, instructions retired)

Extended ports, AOT `--native` default build, first run (fresh cache)
vs `BENDER_NO_PROFILE=1`; interpreter runs via `BENDER_PROFILE=1`:

| Workload | Unprofiled | Profiled | Overhead |
|---|---:|---:|---:|
| binarytrees 16 (AOT) | 13.04 G | 52.42 G | +302% |
| binarytrees 16 (interp) | 23.90 G | 41.58 G | +74% |
| lru 1000×10⁷ (AOT) | 90.49 G | 177.77 G | +96% |

## Where the cost is

1. **Native step-aside (AOT, dominant).** `bender_profile_start`
   calls `bender_native_calls_refresh()`, clearing `native_calls_ok`
   so generated light calls step aside to the VM
   (`src/core/native_frame.c`). Top-level native *regions* are not
   gated by `profile_table` (`vm_native_attach` gates on
   `native_gate` only): a region is entered, then exits at the first
   light call/continuation/inline — with attach/exit churn, which is
   why AOT profiled binarytrees (52.42 G) exceeds even interpreted
   profiled (41.58 G). Refusals are per-site, in many files:
   continuations `vm.c:496`, inlines `vm.c:378`, alias `vm.c:2894`,
   plus `native_array_scan.c`, `native_fib_rec.c`,
   `native_fill_primitive.c`, `native_helper.c`,
   `native_known_call.c`, `native_rec_admit.c`, `native_spec.c`,
   `native_format_fusion.c`. That list is the true Phase C scope.
2. **Per-event bookkeeping (interpreted).** Hooks fire on opcode
   paths, not universally: calls (JOP_CALL paths +
   `bender_profile_task_call` for task roots), jumps
   (`vm_profile_edge` at jump opcodes), receiver reads (listed
   get/in/put-family ops + superop container calls), calledges
   (JOP_CALL only — tailcalls record the call but no calledge),
   and returns at the two return sites. Each re-hashes the def
   cache line. Cache misses are negligible (14 on binarytrees).
   Sampling shows `bender_profile_call` full-evidence sections
   dominate its self-time, with GC marking amplified by profile
   allocations. Precedent Phase C builds on:
   `bender_native_leaf_observe` already records call+return for
   pure native leaves *while profiling*, under the GC lock.
3. **Rejected micro-optimisations (measured, reverted):** 1-entry
   hit memo, cache-line param-mask accumulators, signature fast
   path, fill-on-miss, hit-counter removal — implemented, measured
   +80% vs +74% baseline interpreted (noise-negative: the hash is
   shift+mask over 64 lines; per-call work is elsewhere). Patches
   were not kept.

## Phase A (landed): evidence sampling 1-in-8 → 1-in-64

`bender_profile_call` full-evidence interval widened. Calls 1–63
per cache line are guaranteed full (`calls++` precedes the test;
the tick is per-cache-line, never reset on fill/flush, so the
sampling phase is line-history-dependent). Param masks, call
counts, return masks, and signatures stay exact every call, so
infer seeding unanimity is preserved. Per-field consumers of the
newly sampled evidence (review-verified): `:mins` → nonneg seeding
(`tools/infer.ben`) → Tier-A int-div paths, fail-loud/deopt guarded;
`:vals` → inline dispatchers (unobserved value ⇒ fallback, perf
only); `:elems` → dropped by `load-profile-index` (merge/divergence
only); `:maxs` → no live consumer; `:shapes`/`:keysets` →
`BENDER_SHAPE_REPORT` diagnostic + merge only. Sampling only
narrows evidence (⊆ true evidence): false-closed/false-nonneg
outcomes cost deopts/fallbacks, never wrong code today — but
future consumers of `:elems/:shapes/:keysets/:maxs` inherit
sampled-closedness and must be designed accordingly.
Measurement: binarytrees interpreter `.jdn` byte-identical old vs
new (homogeneous evidence saturates within the first 63 calls —
empirical for that program, not a general proof; no suite stresses
a >63-call function whose atypical value appears only later);
seven PGO suites pass (named in §Gates); lru AOT profiled
177.8 G → 162.3 G; binarytrees unchanged (step-aside bound).

## Phase B (landed): event sampling for edges/receivers/calledges

Shared per-thread tick: first 4096 events exact, then 1-in-16;
edge/call-edge counts scaled ×16 at dump with a `:sampled 16`
row field recording the rate. Consumer audit (review-verified):
`:edges` has **no build consumer** today (`load-profile-index`
drops it; merge only) — sampling is diagnostic-safe; `:receivers`
are type *masks*, not counts (no scaling; sampling narrows masks):
consumers are strip shaping (per-variant entry guards recheck
kind), `fold-receivers` field-read selection (read rechecks
receiver+key at run time), and native-spec table-only field reads
(deopt-guarded) — all guard-backed, so narrowed masks change
choices, never correctness; `:calledges` feed continuation shaping
(`callgraph-executors`, threshold `edge-min-calls`) and native-inline
selection (`min-site-calls=64`), both behind live-callee guards;
validator invariants preserved (signature counts sum to `:calls` —
calls/signatures are never sampled; scaled `native ≤ total` holds
since both counts scale). Merge policy: rows record `:sampled`;
merging scaled with unscaled rows corrupts totals silently — bounded
to diagnostic `:edges` and guard-backed `:calledges` counts today;
a future merge must normalize by the recorded rate.
Measured: interpreted binarytrees profiled 41.58 G → 36.39 G
(overhead +74% → +52%); AOT binarytrees +302% → +283% (step-aside
bound); lru AOT +96% → +74%.

## Phase C: record at native boundaries instead of stepping aside

Let light calls/continuations run during profiling. Boundary
recording follows Phase-A discipline (review condition): call
counts, param masks, and signatures record **every** boundary call
exact (undercounting breaks the validator's signature-sum rule
and `:calls`-gated selections — leaf/S4 selection and infer
seeding, not Tier-A itself); only full evidence (mins/elems/vals/
shapes/keysets) samples. Return-mask holes on deopt/panic exits
are tolerable because `:rets` has no build consumer today.
Hook placement must be specified per path — `bender_native_frame_enter`
is once per region and takes no func; chained light calls,
continuations (`bender_native_call_enter`), inlines (refused at
`vm.c:378`, must be lifted + recorded), alias helper (`vm.c:411`),
leaf-observe (`vm.c:1874`, the existing precedent), and task
priming (`bender_profile_task_call`) each need a row: hook point,
evidence recorded, exclusions and their data-loss consequences.
Edges/receivers *inside* native frames are not recorded (in-region
holes already exist today; Phase C widens them to call-interior).

Hazards that must be designed for, reusing existing mechanisms:
**(GC roots)** profile allocation needs the current rooting
discipline; follow the leaf-observe GC-lock pattern — allocation
in a native prologue can collect → finalizers → reentrant
`bender_profile_call`. **(Weak-func)** entry creation needs a live
`BenderFunction` for `:funcref`/`:id-*` identity matching on def
reuse; hooks must pass `func`, not just `def`. **(Def-reuse flush)**
cache lines are def-pointer-keyed and flushed on def free; reuse
`BenderProfileCache` (no NfCtx shortcut escaping stop/reset flush)
and add `suite-profile-def-reuse` coverage. **(Threads)** cache is
thread-local; worker priming and pool `profile_active` paths must
record identically; flush is caller-thread-only today.
Decisions fed by boundary-only rows must be re-validated (suite
equivalence on small programs; panel decision diffs documented).
VM-hot-path + native-tier work: strong-tier review required before
implementation, per the handoff.

### Phase C hook table (per-path, F8)

| Path | Hook point | Evidence | Exclusions / loss |
|---|---|---|---|
| Light-frame entry (native-gen) | generated prologue: if `profile_table`, call shared recorder with (func, argv slots) | calls++, param masks, signatures (exact); full evidence sampled as Phase A | edges/receivers inside frame unrecorded |
| Light-frame exit | generated epilogue | return mask | deopt/panic exits hole (`:rets` has no build consumer) |
| Continuation call-enter (`vm.c:477+`) | at enter | calls++, masks, calledge attribution | in-frame edges/receivers lost |
| Inline sites (refused today `vm.c:378`) | lift refusal; record at inline entry | same as call | nested inline depth bounded by inliner budget |
| Alias helper (`vm.c:411-422`) | record at helper entry | calls/masks | — |
| Pure leaves | existing `bender_native_leaf_observe` (GC-lock precedent) | call+return already | unchanged |
| Task priming | existing `bender_profile_task_call` | unchanged | unchanged |
| Per-site refusals (F4 list: array-scan, fib-rec, fill, helper, known-call, rec-admit, spec, format-fusion in `src/core/native_*.c`) | each either records at its entry analog or keeps its refusal (documented per site) | per site | sites kept refused lose in-region evidence only (already true today) |

Step-aside removal: `bender_native_calls_refresh()` no longer
clears `native_calls_ok` at profile start; generated light code
checks `profile_table` in its prologue hook (predictable branch,
zero cost when not profiling beyond the existing check shape).
GC discipline: hooks allocate only on bounded new-entry creation
(signatures/shapes), following the leaf-observe GC-lock pattern and
existing rooting (`vm.c` profile entry creation); argv values live
in rooted fiber frame slots. Weak-func entry creation passes the
live `BenderFunction` from the frame (never def-only). Threading:
TLS cache unchanged; worker priming unchanged; dump flush remains
caller-thread (existing limitation, unchanged).

## Gates

Aligned with `pgo-handoff.md` §5 per phase: clang
`make test < /dev/null`; the seven PGO suites run for Phase A
(`suite-pgo-auto`, `suite-autopgo`, `suite-pgo-seed`,
`suite-pgo-cache-migration`, `suite-codegen-pgo-stale`,
`suite-dev-profile`, `suite-dev-profile-cheap`) plus recorder
suites (`suite-profile`, `suite-profile-merge`,
`suite-profile-def-reuse`, `suite-gc-profile-scoped`,
`suite-profile-uaf`); targeted native suites;
`make test-callgraph-golden` (diffs explained);
`make test-run-vm-inline`; GCC compile-check. Merit: A/B
instructions + peak RSS vs base master on the 11 extended programs
(`--native --no-auto-pgo --no-jit`, `BENDER_NO_PROFILE=1`), plus
`perf.ben` and `matrix_statistics_loops` (native + interpreter),
profiled-vs-unprofiled instructions, and final PGO-build
instructions (handoff §2.1); merge at net non-negative, rows >3%
worse explained by cause. `.jdn` decision equivalence
(byte-identical or documented per field) is required evidence,
not a substitute for the suites.
