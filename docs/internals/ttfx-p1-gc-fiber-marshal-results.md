# P1 GC, fiber, and marshal seam baseline: partial, NO-GO

AI-authored scratch instrumentation and experiments under user direction. **NO-GO for executor readiness**: this is a narrow forced-collection observation, not a relocation proof, independent fiber suspend/resume test, or parked-frame marshal parity test. No candidate executor was run, and no production runtime source was edited.

## Setup

A unique clean `git archive` of `c8a1e933a854b31628a32b65af86822c44fd9d1b` was unpacked into `/tmp/ttfx-p1-gc.OvWHqQsb/src`. The [JSON evidence](ttfx-p1-gc-fiber-marshal-data.json) contains the scratch VM patch, fixture hash, complete outputs, and before/after snapshots. Build in that archive with `make -j4`, then `BENDER_NO_PROFILE=1 build/bender --aot bench/ttfx-kernels/p1.ben --native --no-auto-pgo -o /tmp/ttfx-p1-gc.OvWHqQsb/p1`. Run with `BENDER_TIMESLICE=0` and `PHASE_E_PC` equal to 50, 51, 53, or 55; omit `PHASE_E_PC` for the matched control. Each run used argument `1`. The hook filters on the exact 12 P1 instruction words at PCs 44–55, commits the current frame PC, and calls `bender_collect()` once at the first matching dispatch. It records frame offset, stack boundaries, flags, raw definition slots, and slot 3 array address, count and raw elements before and immediately after collection. This is intrusive scratch instrumentation; the matched control is the same instrumented binary with the hook disabled, not a separate clean executable.

## Observations

| Dispatch probe | Interpretation | Exit | Before/after snapshot |
|---|---|---:|---|
| 50 | Before CALL instruction and its normal poll | 0 | Identical |
| 51 | After the native-wrapper CALL returned and before PUT | 0 | Identical |
| 53 | Before first inner backedge dispatch | 0 | Identical |
| 55 | Before first outer backedge dispatch | 0 | Identical |

All four probes fired exactly once. In each, all recorded slot bytes, frame and stack offsets, flags, array address, count and element bytes were identical before and after the full collection. At PC 55 the array had all nine computed values; at the first executions of the other PCs the array elements were still zero. Array identity equality is **within each process**, not across runs. The observed PC 51 is a post-return dispatch boundary, not instrumentation inside the call/return transition; there was no separate post-PUT hook. This tests the existing fixture only: no allocation-heavy or alternative object-graph fixture variants were created.

For every forced-GC run, exit code, deterministic stdout lines, and stderr after removal of `PHASE_E` diagnostic lines match the hook-disabled control. The `seconds=` output is inherently variable and excluded, so this is not exact full-output equality. No errors occurred; this is not a comparison of error paths. Raw slot snapshots contain addresses and timestamps, so cross-process raw equality is neither expected nor asserted. Exact raw observations and full output are retained in the JSON.

## Limits and remaining executor gates

* `bender_collect()` was invoked, but these snapshots do not demonstrate relocation: the observed array address did not change and this run does not establish a moving collector or exercise stale-pointer repair. They do not prove all reachable objects or roots, minor/scoped collection behavior, allocation under pressure, repeated occurrences, arbitrary array sizes, or safe collection inside a native call. No controlled relocation or GC mutant was used.
* The dispatch hook commits a PC and observes the executing fiber internally; it does **not** park it. Independent user-fiber yield/resume at the requested PCs, scheduler interleavings and externally observed parked state remain untested. Injecting a user yield at arbitrary bytecode boundaries requires careful runtime/scheduler hooks or fixture reconstruction, and was not implemented here.
* No parked fiber was marshaled or unmarshaled. In particular, no identity/aliasing, restored frame/slots, output, or error parity was checked across a marshal round trip. The marshal implementation rejects alive fibers and C stack frames (`src/core/marsh.c`), so testing this requires a genuinely parked eligible fiber and correct root ownership, not calling marshal from the live dispatch hook.
* No independent executor, full state model, failure injection, or mutation sensitivity test was used. The prior [state harness](ttfx-p1-state-harness-results.md) separately covers injected poll interrupt retries, not these missing user-fiber or marshal gates. These observations must not be interpreted as GC relocation/root or parked-frame parity approval.
