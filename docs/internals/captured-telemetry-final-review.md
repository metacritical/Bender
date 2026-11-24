# Captured-state admission and telemetry: final scoped review

**AI-authored independent historical source review.** The user requested review and evidence, not production edits. The reviewed snapshot was based on `f42bc2a24e8ca6ec3c4de4e04c5f97a9449056ae` plus the fingerprinted dirty changes below, not the current HEAD. This document preserves that source-bound review; later feature commits and final integration require their own verification. Unrelated concurrent registry synchronization changes were expressly outside this verdict. Builds and tests modify build artifacts only.

## Decision

**GO for retaining the exact captured leaf as experimental, explicit opt-in, and for the reviewed reason-counter instrumentation as diagnostic telemetry, subject to the runtime's existing valid-object, ownership, verifier/cache-invalidation and strict floating-point assumptions. NO-GO for default-on promotion, arbitrary captured-state specialization, cross-platform FP certification, or a whole-runtime/registry concurrency GO.** This is a source-scoped correctness judgment, not a performance or release certification. Prior benchmark report `fasta-captured-leaf-results.md` states the predeclared 5% performance threshold was missed; this review did not repeat that experiment.

## Evidence and reasoning

* `captured-module` in `tools/callgraph-executors.ben` only loads the producer when `BENDER_NATIVE_CAPTURED_STATE_LEAF` equals `1`; unset/off emitted artifacts are compared byte-for-byte by the production gate. This is a **generation-time** opt-in, not a runtime kill switch on already-generated code. Generation-1 shape is excluded.
* `native_structure_matches` accepts `SET_UPVALUE` only at index 7 after `bender_native_captured_state_matches` checks both exact 14-word arrays, zero arity, four slots, exact flags, no constants/children/named args, one `[-1]` environment, metadata and symbol map, and the one-word PC0-only region mask; shift and known-capture contracts must be absent. General matching still applies verifier checks. Descriptor contains no captured instance; its function pointer is trusted native code, not proved by matching bytes. Lifetime/immutability and invalidation remain preconditions of cached admissions. Admission unit test mutates each word, both independently and together, plus selected shape/metadata fields; it is not a proof of every invalid shape.
* Production emission replaces the Stage A structural guard on the assumption of successful runtime admission, then checks current frame/function/env identity, safe in-bounds same-fiber owning frame or detached storage, rejects pending negative offsets, overlap and nonnumeric/nonfinite values, and bounds operands before effects. It refuses fast-math compilation and unsupported evaluation/FP format. Per-op boxed values are published to stack; the numeric `v[4]` store matches VM `JOP_SET_UPVALUE` and is committed exactly once. No callback, allocation, collector invocation, fiber switch or explicit poll occurs in this bounded segment; raw frame/env pointers do not escape it. This is not a claim about corrupt fabricated pointers, cross-thread mutation, asynchronous FP traps or all supported compiler/FP environments.
* Test-only forced exits cover before/after PCs 0–12, including after PC7, assert actual slots, seed and PC, and resume real fibers with native re-entry disabled. Production exits at unexecuted return PC13 so the VM owns return; PC0-only mask prevents interior re-entry. These forced seams are not proof of arbitrary asynchronous interrupt injection. Existing VM/native polling semantics outside this bounded leaf remain a dependency.
* Captured counters are thread-local: telemetry guards/entries/VM exits/commit/ops tick around corresponding operations; optional retire census saturates with overflow flag. Disabled captured telemetry still permits independently enabled census. Stats are exposed separately as five values, keeping existing six-field executor stats shape. Guard bucket 0 is a generic bucket, not a complete diagnosis; ordinary uint64 counters wrap, and numeric tuple conversion may lose integer precision. Tests compare telemetry enabled/disabled and exercise census and commit, not all possible counts under exhaustion.
* `native_registry.c` reason lookup/cache-hit/revalidation increments and `vm.c` budget increment do not feed their decisions. `native_cfun.c` bounds indexes and increments VM thread-local `uint64_t` state; `vm.c` resets it. Importantly **reason ticks are enabled by `BENDER_NATIVE_EXECUTORS`, not `BENDER_NATIVE_TELEMETRY`**; telemetry=0 does not disable them. Counter wrap and extra work are observable diagnostic/performance differences, not a selection dependency. No focused test of exact reason counts or disabled-build reason behavior was located; this GO is noninterference by source inspection, not a quantitative telemetry validation. Direct C-call helper currently refuses unconditionally; no success-path claim.

## Executed verification

On this host, `make -j2 NATIVE_EXECUTORS=1` succeeded followed sequentially by:

* `sh test/suite-native-captured-state-stage-a.sh`: passed; artifacts `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/captured-stage-a.Zg3hD7rt`.
* `sh test/suite-native-captured-state.sh`: passed including production differential in telemetry-on, telemetry-off and census modes, admission harness and actual FASTA 1000 output/8000 commits; artifacts `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/captured-stage-b.OGvWGVZU`.
* `sh test/suite-native-captured-state-matrix.sh`: portable, non-nanbox and ASan/UBSan passed; artifacts `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/captured-matrix.DmM3ID2i`.
* `make -j1 NATIVE_EXECUTORS=1 test-native-diff`: **FAILED** (exit 2), `puti/sanitized` aborted at `test/native-puti.c:194`: `nat_barriers == (uint64_t)n * (!strcmp(t->name, "put-fill") ? 2 : 1)` assertion. Artifacts `/var/folders/v6/lmp2f1ws4jl76bjbhzm0tcwm0000gn/T/tmp.Y7GVLCermm/native-diff-2OLGJCuH`. Earlier cases printed matches; the script stopped at the failure and later cases were not run. This does not identify a captured-leaf defect, but the requested broader differential gate is not green and requires independent investigation.

These focused tests do not replace full suites, concurrency review, Meson/Windows/Plan 9 checks, or a complete reproducible source freeze. Source hashes below were checked before and core hashes again during the run; unrelated source changes in this shared dirty worktree are not excluded.

## Reviewed source SHA-256

```text
c5729767e3831dea6665a31c904f13b65804990de01e921fd776ad01b02c7524  src/core/native_captured_state.c
4dba0c998b354d56eb0cd7f4ae96b506fa486cabbe4b2397e161e45e0fdf7586  src/core/native_captured_state.h
bed2ef9b52225cf212411c48748a82a2afff79b69d8e865740112e6179d91992  src/core/native_registry.c
e9b35de617263193e058fd38e8bd56320d7063f6bb5c7cf68d5e7c6e3a9d7f58  src/core/native_cfun.c
eaef3f5e7f98e498780369ddbc6dfe0caba0418885593a61c0540635cad992be  src/core/state.h
17e23e505db27901596fd33945969d6e232b6b35230c9d6d409f274f5c9eb598  src/core/vm.c
aea13471278bc1d8a0d7ace0594832e3b04717f6648d94d72d663566a7fb5881  src/include/bender-native-cfun.h
02aeb96b5e3908f24535de700b6f91aa6a655944c7f4e68c42889d9cd0435b76  src/include/bender.h
b48b9bf33a03e5362b755e003e654d8a6aa9b3896f758739e8ee1d9410651ead  tools/native-captured-state-leaf.ben
79a574848f47a3fab274b41c5f19bb90306efb09658658556ef9ac966022833f  tools/native-captured-state-production.ben
c46ffa7bd26d00f5ec9f272acfb9f5dd9d887979b360e191538d2f41eeb75b86  tools/callgraph-executors.ben
```
