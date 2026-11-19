# Capability 1a: native caller / registered known callee

**AI-authored design under user direction. Design only:** no implementation, builds, timing, commits or pushes in this task. Parent/Luna review is required before code changes. This extends existing executor/trampoline infrastructure; it is not a second hand-tuned Mandelbrot kernel, JIT, new opcode or frame-elision ABI.

## 1. Objective and honest initial coverage

At a selected ordinary fixed-arity call PC in an **already-eligible loop executor**, transfer to the live callee's registered executor and return through the existing flat native trampoline, without interpreting that site's `JOP_CALL`/successful `JOP_RETURN`. Maintain actual boxed arguments, a real `BenderStackFrame`, every original poll, collector boundary, observable capture read, debugger/profile gate and precise unexecuted-PC fallback.

The capability is a guarded *known executable contract*, not trust in a source name. A source/PGO-known callee may select a site, but runtime function/definition/descriptor/epoch checks authorize it. Initial implementation supports plain `JOP_CALL` with a statically proven exact argument count and a registered fixed-arity callee. Fused `callk/calli/call1`, optional arguments, tail calls and arbitrary call-free C ABI shortcuts are excluded initially.

**This does not make the current full Mandelbrot outer `main` eligible.** That vararg/effectful caller remains outside the narrow initial gate. The design can call a captured mandel-iter from another independently eligible ordinary fixed-arity caller; a later general outer-block capability must establish caller eligibility separately. Do not claim full-PBM activation from this capability merely because the callee is supported.

## 2. Existing authoritative paths (current dirty tree)

Line references are observations of the current source, not immutable API coordinates:

| Contract | Existing source |
| --- | --- |
| Commit current frame PC | `src/core/vm.c:299` (`vm_commit`) |
| Ordinary call overflow, poll, dispatch | `vm.c:3131–3145`; overflow handling `786–790`; interrupt flags `772–777` |
| Ordinary Bender call trace/profile/frame/GC sequence | `vm.c:3173–3215` |
| Ordinary boxed return/pop/result/GC | `vm.c:2719–2733`; nil return `2735–2748` |
| Existing native call-enter/refusal/poll/frame/GC | `vm.c:619–705`, especially captured-env rejection `650`, poll `675`, commit/frame `679–680`, GC `688–693` |
| Native flat call/return trampoline | `vm.c:725–766`; deferred pop and return GC `742–748` |
| VM native entry, reload changed current frame, interrupt propagation | `vm.c:421–451` |
| Real frame allocation/nil initialization/header | `src/core/fiber.c:915–974`, especially `925–950` |
| Generic pop and local-env detachment | `fiber.c:1151–1162` |
| Native public/deferred return | `src/core/native_return.c:37–102`; public `bender_native_ret_pop:96`, deferred `:100` |
| Deferred saved-PC/collector contract | `src/core/native_return.h:10–15` |
| Registration/shape/word/constants verification | `src/core/native_registry.c:55–137`, revalidate `152–164`, explicit register `167–176` |
| Registry and unique lazy lookup | `native_registry.c:258–284`, `310–355` |
| Native epoch invalidated on resume | `vm.c:2377–2382`; publication/invalidate `native_registry.c:280–291` |
| Existing selected call emission | `tools/loop-executor-call.ben:256–300` |
| Collector sees frame's actual function/environment | `src/core/gc_mark.c:623–636` |

Reuse these paths rather than independently reconstructing frame layout, return decoding, poll accounting or GC scheduling. The existing continuation helper already provides most semantics; Capability1 adds a separately opt-in narrowly selected known-contract entry and a justified captured-callee policy.

## 3. Initial eligibility and proof certificate

Emission-time certificate is immutable metadata: caller descriptor identity, exact plain-call PC/word and result/callee slots, exact argument count, intended callee descriptor identity, supported calling convention/version. It contains **no unrooted heap function/definition pointer**. Native descriptors/code have executable lifetime; concrete heap `BenderFuncDef*` is obtained from the live boxed callee, rooted by its caller slot/argument stack and later by the real callee frame.

Caller requirements:

