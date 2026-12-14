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
exact, exactly once (undercounting or double-counting breaks the
validator's signature-sum rule, `:calls`-gated leaf/S4 selection,
infer seeding, and joint dispatch, which signatures also feed);
only full evidence (mins/elems/vals/shapes/keysets) samples.
Return-mask holes on deopt/panic exits are tolerable because
`:rets` has no build consumer today (`load-profile-index` drops
it). Completeness of the hook enumeration *is* the correctness
argument: a missed path undercounts calls+signatures together and
the validator still passes. Edges/receivers *inside* native frames
are not recorded; for sites refused today (spec/fib/private/S4…)
profiling currently runs those bodies in the VM and *does* record
them, so lifting creates holes where evidence exists today (see
data-loss note under the table).

**Recorder wrapper (one, in `vm.c`):** all native hooks call a
single exported wrapper around `bender_profile_call` (+ optional
return recording) implementing the leaf-observe discipline as a
whole: try + GC lock + unlock + re-signal (`bender_native_leaf_
observe`, `vm.c:1870-1911`, generalized — it currently panics
unless exactly 2 number args). The wrapper decides fiber handling
explicitly: boundary args live in rooted frame slots (VM
`JOP_CALL` precedent: push, record, `maybe_collect`), so fiber
nulling is unnecessary *there*; leaf-style C-local args still
need the lock. Allocations on the hit path are not confined to
entry creation (first-seen signature `:vals`/`:shapes`/`:keysets`/
`:calledges` records allocate) — bounded per entry, but any hook
can allocate, hence the lock+try wrapper is mandatory, never
optional. Result rooting order at inline/helper sites: store
result to its rooted slot, then record (pending-arg area remains
GC-scanned), then reset `stacktop`; re-derive all `s`/argv
pointers after the hook. **(Weak-func)** hooks pass the live
`BenderFunction` (frame header `h->func` for light frames;
generated-site `nxcallee_` for inline/helper) — never def-only.
**(Def-reuse flush)** reuse `BenderProfileCache` exactly (def-free
flush from sweep, stop/reset flush); add native-path variants to
`suite-profile-def-reuse`. **(Threads)** TLS cache unchanged;
worker priming via `bender_profile_task_call` unchanged; reset
mid-flight creating calls=0 entries via return hooks is existing
VM semantics, unchanged. Decisions fed by boundary-only rows must
be re-validated (suite equivalence on small programs; panel
decision diffs documented). VM-hot-path + native-tier work:
strong-tier review required before implementation, per the handoff.

### Phase C hook table (per-path, F8)

