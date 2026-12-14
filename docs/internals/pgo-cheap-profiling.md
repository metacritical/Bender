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
   calls `bender_native_calls_refresh()`; light calls and
   continuations refuse while `profile_table` is set
   (`vm.c` fast-path refusals). AOT profiled binarytrees (52 G) costs
   the same as interpreted profiled (42–45 G), not the native 13 G.
   This alone forbids the +15% goal for native-executed code.
2. **Per-event bookkeeping (interpreted).** Every call runs
   `bender_profile_call` (signature scan + exact param masks +
   sampled full evidence), every jump `vm_profile_edge`, every
   receiver read `vm_profile_receiver`, every call
   `bender_profile_calledge`, every return `bender_profile_return`;
   each re-hashes the def cache line. Cache misses are negligible
   (14 on binarytrees). Sampling shows `bender_profile_call`
   full-evidence sections dominate its self-time, with GC marking
   amplified by profile allocations.
3. **Rejected micro-optimisations (measured, reverted):** 1-entry
   hit memo, cache-line param-mask accumulators, signature fast
   path, fill-on-miss, hit-counter removal — implemented, measured
   +80% vs +74% baseline interpreted (noise-negative: the hash is
   shift+mask over 64 lines; per-call work is elsewhere). Patches
   were not kept.

## Phase A (landed with this note): evidence sampling 1-in-8 → 1-in-64

`bender_profile_call` full-evidence interval widened; first 64 calls
per entry stay exact (small-program/suite evidence unchanged).
Evidence: binarytrees interpreter `.jdn` byte-identical old vs new;
all PGO suites pass (`suite-pgo-auto`, `suite-autopgo`,
`suite-pgo-seed`, `suite-pgo-cache-migration`,
`suite-codegen-pgo-stale`, `suite-dev-profile{,-cheap}`); lru AOT
profiled 177.8 G → 162.3 G. Binarytrees unchanged (step-aside bound).

## Phase B: event sampling for edges/receivers/calledges

Per-site deterministic sampling (record every Nth event at a site,
scale counts by N at dump). Consumers must be audited first:
`:edges` (loop counts/shape report), `:receivers` (strip shaping —
strip entry rechecks kind, so a missed rare receiver type changes a
choice, never correctness), `:calledges` (continuation shaping —
live-callee guard retained). Each changed decision is documented
with before/after specialisation choices on the PGO suites + panel
A/B. Exact masks/counts for *call* evidence (param types, calls,
returns) stay exact — infer seeding unanimity depends on them.

## Phase C: record at native boundaries instead of stepping aside

Let light calls/continuations run during profiling; record call
counts and param/return types at native frame entry/exit hooks
(sampled 1-in-N at entry, in the native prologue), sampled like
Phase A. Edges/receivers *inside* native frames are not recorded;
rows for native-executed defs carry boundary evidence only.
Decisions fed by those rows (Tier-A selection, seeding) must be
re-validated: suite equivalence is expected on small programs
(native tier rarely selected there); panel decisions diffed and
documented. This is VM-hot-path + native-tier work: strong-tier
review required before implementation, per the handoff.

## Gates

Per phase: `make test < /dev/null`, the six PGO suites above,
`make test-callgraph-golden`, `make test-run-vm-inline`; merit =
profiled-vs-unprofiled instructions on the 11 extended programs
plus `.jdn` decision equivalence (byte-identical or documented).
