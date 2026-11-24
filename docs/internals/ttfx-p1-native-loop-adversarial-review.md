# Independent adversarial review: P1 resumable native loop

This review is AI-authored at the user's direction. It is a static, docs-only review: no code was modified, no build or test was run, and no attachment, runtime behavior or performance was experimentally validated. The reviewed design is [ttfx-p1-native-loop-design.md](ttfx-p1-native-loop-design.md).

## Verdict

* **GO for design retention as a conditional research direction**, not as an established working implementation or speedup. A boxed, original-PC frame executor with VM-owned division/call/store boundaries is a plausible conservative direction and materially safer than a C function replacement or a batched poll.
* **NO-GO for implementation readiness or release authorization.** The thunk's actual attachment and re-entry, candidate-specific emitter restrictions, observer parity, exact interrupt/commit state, P1 retirement census, and differential/mutant evidence remain unproved. This review does not waive any gate in the design. A later default-off prototype needs separate authorization after those prerequisites and a precise integration contract are established.

## Findings

### 1. Dispatch-bound wording corrected during review

**Resolved:** the initial design snapshot incorrectly described `43N + 2` as the maximum remaining interpreted dispatches. The design has since been corrected: **`43N + 2` is the maximum number of eligible interpreted opcode executions that could be displaced**, not an upper bound on remaining interpreted dispatches. The numerical execution counts are correct under the stated normal-completion assumptions. Of the `70N + 2` original executions, at least `27N` boundary instructions remain VM-owned; if none of the eligible executions enters native, all `70N + 2` remain interpreted. Under the idealized all-eligible-native case, exactly `27N` remain, subject to how the instrumentation counts dispatch versus entry/exit. In a partial or fallback run the remaining number lies between these endpoints only for this fixed uninterrupted execution trace; interrupts, guard failures, instrumentation and changed traces need separately defined accounting.

At `N = 100,000`, the ideal ceiling on displaced original opcode executions is **4,300,002**, of **7,000,002**, with **2,700,000** VM boundary executions. These are static counts, not measured dispatch savings or a time bound. Existing dispatch tick placement (`src/core/vm.c`, `vm_next`) occurs after `vm_native`, so compare like-for-like VM handler retirements and native-op counts, rather than treating executor entries, VM exits, or ticks as interchangeable retirement counters. The corrected design properly demands actual work counters before using its model to assess performance.

### 2. The existing executor is a basis, not the specified candidate

Current `tools/loop-executor.ben` declares division a boundary but supports `call1` via the call ladder and includes native fast paths for `put`; its `native-run-lengths` explicitly treats `put` differently from other boundaries. `tools/loop-executor-call.ben` implements call paths. Therefore the proposed always-VM PCs 49, 50 **and 51** require an explicit, reviewed candidate-specific restriction, not an assumption that stage-2 defaults already implement it. The historical description in `native-loop-executors.md` that puts remain boundaries does not fully describe the current emitter. A gate must verify emitted paths and actual exit-at-unexecuted-PC behavior, not merely descriptor presence.

The current emitter's per-PC region mask uses a fall-through native-run heuristic and a minimum of three operations for large definitions (`tools/loop-executor.ben`, `native-run-lengths`, `region-mask`). That heuristic is not proof of desired re-entry coverage, especially once 51 is forcibly VM-only. Establish precisely which mask bits are emitted for the real thunk and show PC 52 is reached and entered after the ordinary store. The general lazy structural attachment path and original-PC frame model (`src/core/vm.c`, `vm_native`; `src/core/native_registry.c`) do not establish that the archived top-level thunk is emitted, uniquely attached, or visited. In particular the current base eligibility checks entire-definition shape and opcodes, not just the proposed region. Keep this a hard NO-GO until measured and reviewed.

### 3. Resume state and observer parity are substantive blockers

`vm_superop_call` in `src/core/vm_superops.h` materializes the key, checks overflow, then polls before pushing the argument or performing the call; it can take a container fast path or push and enter the ordinary call prologue after the poll. Existing pending arguments are not necessarily empty. Tests must compare the **entire pre-existing pending argument stack**, not assert it is empty; an interrupt must add no superop argument. A failed overflow check precedes the poll and has its own error behavior. The design's VM boundary preserves this only if no native pre-poll, push, observer hook, or effect is introduced.

`JOP_PUT` in `src/core/vm.c` commits the PC, sets `RESUME_NO_USEVAL`, calls `bender_put`, reacquires the frame stack, clears the flag and performs the VM GC/next-PC path. Effectful errors or nonlocal exits cannot safely be treated as transactional or replayed. Handing the original word to the VM is the defensible choice; prove actual re-entry follows ordinary dispatch and compare partial effects and resume flags around failures.

