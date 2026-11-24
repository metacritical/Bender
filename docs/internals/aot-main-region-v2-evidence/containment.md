# Enforced containment of direct-C experiment

AI-authored narrowly scoped containment under user direction. **This is an actual enforced disable in rebuilt runtime and new emission, not merely a BLOCK label.** It does not implement or approve the proposed post-call handoff. No timing, commits or pushes by implementation agent.

## Enforced layers

- `native_cfun.c:bender_native_cfun_call` now unconditionally returns REFUSE before dereferencing caller/frame/PC, polling, committing, GC or invoking a C function. It retains the ABI so already-generated descriptors relink safely. Even an embedder forcing `native_main_cfun=1` cannot bypass it. Only a numeric refusal diagnostic counter may change.
- VM init sets `native_main_cfun=0` regardless of individual MAIN_CFUN or combined MAIN_REGION_V2 controls.
- `native-main-region.ben:cfun-on?` returns false; newly emitted code keeps original append CALL as VM-owned boundary under all old controls. Ordinary VM C calls are unchanged.
- Strict native division is separable and remains available with its explicit controls; all strict paths still use the shared volatile-RHS implementation. Legacy/default S4b bytes unchanged.

## Tested scope

`test/suite-native-cfun-contained.sh`, `/tmp/cfun-contained-final.log`, scratch `/tmp/cfun-contained-final-7gBru6wj/cfun-contained-UGEix1kR`: old controls off, individual CFUN, combined-only V2 and both forced. Stale-helper-style descriptor deliberately forces dirty runtimeflag1, calls helper, asserts REFUSE with outputpointer/frame/slots/pendingarguments/PC/flags/quantum unchanged. Zero direct-success counts. Both actual core append pointer and an ordinary counted C wrapper run through interpreter once, each returning same buffer and appending exactly oneffbyte (two total bytes across separate calls; counted wrapper count1). No interpreted fallback is counted as direct success.

Fresh forced-combined emission: no direct helper call, original append60 VM boundary, strict division retained. Original pre-containment generated image/C from `/tmp/aot-main-region-v2-74w3_ymg/both` was **relinked** to the contained current runtime (not executed using its old static binary); N200 output matches checked PBM oracle. Rebuilt-runtime scope is current native-enabled ordinary configuration, not an assertion every archived/custom dynamically loaded runtime has changed.

Strict division605exactbitcases pass both inline and `BENDER_NATIVE_NO_INLINE_NANBOX` with contained runtime. Default unchanged golden492cases pass (`/tmp/cfun-contained-golden.log`). No generic VM/handoff semantics altered to pass the overflow test. `git diff --check` clean.

## Old artifacts require quarantine

Old statically linked executables retain the incorrect helper: rebuilding repository runtime does **not** repair them. All pre-containment direct-C test images/probes/runtimes are diagnostic-only and unsafe to time/distribute/reuse as correct. Manifest marked QUARANTINED/unfrozen/cleared_for_timing=false; old cohort roots `/tmp/aot-main-region-v2-{i7cgkx_f,wh486_4_,74w3_ymg}` carry DO-NOT-RUN markers. Initial smoke `/tmp/main-v2-smoke-VEVDPPED` and other `/tmp/main-v2-*` or native-cfun experimental executables built before this containment are likewise not approved. Preserve them as evidence, do not delete or silently relabel their hashes. Any diagnostic execution must relink the original generated source to contained runtime and record new binary hash.

Post-call design still needs independent review and proof; containment is not clearance to re-enable an individual/combined old control. All compute stopped before parent handoff.