- Existing whole-definition verification and region entry gate have accepted it; no new expansion of eligible opcode/effect classes.
- Plain nonterminal `JOP_CALL`; exact fixed argument count established from the original argument-stack dataflow, not a hint. Dynamic count is checked again.
- Caller state is fully boxed/published at this call PC, including any resident/local scratch state; no raw temporary or borrowed TLS-view pointer survives `BENDER_NATIVE_FRAME` return.
- Argument pushes have already performed their original effects/polls/GC checks. Initial version neither fuses/removes/reorders pushes nor stages fused arguments locally.
- Selected site is within bounded generation policy (e.g. explicit opt-in plus independently verified static target or compatible PGO edge), not unconditional attempts at every call. Selection is profitability only, never correctness authorization.

Callee requirements: live `BENDER_FUNCTION`, exact `argc == arity == min_arity == max_arity`, no VARARG/STRUCTARG/NAMEDARGS/NEEDSENV, a registered matching executor enterable at PC0, supported ordinary return semantics. Reading existing outer captures is handled as below; creating/exposing local closure environments is excluded.

## 4. Identity, registration lookup and epochs

The fast route must prove **all** of:

1. Read live boxed callee from original caller slot at the call point. Check function tag and derive the current `BenderFunction*` and `BenderFuncDef*`; no resolution by name/string/bytecode length/hash alone.
2. Resolve its registered executor through existing attachment policy. If `def->native_code` exists, retain that exact attached descriptor. If not and registry generation has advanced, invoke existing `bender_native_try_attach(def)` *before call effects*; ambiguous/no-match/overflow means ordinary fallback. Use existing exact structural+verifier authority, never a fresh guessed lookup table. Metadata-only attachment/counter effects are allowed and documented separately from program-state no-op refusal.
3. For a selected known target, require `def->native_code == certificate.callee_code` and `native_verified == code`, with `native_verified_epoch == current native_epoch`; otherwise call `bender_native_revalidate(def)` and require success. Registry-generation/descriptor replacement checks cannot be skipped merely because epoch matches: explicit register can replace/drop an attached descriptor without the proposed site having observed it.
4. Definition identity is the **live def pointer plus current descriptor and validation epoch**. Initial implementation keeps no cross-invocation site cache of heap def pointers. Two closure objects sharing a def may be accepted because the executor is frame/instance-generic, but the actual closure object is always passed into frame creation. If a future target specialization depends on closure identity rather than just executor code, it must additionally compare/root that exact function object; that is outside v1.
5. Re-run necessary gating after collector/reentry events through the existing trampoline. Resume invalidates native epoch (`vm.c:2382`); failed comparison returns to VM, never calls stale executable assumptions. Supported raw C mutation between suspensions is detected at resumed validation. Unsupported concurrent mutation of active code/storage is not newly permitted.

Do not embed dynamic `BenderFunction*`/`BenderFuncDef*` into static C sidecars without a lifetime/rooting protocol. A transient C pointer may be held only until ordinary frame creation roots the actual function; no callback/collection occurs while it is unrooted.

## 5. State machine: prepare → poll → committed frame → execute

Proposed entry is an internal sibling/refactoring of `bender_native_call_enter`, not an ad-hoc generated call to `nx_*` and not a C recursion chain. Default legacy helper remains unchanged unless a behavior-preserving common-core extraction is separately proven. New emission/runtime switches default off; existing continuation runtime off-switch remains authoritative (no bypass through a second API).

### A. Preparation, before native-owned call effects

Check runtime opt-in/continuation flag; caller breakpoint/step gate; callee function trace flag; `profile_table == NULL`; exact call word/result slot and pending `argc`; callee identity/registration/epoch/arity/flags; overflow/maxstack and frame-size arithmetic; native-stack overflow latch. Frame depth/capacity/error cases whose exact behavior is not proved refuse rather than predict success.

Refusal leaves caller frame slots, saved PC, argument stack/top/start, pending call, quantum remaining and resume flags untouched. Registry attachment/revalidation/diagnostic counters may change (matching existing lazy-native infrastructure), but no semantic operation or call poll is consumed. Caller takes `NX_EXIT(K,BENDER_NATIVE_VM)` at the original **unexecuted JOP_CALL**; interpreter checks overflow, polls and dispatches exactly once. No partial argument packing or speculative frame push.

If an overflow latch is set, refuse *before native poll*: ordinary `vm_maybe_overflow` clears/raises before JOP_CALL's poll (`vm.c:3132–3133`). Arity or stack-limit failures likewise remain VM-owned; a preparatory refusal must not create a new error order or double poll.

### B. The one call poll

Only after all refusal gates pass, perform the original single condition1 call poll. Preserve the actual auto_suspend/quantum implementation and interrupt-disabled configuration. Do not batch it with callee backedges, charge it twice, cache mutable TLS values, or skip it for a known callee.

