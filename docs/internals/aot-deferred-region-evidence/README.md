# Capability3c experimental deferred poll publication

AI-authored emitter-only experiment under user direction. **Experimental opt-in under a same-thread synchronous-observer assumption, NOT a default candidate.** No runtime code, verifier theorem, hand witness or default semantics change. No timings/commits/pushes by implementation agent. Parent/Terra review owns any measurement clearance.

## Exact scope and observer contract

`BENDER_NATIVE_REGION_PUBLISH=deferred` matters only with `BENDER_NATIVE_REGION_PROOF=resident`. Default/unrecognized setting retains eager behavior. At each original backward poll edge, deferred emission does NX_EDGE and the identical condition1 helper call, then publishes all boxed shadow slots and returns original-PC INTERRUPT **only on nonzero**. Every capture/LDU/environment validation still has mandatory pre-publication (self/caller capture alias constraint). Every guard failure, exit, boundary and NX_EXIT still materializes all slots. Original poll ordinal, remaining quantum, flags, retirement/ticks/edges and exact unexecuted PC remain unchanged. Arbitrary resumes use the existing generic clone and reconstruct from the real frame.

The current `bender_native_poll` synchronous zero-return path only reads current-thread auto_suspend/quantum and decrements remaining; no callback, GC, frame inspection, switch or status publication occurs. This experiment assumes no asynchronous/concurrent active-fiber frame inspector. It is **not** a guarantee against arbitrary signal handlers, cross-thread embedding inspection or future poll implementations with callbacks/GC. Such observers invalidate the optimization; no default enablement is proposed. Call/effect/allocating regions remain rejected by the certified scope. Test `BENDER_NATIVE_MANDEL_HOOK` is preceded by a publication under deferred mode, so that explicit synchronous observer remains valid. Instrumented activation probes may therefore contain extra test-seam stores and are timing-ineligible.

## Differential gates

Original716Mandel/730shifted/718argument-noop-signedzero cases retained, plus every firing ordinal1..50 adds100comparisons per fixture: **816/830/818cases per configuration**. Deferred-specific synthetic harness compares all state at returned/firing interrupt, not at nonfiring mocked poll callbacks: those are intentionally outside the stated observer contract. All-slot publication at firing is checked after helper returns, before executor returns to caller. Capture alias/mutation, guard fallback, invalid environments, exceptional inputs, arbitrary resumes, tick/retire/edge/VMexit counters and census still match eager.

Real-runtime `test/native-deferred-fiber.c` uses `quantum_inherit=1..50`, not merely setting the quantum-enable flag, to fire every actual recurrence backedge ordinal. Eager/deferred paired fibers compare parked status, frame/header/function/env/PC/flags/prevframe, stack indices and every slot payload; a forced `bender_collect` after parking must increment the major-cycle counter, preserve roots/slots, and both resumes return50. Interrupt-disabled config explicitly cannot park on a real poll, so reports that limitation and relies on synthetic firing-policy checks plus ordinary nointerrupt execution. No false claim of real interrupt delivery when disabled.

Five configs ordinary/noNaNbox/nointerrupt/census/ASan-UBSan; final logs and paths recorded in completion handoff. Default golden492 and full native opt-in suite are required. Initial real-fiber harness source was anonymous rather than named/hinted matching descriptor, so explicit registration correctly refused; test source was corrected to the actual emitted closure shape, not bypassed.

## Frozen matched cohort with probes

`manifest.json`, builder `../build_deferred_region.py`, scratch `/tmp/aot-deferred-region-7jat7hk6`. Eager/deferred timed candidates share exact image C/runtime/strict flags and input guard bound2. FullPBM N200/N1600 parity checked, N200 checked-in oracle and N1600 full digest. Separate probe binaries/C/hashes/commands/log are included **at freeze**: both report2,560,000PC0/306,388resume/56,594,233region visits atN1600, identical complete stdout. Probes explicitly timing-ineligible, original candidates untouched.

## Linked witness

In frozen eager PC0, bulk frame stores at`0x100001de8..0x100001e00` precede poll`0x100001e14`; zero-return branch at`...e24` returns to loop. In deferred PC0, poll`0x100001e08` precedes zero-return branch`...e1c`; bulk stores`0x100001e20..0x100001e38` occur only on firing path before original-PC exit. The mandatory pre-LDU publication remains before loop-header environment read/validation. Generic fallback poll path still performs its original eager stores. Register allocation/layout differ, so fewer static stores are not a speedup claim. Full/per-PC0 disassembly is beside candidates and manifest-linked.

## Completed gate record

`/tmp/deferred-region-final-2.log`, scratch `/tmp/deferred-region-final-v70CrmaF/deferred-region-0Y58JREl`: all five configurations passed816/830/818synthetic comparisons and real firing/status/GC/resume cases in every interrupt-enabled mode; nointerrupt real firing explicitly unavailable. `/tmp/deferred-region-golden.log`:492byte-identical default cases. `/tmp/deferred-region-native.log`:full native matrix passed. `git diff --check` clean; frozen timed hashes rechecked unchanged. All compute stopped before notifying parent/Terra; measurement still requires independent clearance.
