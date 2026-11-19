# Review proposal: reusable exact poll visibility

AI-authored proposal under user direction; **implementation has not begun**. Preserve prior dirty tree/frozen studies/defaults. Parent approval is pending.

## Profile target and competing path assessment

Replicated exclusive profile `aot-parity-profile/report.md` identifies mixed `run_vm` outer/dispatch at 18–23%, poll helper at 11–13%, transitions around8%, and separately attributed TLS. These are sampling categories, not reclaimable/additive elapsed-time shares.

Actual frozen poll helper in `aot-parity-profile/text-hot.asm` is `0x1000a9e8c..0x1000a9edc`: condition branch, helper frame, `_tlv_get_addr` indirect call at `0x1000a9ea4`, auto_suspend load at `...ea8`, quantum check and decrement at `...ebc..ed4`. The resident recurrence calls this helper at `0x100001dd0`; the generated generic fallback and resume also call it. This proposal directly targets that address sequence, not all TLS samples.

A reusable common outer-block or known-call intervention would target a larger mixed bucket but is not currently a bounded local change:

- Full Mandelbrot main is vararg/effectful (buffer allocation/output, division, calls, mutation); the ordinary emitter's fixed-arity/known-effect proof does not cover its entire loop.
- Existing continuation `bender_native_call_enter` rejects captured callee environments (`vm.c:650`); measured mandel-iter captures its live limit. Its caller must itself have an eligible executor and profile-selected call edge. Simply skipping the rejection or direct-calling a C kernel would bypass call/frame/GC/debug/profile contracts.
- Existing private ABI fixture `native-call-residual.ben` provides useful independent caller cases but prior coverage does not prove generic caller/captured-known-callee replacement. Safely generalizing requires current epoch/callee identity, profile and breakpoint gates, exact frame/poll/GC ordering, revalidation and argument/result rooting, not a new name-based Mandel shortcut.

Thus choose **one exact same-effect poll visibility intervention**, with reusable call-free ordinary loops as scope.

## Proposed mechanics

Opt-in emission switch `BENDER_NATIVE_POLL_VISIBLE=1`. A small optional public header declares a poll-view descriptor containing pointers to the current thread's `auto_suspend`, `quantum` and `quantum_remaining` fields plus a supported/enabled bit. New runtime accessor obtains current TLS **once per executor invocation**, copies only field addresses, and returns a disabled descriptor on unsupported atomic/platform modes or interrupt-disabled runtime. No private BenderVM layout/offset is exposed.

Only executors accepted by the existing nonallocating/call-free PC0 eligibility receive this path. PC0 and arbitrary-PC generic-resume clones each acquire a new descriptor on entry. No pointer is cached across an executor exit, fiber suspension/resume, thread migration, callback or reentry; effectful/calling executors keep original helper.

A static inline header function implements exactly:

1. condition false: return0 without mutable state access;
2. runtime/build does not support view: delegate original helper;
3. atomic relaxed auto_suspend load (the same compiler atomic operation as capi.c on supported GCC/Clang POSIX targets), true short-circuits quantum without decrement;
4. load current quantum, zero short-circuits remaining;
5. decrement current remaining once and compare<=0.

No **TLS values** are cached; every original dynamic poll performs fresh mutable reads and the same decrement/interrupt decision. No poll weight/frequency/removal/hoisting or condition changes, no flags bypass, no state retained across resumes. Frame publications remain exactly before the same poll site. Descriptor acquisition may introduce fixed per-invocation work and code/layout differences; measured effects are conditional on this intervention, not pure TLS cost.

## Review risks / gates

- Atomic implementation must match the actual runtime configuration, not assume volatile is atomic or replace acquire/release semantics. Restrict supported platforms first; use original helper fallback elsewhere.
- Prove local descriptor pointers cannot survive thread migration/reentrant callback: restrict admitted executor opcodes to no calls/allocations/effects, keep accessor local to invocation. `bender_env_valid` and actual poll are non-callback/non-GC.
- Runtime interrupt-disabled builds must not accidentally enable client-side polling due header mismatch; accessor advertises actual runtime capability, tests mix settings explicitly.
- Runtime init/deinit and multi-thread tests verify each invocation gets its own thread's addresses; mutate auto_suspend/quantum between calls and between polls, check exact remaining counts and false-condition short-circuits.
- Differential generated executor tests compare every slot, exit PC/kind, telemetry/retired counters and interrupt/resume state. Keep arbitrary-PC resumes exact except poll expression visibility.
- Normal no-NaN-box/portable dispatch/interrupt-disabled/sanitized builds; default golden and full native gates; strict FP unchanged.
- Final linked proof must show the measured poll call/TLV sequence replaced at actual active loop, not merely an unused inline declaration. A separate activation probe identifies eligible path execution.
- Independent existing ordinary polling-heavy loop is mandatory; Luna identified `native-call-residual` direct caller family but its effectful loops may remain ineligible. Prefer an existing unrelated arithmetic reduction with genuine call-free coverage; do not widen scope merely for an apparent win.

Coordinate Terra/Luna host ownership before builds; freeze same-image/runtime/flags binaries and explicitly stop all builds/probes before independent timing. No commits/pushes.