If poll trips: no callee frame exists yet, no call counter is committed, argument stack and caller slots are unchanged. Return native interrupt at caller PC K. `vm_native` sets NO_USEVAL/NO_SKIP and returns interrupt (`vm.c:443–445`). This is exactly the ordinary boundary state: it is incorrect to promise two frames at a call that has not executed.

### C. Commit call and establish real callee frame

1. Commit caller frame saved PC to **K** (not K+1), as ordinary `vm_commit` does before `funcframe`.
2. Call **the existing** `bender_fiber_funcframe(fiber, live_callee_function)`. It checks arity before mutation, handles capacity/refresh, nil-fills GC-visible slots and creates header with prevframe/func/pc/env/flags (`fiber.c:925–950`). Do not use C stack doubles as the callee's only argument storage.
3. Arguments are already boxed in fiber's argument stack and become the callee's slots. Actual function pointer in its header roots closure/environment graph. All stale `fiber->data`/slot/frame/argv pointers are discarded because frame push can realloc (`vm.c:3196–3199`).
4. Commit continuation counter once (instead of `native_interp_calls` once) and original call operation telemetry once; preserve counter identity `interpreted Bender calls + successful native transitions` on identical work.
5. Perform the **same** post-call `maybe_collect()` boundary as JOP_CALL after real frame installation (`vm.c:3210–3214` / native helper `688–693`). Arguments/caller/function are scanned before collection. Any cached code/current frame pointers must be reacquired/revalidated after arbitrary finalizer effects.
6. Return `BENDER_NATIVE_FRAME` with callee PC0. Existing flat trampoline chooses current frame's executor; no JOP_CALL dispatch and no recursive C call to hold a raw caller cache across suspension.

Once poll has been consumed or the frame committed, **do not fall back by re-executing caller K**. If post-commit conditions prevent native execution, leave the valid callee frame and exit to VM at its current PC0. This is a successful semantic call with an interpreter body, not a refusal. Similarly, any allocator error/panic follows ordinary committed call trace, not rollback-and-retry.

## 6. Captures: separately gated; v1 excludes them

### Review amendment: registration/revalidation admission is already capture-aware

