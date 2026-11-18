# Phase 5: reuse proved private bytecode shape, not live state

AI-authored, user-directed. Based on `b7dba11e`. The experiment is an opt-in improvement **within** the losing private ABI route, not evidence that the private ABI should be enabled in production. `BENDER_NATIVE_PRIVATE_PROOF_REUSE=1` is strict and default-off; `BENDER_NATIVE_PRIVATE_CALLS` also remains default-off.

## What changed and what did not

A new unpoisoned private registration verifies its exact static descriptor projection once. For the admitted two-/five-word shapes, fresh structural comparison at use binds the verified arity, flags, slots, instruction length and every bytecode word. The private gate also still checks live zero environment/definition/named-argument counts and live policy/frame/stack/value predicates. Constants are zero-length and freshly matched. The factored original debug symbol-map verifier runs **fresh**, including on same-storage metadata mutation. Public `bender_verify` and `bender_native_matches` retain their prior checks and error ordering. The generated explicit post-PUSH full match is unchanged.

No live `FuncDef` pointer, frame, symbol map, code-epoch verdict, or boxed value has been made a reusable credential. No extra persistent state across callbacks or GC, no TLS authorization token, no relaxed invalidation rule. This trusts the existing private ABI contract requiring immutable executable-lifetime descriptors, backing words, callbacks and specs. The certificate depends on the verifier's current read-only inputs; enlarging them requires reviewing both the projection and the exact live comparison. Public descriptor layouts and call semantics are unchanged.

## Verification

- Independent review enumerated all instruction, scalar, terminator and map obligations and approved the actual bounded implementation. Reuse is reachable only from an authorized immutable sidecar.
- Both seven-configuration private matrices passed, including portable/chain limit/non-NaN-box/no-interrupt/compile kill and the existing qualified custom-stack sanitizer warning. New same-address map edits exercise exact verifier codes 10–14 at caller prepare, both live ARGS frame definitions and caller result consumption. Every edit is restored; original frame, PC and output preservation assertions still run.
- Full native suite: 157 suites, 33,501 assertions, zero skips. Disabled golden: 492 byte-identical cases. Separate feature-disabled binary: VM suite 36/36.
- All six no-clock controls and six separate instrumentation controls passed. Generated native C is byte-identical to Phase 4's fixture output. Exact linked machine shows the new matcher calling `native_structure_matches` and walking the live symbol map, without a generic `bender_verify` call. The old and emitted post-PUSH full matcher still call it.
- Actual full matcher and generic verifier entries per completed packet: **15 → 1**. Light 1,966,080 → 131,072; rich 3,932,160 → 262,144; direct 0 → 0. Identical packet, continuation/return, interpreter call/dispatch and VM-exit counts across settings. Instrumentation is absent from the timed binary.

## Matched private-route results

One sealed binary, with the private call route requested in **both arms**. Exact same fixture and call coverage; only proof-reuse init policy differs. The [new protocol](native-proof-reuse-protocol.md) used 8 fixed pairs per case with 6 excluded warm children, no retries, total 54 status-zero children. The archived initial offline audit failed on `/tmp` vs `/private/tmp` spelling; canonical path comparison corrected the offline audit only. The original sealed auditor is retained, all 110 hashes checked, and all nine summaries recomputed. No workloads were relaunched.

| Case | Reuse off median | Reuse on median | Elapsed on/off GM [95% paired interval] | Process instruction ratio |
|---|---:|---:|---:|---:|
| Light | 86.229 ms | 71.441 ms | 0.843 [0.815, 0.874] | 0.850 |
| Rich | 170.736 ms | 145.654 ms | 0.858 [0.840, 0.879] | 0.849 |
| Direct, no packets | 7.586 ms | 7.489 ms | 0.979 [0.935, 1.015] | 0.998 |

Inner elapsed is **15.7% lower** on light and **14.2% lower** on rich in this paired experiment; no established difference in the no-packet direct case. Process PMU includes startup/warm calls. These are not paired comparisons to the Phase 4 public executor and do not establish a production speedup or any SBCL gap reduction. Preserve the negative private/public evidence. Whole-structure, frame and policy checks remain expensive and must not be silently omitted. Next: target a longer continuous native region without widening the private ABI or reducing its checks across GC.

[Raw evidence](native-proof-reuse-evidence/), [design](native-proof-replay-plan.md), [Phase 4 diagnosis](native-call-residual-results.md).