| Path | Hook point | Evidence | Exclusions / loss |
|---|---|---|---|
| Light-frame entry (IEP shell only, `native-gen.ben:99`) | IEP preamble (before `L0`, bypassed by XEP switch): recorder with `h->func` from frame header; `s` re-derived after | calls++, param masks, signatures (exact); full evidence sampled as Phase A | XEP entry/resume: **no hook** (call already recorded at entry); in-frame edges/receivers lost |
| Light-frame return | IEP `NF_RET*` macros keyed by frame func (not `d`: tail wrapper's `d` is the caller) | return mask | deopt/panic exits hole (`:rets` consumerless) |
| Continuation call-enter (`native_call_enter_impl`) | after successful push + `maybe_collect`, caller func/pc captured before push; refused-vararg/env routes fall back to VM recording (exact, stated) | calls++, masks, calledge via `bender_profile_calledge` (sampled/scaled as Phase B) | in-frame edges/receivers lost |
| Inline (top-level `vm.c:378`, nested `native_inline.c:65`, linked-shim `:94`, tail `:111`) | lift each refusal; record at **generated site after body success** (store result → record → reset stacktop), never at body entry (def-only, double-counts on deopt) | calls++/masks/signatures + calledge at site | body-internal edges/receivers lost |
| Helper calls (`native_helper.c:76`) | generated site after success (`nxhf_` available) | same as call + calledge | same |
| Alias (`vm.c:411` checker / `:428` call) | generated site (checker has no fiber/argv; `alias_call` gains callee or site records) | calls/masks + calledge | VM alias fast paths `vm.c:2947,3455` **stay refused** (recording fallback) |
| Known-call (`native_known_call.c:19`) | inherits continuation hook via `bender_native_call_enter` delegation | same | same |
| Pure leaves | existing `bender_native_leaf_observe` (generalized by recorder wrapper) | call+return already | unchanged |
| Task priming | existing `bender_profile_task_call` | unchanged | unchanged |
| Region gates: spec, array-scan, fib-rec, fib-frame, rec-admit, private | keep the existing profile refusals pending per-region accounting and merit | see audit below | some recursive regions bypass exact evidence, including calls beneath the current function |
| Cfunction fusions: fill, format-fusion | lift freely — VM never profiles these cfunctions; no recorder needed | none needed | perf decision only |
| Native return pop (`native_return.c:43`) | lift + record return after pop-store (else every continuation bounces at return — decides whether the tier stops churning) | return mask | allocation-on-miss entry creation under recorder wrapper |
| Auto-JIT leaf (`vm_native_attach.h:210`) | **stay refused** (JIT code records nothing) | — | unchanged |

Calledges per path (F6): reuse `bender_profile_calledge`
(sampled 1-in-16, dump-scaled) — never hand-rolled exact counts.
Continuation: capture caller+pc before push. Inline/helper: at
generated site. Light tail calls: **no calledge** (frame replaced
in place; deriving caller from prevframe attributes to the
grandcaller at the wrong PC). Light→light direct calls have no
selection consumer (stated). Data loss, correctly stated: a
present-but-hole `:receivers` vector dumps `nil` per empty slot —
that is *not* "unknown" to `fold-receivers` (whole-vector missing
⇒ unknown ⇒ static pattern); per-slot nils take the use-profile
branch and *drop* field-read sites, S4 table-only reads, and strip
receivers. All guard-backed (perf/code-size only, never
correctness), and each is a changed decision the panel diff must
measure.

Step-aside ABI (F3): generated code cannot read `profile_table`
(internal `BenderVM`). Remove the profile input inside
`bender_native_calls_refresh()` itself (`native_frame.c:33` — it
recomputes at every `bender_native_frame_enter`); add a VM
active-word mirroring profiling state plus an `NfCtx` pointer
field (like `okp`), bumping `BENDER_NATIVE_FRAME_VERSION`;
refresh the word at *every* `profile_table` writer — start, stop,
deinit, **and reset** (`vm.c:1985` currently misses the refresh).
Update the contracts in `state.h` and `bender-native-frame.h`.
Tests added by this phase (F9/F10): native light/inline variants
in `suite-profile-def-reuse`; deopt-under-profile must not
double-count; XEP resume must not recount; direct-edge and
continuation profiled counts exact; worker light-call rows;
signature-sum validation on the 11-program panel with decision
diffs documented.

### Six-region admission probe

AI-authored audit at `83d2ec789`. Removing all six refusals together
produced no instruction improvement over Phase C step 4: binarytrees
22.73 G profiled / 13.40 G unprofiled (69.6% overhead), LRU
135.18 G / 91.29 G (48.1%), with matching output in each pair.
The probe passed four PGO/recorder suites, the 542-case golden and
known-call checks. Those tests did not compare evidence inside the
newly admitted regions.

- `native_fib_frame.c` installs and pops child frames directly. The
  child calls, argument signatures, and returns bypass the boundary
  recorder; the root's prior observation does not cover them.
- `native_fib_rec.c` and generated recursion admitted by
  `native_rec_admit.c` also hide recursive transitions, including
  successful child calls that remain on the C stack until an exit.
- `native_array_scan.c` specializes an array `CALL_1`, bypassing
  the original receiver, and batches the loop's branch sites.
  Speculative regions (`native_spec.c`) also need a per-opcode
  comparison wherever generated code handles a profiled site.
- The private call delegates to `bender_native_call_enter`; the
  generated private leaf exits at the original return boundary.
  That shape does not share the recursive paths' hidden calls.
  A focused private-path comparison would be needed to lift its
  refusal independently.

None of the six lifts qualified. The original experiment remains
in `feature/static-analysis` at base `83d2ec789` as a working-tree
diff, also backed up in the local handoff.

The verified eight-row PGO smoke exposed an actual consumer change.
`randn!` has 1,200,000 calls in the two-run merged profile, but
`:receivers[0]` is `nil` at its array `CALL_I`. With no profile,
`container-read-call?` uses the structural candidate and admits entry PC
0; a present receiver vector with a hole suppresses that candidate.
The cold/trained `native.c` diff changes only `nx_13_mask`, from
`0x1f8c7f07` to `0x1f8c7f06`. In an emission-only ablation, changing
only that profile slot to `[:array]` restored the bit and changed no
other generated line. Linking both outputs to the same image C and
runtime, four alternating whole-process pairs gave 23.749 G →
23.554 G instructions (−0.82%), 51.29 → 51.91 MiB peak RSS, and
byte-identical replay stdout. This isolates the cost of the admission
decision. The native array call bypasses the VM receiver hook, and
sampling can also miss the site when it runs in the VM. In one
interpreter-only observation of the same replay, `randn!` recorded
600,000 calls with `[:array]` at PC 0 and `nil` at PC 6; the merged
AOT profile showed the opposite receiver coverage at those two PCs.

The AI-authored admission fix uses the existing guarded bytecode
heuristic when a matching receiver vector has a hole at a call PC.
It does not change field-read selection or the executor's live
receiver guard. At runtime `b030c67fd`, the cold control and candidate
emitted identical native sources. Both PGO images used the same
verified manifest, passed exact replay, and differed in generated C
only by the restored `randn!` PC 0 entry. Five alternating eight-row
pairs measured **23.170 G → 23.031 G instructions (−0.60%)** at
52.34 → 52.28 MiB peak RSS.

Of eleven retained extended profiles, nine emitted identical C.
The other two changed only entry masks. With a shared image C and
matching benchmark stdout, fannkuch-redux measured 10.994 G →
10.997 G instructions (+0.02%; RSS 10.83 → 10.86 MiB), and SHA-256
22.752 G → 22.720 G (−0.14%; RSS 32.86 → 28.38 MiB). These are
code generation checks using retained training data. They neither
exercise the profiled strip-admission gap below nor add an extended
PGO column. Receipts in `/private/tmp/bender-pgo-admission/build/`:
`receiver-merit/`, `receiver-extended-decisions.log`, and
`receiver-extended-merit/`.

A second diagnostic reproduces the dump bias without native execution.
Start profiling, call `(defn once [x] (if x 4 9))` once, and dump.
Its single visited edge has count 1. Execute 20,000 loop iterations in
another function and dump again: `once` still has `:calls 1`, but the
same edge has reported count 16 (`:sampled 16`). The prefix was already
exact. Adding these fields across profiles cannot recover that prefix
after scaling. Separately, a loop with fourteen `GET`s and two jump
events per iteration recorded only one receiver PC in 20,000 iterations.
Moving the preceding warmup from 20,000 to 20,001 iterations changed the
one visible PC from 41 to 35. A future change needs distinct prefix
weights and a sampling scheme that avoids locking to periodic site
streams. Local probe: `/private/tmp/bender-pgo-panel/build/p10-sample-periodic.ben`.

An isolated `matrix_statistics_loops` run at runtime `83d2ec789`, with
the same six iterations and ordered check value in all arms, gave
these whole-process medians over three alternating pairs:

| Execution | Instructions, off → on | Overhead | Peak RSS, off → on |
|---|---:|---:|---:|
| Native AOT, hard no-JIT | 8.619 G → 8.902 G | +3.28% | 29.53 → 30.59 MiB |
| Source interpreter, hard no-JIT | 62.829 G → 93.854 G | +49.38% | 28.92 → 31.12 MiB |

The native arm used first-run automatic collection in a fresh cache;
the interpreter used explicit profile output. Both include profile
dumping and startup in the profiled counts. Receipts:
`/private/tmp/bender-pgo-panel/build/p10-matrix-stat/results.json`.

### Full instruction/RSS diagnostic at `83d2ec789`

AI-authored measurement, three alternating pairs per row. Each pair
used the same native, hard no-JIT AOT binary and benchmark arguments
with and without automatic collection, with a fresh cache per process.
Extended outputs matched each other and the manifest oracle; profiled
arms published a diagnostic profile. The `perf` replay row uses
deterministic check output and is separate from the timed P8 invocation.
Instructions include process startup and profile output.

| Extended workload | Off, G instr. | On, G instr. | Overhead | Off, MiB RSS | On, MiB RSS |
|---|---:|---:|---:|---:|---:|
| binarytrees | 13.825 | 23.849 | +72.50% | 113.02 | 109.56 |
| coro-prime-sieve | 1.079 | 1.250 | +15.81% | 33.64 | 33.89 |
| fannkuch-redux | 10.896 | 12.351 | +13.35% | 10.81 | 10.88 |
| json-serde | 12.152 | 14.915 | +22.73% | 53.38 | 61.97 |
| lru | 91.836 | 136.592 | +48.74% | 31.00 | 30.11 |
| merkletrees | 15.316 | 24.624 | +60.77% | 146.14 | 147.23 |
| nbody | 27.633 | 32.377 | +17.17% | 10.89 | 11.02 |
| nsieve | 10.103 | 10.131 | +0.27% | 67.64 | 67.61 |
| opensimplex | 4.648 | 192.260 | +4036.56% | 11.92 | 11.09 |
| sha256 | 20.166 | 1420.662 | +6944.75% | 37.98 | 28.03 |
| spectral-norm | 8.062 | 8.074 | +0.15% | 10.75 | 10.91 |

Geomean of the 11 profiled/unprofiled instruction ratios: **2.490×**
or **1.257×** across the nine other than opensimplex and SHA-256.
Whole `perf.ben --pgo-replay`: 23.044 G → 25.272 G (+9.67%),
51.20 → 51.67 MiB. The +10–15% P10 objective remains open.
Raw and summarized receipts:
`/private/tmp/bender-pgo-panel/build/p10-merit/`.

The known-call regression test checks 100 calls, 100 signatures, a
numeric return mask, and 100 edges at original PC 7. Default, counted,
portable, non-NaN-boxing, and ASan/UBSan builds passed; the instrumented
variants force a major collection while profiling. VM-inline, the
542-case golden, and GCC checks passed. `make test` stopped at the
existing scoped-GC timing assertion: the 10K/5K time-per-minor ratio
was 1.496 against a bound of 1.4. Standalone busy-host runs also failed
this timing assertion, so the full-suite gate remains open.

**Why opensimplex and SHA-256 are outliers.** A separate instrumented
check-size run counted ordinary helper proof/commit and nested helper
admission, using the same generated code and runtime in all three arms.
The middle arm forced just the generated helper checks to refuse
with profiling off. All three arms produced byte-identical stdout.

| Workload | Default, G instr. | Refuse helpers, G instr. | Profiled, G instr. | Nested admissions, default → profiled | Ordinary helper commits, default → profiled |
|---|---:|---:|---:|---:|---:|
| opensimplex | 0.358 | 8.184 | 11.710 | 2 → 0 | 0 → 0 |
| sha256 | 0.215 | 7.239 | 10.081 | 34,748 → 0 | 39,712 → 0 |

Refusing the helper checks alone reproduces about 69% and 71% of
the respective instruction increases in these check-size probes.
The standalone helper check alone misses the cliff: opensimplex's
unprofiled calls are in strips, and SHA-256 primarily loses the strips
too. The VM's `helper_identity` profiling refusal gates both
`bender_native_helper_prove` and `bender_native_helper_nested_ok`.
Restoring just the standalone route will leave the main regression.
A strip solution must account for logical nested calls and returns at
their original PCs without allocating in a borrowed raw region or
recording a refused/speculative call. Receipts:
`/private/tmp/bender-pgo-panel/build/p10-merit/helper-nested-proof/`.

### First strip-recording candidate

AI-authored design follow-up, pending runtime review. The check-size
profiles show only numeric signatures and returns for OpenSimplex's
1,048,576 `noise2` and 4,194,304 `contrib` calls, and for SHA-256's
`rotr`, `lsr`, and `wrap`. The profile identifies where to look.
The strip's existing live handle checks and argument/result kinds
must establish those facts on each native attempt.

Use a bounded per-region record for numeric-only call sites: each
site retains its original caller definition and PC, live callee,
argument tag vector and return tag. Accumulate completed calls only.
A nested body may finish before a later guard in the enclosing call
fails: until the enclosing call succeeds, none of its nested counts
can be committed. The cold exit replays the entire call from its first
push. This must also hold for an interrupted strip and for inlined
tail calls, which follow the VM's existing calledge policy.

Publish the boxed frame and release raw storage borrows before
flushing at an original-PC boundary. The review must show how rooted
types and identity survive collection, redefinition, and profile
reset, and how the flush affects collection at the existing poll
and call boundaries. Start with exact counts, argument masks,
signatures, and return masks; any loss in sampled values, ranges,
receivers, or calledges needs an explicit consumer diff and merit
measurement. Test a failed outer call after a successful child,
an interrupt before the next call and a collection during flush,
with exact observation counts. The ordinary native path must remain
free of recording work when profiling is off.

## Gates

Standing practice (owner, 2026-12-14): run the full benchmark set
(eight-row panel + extended suite, instructions-retired gated) at
each major increment or task completion and record the table in
the commit/report, so overall progress toward Julia/SBCL/Rust
parity is tracked continuously, not only at merges.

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