The suggested verifier gap is **not present in the current source**: `native_registry.c:63` rejects `environments_length < 0 || environments_length > 256`, **not `!= 0`**. Lines65–66 reject NEEDSENV (exposing this activation's locals), which differs from HASENVS/reading an outer closure. Therefore environment count1 passes those checks and reaches the LDU environment-index bound at93–97. No structural-verifier extension is required merely to admit a read-only outer-capture executor.

Both explicit `bender_native_register` (`167–176`) and lazy `bender_native_try_attach` (`310–355`) use the **same** `bender_native_matches` (`136–137`), so explicit registration is not a capture-bypassing loophole. The actual cohort generated `native_init` publishes `nx_1_code` through `bender_native_registry_add` (e.g. `/tmp/mandel-residency-a9rmewnv/mandelbrot/resident/image-native/native.c:662`), not an unconditional explicit registration of the workload closure. Its exported executor-register cfunction exists but publication is followed by ordinary lazy attachment in `vm_native` (`vm.c:448–450`). Metadata records native attachment and successful Mandelbrot execution; the live closure is not manufactured by that cfunction.

`bender_native_revalidate:152–164` reuses `native_structure_matches`; count1/LDUindex0 continues to pass with unchanged words/metadata. A captured closure is rejected from the **call transition** specifically by `bender_native_call_enter` at `vm.c:650`, not from ordinary native executor attachment/revalidation. Thus the precise future change is a reviewed captured-call transition policy replacing that call-enter-only prohibition while retaining NEEDSENV and exact structural/per-instance LDU gates—not weakening registry verification. No such capture transition change is included in v1.

Preparation safety confirmed by code inspection: registry shape/key/constant/word/metadata comparisons, `bender_verify` (`bytecode.c:164–315`) and `bender_verify_symbolmap` are scans returning integer status, with no GC allocation, collection or user callback; try_attach/revalidate only update native metadata/counters after comparisons. They do not normalize closure environments (that remains execution-time LDU). No program-state collection/reentry seam is introduced by lookup/revalidation.

**Implementation scope decision:** Capability1c v1 is explicitly **noncapturing only**; preserve `def->environments_length != 0` refusal. The following future capture-lift proposal remains pending independent review and cannot authorize v1 activation for mandel-iter.

### Future captured-transition proposal (not v1)

`vm.c:650` currently rejects every `def->environments_length != 0`. This is conservative continuation scope, not proof that reading a capture intrinsically requires interpreted call dispatch. A fixed-arity callee may safely reference outer environments **if we enter the actual closure and leave capture access to its existing executor**:

- Keep NEEDSENV/nested-definition/local-exposure restrictions. No captured closure creation, vararg capture construction or private unboxed environment ABI.
- Pass the actual live `BenderFunction*` to ordinary `funcframe`; header.func is that closure, never a definition-only synthetic wrapper. `newframe->env=NULL` is the callee's *own local environment*, not erasure of `func->envs`.
- Do **not** validate/read/normalize/freeze environment slot contents in the call gate. Such work would move original LDU side effects/errors ahead of the call poll or collection. `ldu` continues to obtain frame.func->envs and run its existing per-instance guard/`bender_env_valid` at the original opcode.
- Exact callee descriptor verification already checks each LDU environment-index bound (`native_registry.c:93–97`). Closure-specific null/length/offset/invalid-environment cases remain original-PC execution fallback. No cached MAX-ITER, no assumption all closures sharing a def share captures.
- Same-def distinct closures, offstack/onstack/detached captures, aliases into caller slots, capture mutation while parked and mutation from collection/finalizers must behave like ordinary execution. After push/realloc, on-stack capture uses current referenced fiber data; no retained raw value pointer.
- GC rooting must be explicitly verified through the real frame/function graph (`gc_mark.c:623–636` plus function/env marking), including a callee rooted only through the frame after caller overwrites a slot.

**Safety gate before implementation:** lifting line650 is permitted only through this new reviewed route after the capture/frame/GC differential matrix passes. If collectors, environment lifetime or post-GC current-frame/code handling cannot be proven with existing helpers, v1 must retain environment-count refusal and report Mandelbrot captured-call capability unavailable. Never delete the rejection globally merely to obtain activation.

## 7. Returning without JOP_RETURN dispatch

Use existing `bender_native_ret_pop_deferred`, not a generated custom slot move/pop. At an unexecuted callee RETURN/RETURN_NIL it checks current flags/profile, real caller and saved call word (`native_return.c:40–78`), then pops once, transfers boxed result to decoded caller destination and advances local PC to K+1 (`79–85`). It refuses before any mutation for entrance/tailcall/root/C-caller/unknown-call-word cases; those execute ordinary VM return at the callee return PC.

The trampoline must retain **deferred** saved-PC ordering: caller header still says K while post-return GC sees roots, local result is already in the real caller slot; perform `maybe_collect`, reacquire frame/header, then set saved PC K+1 (`vm.c:742–748`). Public `bender_native_ret_pop` commits saved PC immediately (`native_return.c:96–97`) and is **not** a substitute at this GC seam. Do not double-pop inside a generated executor. Re-gate caller descriptor/epoch and region mask before executing caller K+1; budget exhaustion exits at the correct current frame/PC.

Result remains boxed, including exact numeric payload/signed zero/NaN and heap values; no additional rounding, arithmetic fusion or numeric-only result assumption. Trace/profile returns remain VM-owned.

## 8. Interrupt/debug/profile and observability matrix

| Event | Required exact state / action |
| --- | --- |
| Any preparatory check fails | Caller at K, no new frame, no native-owned call poll; ordinary JOP_CALL performs operation once |
| Call poll trips | Caller at K, pending arguments intact, no callee frame; NO_USEVAL/NO_SKIP via existing VM return |
| Callee backedge/poll trips after call | Real callee frame present at its unexecuted PC; caller header still K; both frames/all slots published; ordinary resume revalidates epoch |
| Callee hits boundary/error/debug request | No synthetic rollback; current callee frame and original PC go to VM |
| Native return refuses | Callee return still unexecuted; ordinary JOP_RETURN owns it |
| Return succeeds, collection mutates code/captures | Boxed result rooted in caller; saved callPC visible until GC complete; revalidate before continuing K+1 |
| Chain budget expires | Current actual frame and PC remain restartable; no extra/missing language poll |
| Breakpoint or stepping active | Existing VM native bypass + runtime gate; no fast edge around marked code |
| Profile table active / traced callee | Ordinary path runs exact call/return trace/profile hooks; no bypass |
| Runtime feature disabled / unsupported ABI / rejected registration | Ordinary same-PC fallback; no uninitialized sidecar/output use |

Debug entry bypass (`vm.c:2690–2698`) is not sufficient alone: check runtime flags at the call gate and retain descriptor verification against breakpoint words. No resume flags are cleared by the proposed helper. Do not repurpose poll-view pointers across calling executors; a caller must end its C invocation at transition and acquire any required view afresh when it later resumes.

## 9. Explicit no-go list

Initial route refuses:

- Callers not already executor-eligible (including measured vararg full-PBM main); no invented outer algorithm.
- Tailcall/return-call fusion, terminal call, fused call superinstructions, optional/variadic/struct/named args, dynamic/unproved argument-stack shape.
- Keyword resolution, cfunctions, FFI aliases, containers, method dispatch and other non-Bender-function callees; existing ladder/VM remains authoritative.
- Callees without uniquely attached/explicitly valid registered executor, PC0-disallowed region, identity/descriptor/epoch mismatch, verifier failure, ambiguous registration, unsupported certificate/version.
- NEEDSENV/local closure exposure/nested definitions, unknown flags or unsupported escape behavior. Captured outer-read support only as section6 proves; no cached captured value.
- Trace/profile/breakpoint/step contexts, overflow/capacity arithmetic not safely handled by existing frame helper, altered call words or unsupported return frame.
- No C recursion as continuation, frame elision, raw unrooted boxed pointers across GC, synthetic fake header, cached caller slot pointers across realloc, stale heap-def site cache, mutable TLS value caching or cross-resume borrowed poll pointers.
- No poll removal/batching/weight change, GC check movement, saved-PC advancement before collector seam, reinterpretation of profile fractions as speedup, or hand-tuned Mandel-only C body.
- No default enablement until separately reviewed; existing source/C off mode remains byte-identical apart from separately authorized unrelated changes.

## 10. Required implementation/review gates (not claimed run)

1. **Selection/refusal:** source-defined fixed-arity ordinary callers, different callee/closure at same site, same-def distinct captures, nonfunction/cfun/container/keyword, wrong argc, unregistered/ambiguous/replaced descriptor, epoch/word/constant mutation, disabled feature, missing sidecar/ABI mismatch. Fail closed without touching program state or consuming poll.
2. **Boundary exactness:** interpreter vs old continuation vs new route, every caller/callee slot payload, argument stack, frame indices/header.func/env/prevframe/flags, both PCs, quantum remaining and flags on call-poll ordinal and callee-poll ordinals. Include zero/one/negative remaining in defined decrement domain, auto_suspend and interrupt-disabled builds.
3. **Captures/GC:** offstack/onstack/detached/null/short/invalid env; aliases into caller; mutation across poll/resume and collection; forced stack realloc; callee only rooted by real header; collector hooks inspect saved callPC and result slot; panic stacktrace names real caller+callee and original PCs.
4. **Returns:** number bit patterns/signed zero/NaN/heap result/nil, entrance/tail/C-frame refusal, chain budget/deep chains, post-return collector mutation, no double-pop/result store/call.
5. **Debug/profile:** breakpoint toggled between resumes, stepping, traced actual closure, profile-call/calledge/return coverage via fallback; counter identity old/new with exact same dynamic calls.
6. **Build/golden:** default-off callgraph golden, existing native/continuation/return-GC/closure/private-call tests as affected, no-NaN-box/portable-dispatch/nointerrupt/ASan-UBSan. Versioned new API/sidecars initialize all outputs and honor rejection; baseline clients keep existing ABI.
7. **Activation/data flow:** separate untimed hooks prove ordinary caller and selected callee executor actually chain; linked path lacks JOP_CALL dispatch for successes and retains real frame/poll/GC functions. Verify an unrelated preexisting eligible caller, not only an isolated orbit driver. Report refusals/coverage and any unavailable captured route honestly.
8. **Measurement boundary:** after independent review and correctness, new unique same-runtime/image/flags cohort, whole-output parity, hashes/source commands, balanced protocol by Terra, explicit host freeze/stop. Static linked existence and sample shares are not a speedup claim.

## Review decision requested

Approve the narrow **boxed real-frame known-descriptor continuation route**, with captured outer reads conditionally supported through actual closure frame entry and unchanged LDU—not a direct raw C-kernel call. Review the capture-lift proof and post-GC revalidation boundary before selecting implementation API details. If either cannot be established locally, start with noncapturing callees and explicitly exclude captured Mandelbrot rather than compromising the contract.