Backedge `JOP_JUMP` polls before profiling the taken edge and changing PC; `JOP_JUMP_IF_NOT` profiles the untaken path and polls a taken nonpositive edge before profiling it. `vm_poll_condition` short-circuits the quantum decrement when auto-suspend is set (`src/core/vm.c`). `BENDER_NO_INTERPRETER_INTERRUPT` compiles the interpreter poll out; equivalence must follow that configuration, not unconditionally return interrupts. A forced interrupt parks at the original unexecuted PC with both resume flags; budget 1 can repeatedly interrupt with no progress. No polling on a VM boundary exit, no duplicate profiling edge and no early target-PC publication are admissible.

`vm_native` suppresses entry while stepping and uses structural revalidation and a per-PC gate. The epoch/cache protocol and breakpoint mechanisms must be checked for this candidate and runtime configuration; matching eventual output does not prove stepping, breakpoint, profile edge, trace, error/longjmp, or GC observer equality. Live scanned slots and pending argument stack are the authority, not C locals. The existing documented baseline marshal limitation for a fiber parked at a call with pending pushes is a separate blocker to any blanket serialization-parity claim; demonstrate supported-state parity or explicitly fail closed and report the limitation, rather than claiming the current VM preserves unsupported states.

## Independent bytecode and arithmetic check

The temporary archived source still existed when reviewed, and its SHA-256 was independently checked as `f2cc7bbd4a128fb32a622da9f55fdbbb57f9e89e7b1141b5f1b8162b88f38a0a`. The embedded image in `/private/tmp/ttfx-phase-e.sPru1S/p1-native.c` contains the listed consecutive words at the claimed thunk location: `23 08 02 00`, `1e 08 0b 00`, `2b 06 00 00`, `24 05 06 09`, `1e 05 06 00`, `0b 07 06 08`, `54 09 01 07`, `3c 03 06 09`, `05 06 06 01`, `1c fa ff ff`, `05 02 02 01`, `1c f5 ff ff`. This is temporary evidence and does not identify any subsequently compiled thunk; reproduce exact structural verification at admission. The call and backedges correspond to the relevant current opcode handlers. The classic-wrapper veto in `tools/callgraph-native-lib.ben` includes nonpositive unconditional and conditional edges, including self-edges.

For `N` completed outer iterations, with nine completed inner body executions per outer iteration and no interruptions or abnormal control flow:

| PCs | Executions |
|---|---:|
| 44, 45 | `N + 1` each |
| 46 | `N` |
| 47, 48 | `10N` each |
| 49, 50, 51, 52, 53 | `9N` each |
| 54, 55 | `N` each |
| Total | `70N + 2` |

Thus VM-owned 49–51 contribute `27N`, and eligible 44–48/52–55 contribute `43N + 2`. PC 50 polls `9N` times, PC 53 `9N`, and PC 55 `N`, for **`19N` successful uninterrupted poll sites**, excluding polls within callees. An interrupted attempt can be retried and creates more poll attempts. Conditional branches 45 and 48 are forward; they do not poll under this bytecode. Counts do not include dispatch before 44, after 55, or inside the callee.

## Strict FP, identity, and test obligations

Leaving divide and callee bytecode/ordinary wrapper to the baseline avoids changing their operation sequence; it does not automatically establish whole-program FP parity. Native boxed comparisons and additions must still use equivalent VM number checks, rounding/representation, NaN behavior and error/overload fallback at the current PC. No profile-derived integer assumption, reassociation, contraction, changed rounding environment or hidden caching across GC/calls is justified. The nine dyadic grid points are insufficient to detect general staged-versus-fused mutants; test non-grid values and binary64 edge cases against an independent staged oracle and fail closed for unsupported modes.

Exact original words including debug bits, flags, shape, primitive bits and verifier/CFG validity are admission requirements. Opaque constant descriptors mean **live load**, not a pinned object identity or proof that a callee/receiver is unchanged. Revalidate/reacquire at boundaries according to the actual epoch rules, refuse ambiguous or stale associations, and do not imply that unsynchronized mutation is newly supported.

Before reconsidering readiness, produce evidence of (1) exact top-level descriptor admission and unique attachment, (2) generated VM-only division/call1/put paths and real PC 52 re-entry, (3) deterministic PC/slots/pending-stack/flags/effects traces across budget 1/2, auto-suspend, cancel and all boundary error and GC cases, (4) debug/profile/trace and supported marshal parity or explicit refusal, (5) the design's activated poll, replay, stale-state, identity and FP mutants killed by their intended assertions, and (6) a P1 baseline/treatment retirement census before matched performance measurement. Include portable and threaded dispatch and interrupts-disabled configurations. Separate pre-existing shared-stack sanitizer failures from candidate failures. These are proof obligations, not claims of completed tests.
