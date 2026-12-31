# Poll v2 2b-iii: independently gated call-enter increments

**AI-authored design plan only.** User requirements and the decisions approved in `d881c5a32` govern this plan; no runtime correctness, build, performance or test result is claimed here. Baseline is `bd3a08bc9`, following registration `7eeb81d44`, environment attachment `2fbac1da8`, activation/ledger `3f42525c9`, suspension `09062f134`, and recovery `bd3a08bc9`. Do not apply the partial patch wholesale.

## Evidence and conventions

The normative source is `docs/internals/poll-v2-trampoline-abi.md` (ABI below), especially :73-85 (outputs/validation), :175-189 (ledger/FRAME), :195-227 (recovery), :229-247 (ownership/resources/fork), :257-282 (acceptance/approved decisions). Its historical “proposed” wording does not undo approval at :271. Existing-code citations below refer to the baseline. Patch citations `P:N-M` mean physical lines of `/tmp/poll-v2-step2b3-partial.patch`, SHA-256 prefix `490cd990`, base `bd3a08bc9`; they are **not** resulting-source line numbers. Preserve the patch and inventory as review evidence, not prerequisites for future builds.

For an unambiguous 17-item closure ledger, G1–G17 number the bullets in `/tmp/poll-v2-step2b3-gaps.md:12-28` in order: G1 hot locks; G2 hot allocation; G3 frame failure/commit ordering; G4 frame coverage; G5 fork race; G6 unchecked call-enter; G7 FRAME GC/wiring; G8 entry/reacquisition policy; G9 open/view/check validation; G10 exit fatal semantics; G11 resume order; G12 activation lifetime; G13 reverse exclusion; G14 registration generation and absent lazy/private routes; G15 public constants/default symbols; G16 build integration; G17 broken/unverified loop. Inventory :30-34 adds the missing integration/mutation acceptance suite. Closing a bullet with multiple concerns requires every concern, not its first test.

## Delivery discipline

Each numbered item below is one implementer-sized commit with its own tests. Order is deliberately conservative and linear: **01 → 02 → 03 → 04 → 05 → 06 → 07 → 08 → 09 → 10 → 11 → 12 → 13**. No public VM execution hook until 08; 01–07 exercise internal drivers. No emitter migration, time mode, public-layout extension, v1 semantic change, public detach, or fork census invention. New cohesive modules should be approximately 500 lines or less, never over 1,000; changes to oversized `vm.c`/`fiber.c` are small hooks only. Split test drivers by concern rather than accumulating one enormous file.

Every commit: clean diff check, focused new assertions plus existing native registration/activation/recovery tests in both GC arena modes; record exact build flags and actual commands/results. Use `make NATIVE_EXECUTORS=1 test-native-registration-v2 test-native-activation-v2` as the existing focused baseline (Makefile:1428-1460). Add each new target in the same commit as its test. No synthetic observation test substitutes for eventual real dispatch. Each gate must pass before starting its dependent commit; failed resource injection must assert unchanged state, not merely survival. No tests are executed by this document-only task.

## 01 — Runtime-owned activation reservation and immutable binding

**Scope/files:** `native_activation_v2.[ch]`, `native_registry_v2.[ch]`, `native_recovery_v2.inc`, a new focused binding module/test, Makefile, `meson.build`, `src/boot/boot.ben`. Allocate/reserve the activation before executor entry, keeping only the opaque facade automatic. Define ownership until normal finish or actual unwind and retain side records until try/cookie references detach. Reserve VM/owner/stack IDs and lookup storage before entry; use noncreating lookup afterwards. Obtain a process-long immutable record and selected execute pointer once, with entry proof; cache descriptor, capabilities, poll metadata, region metadata and trusted frame binding in the activation. No live environment pointer or stack-data pointer is cached across invalidating seams.

Existing seams: `native_activation_v2.h:20-39`, `native_activation_v2.c:85-103,198-210,240-264`; allocating recovery lookup `native_recovery_v2.inc:24-52`; locked/re-proving attachment APIs `native_registry_v2.c:239-250,280-305`. Distinguish a fallible cold entry proof from nonallocating/no-lock cached revalidation on resume. Build a nonallocating structural comparison/verifier path against the retained immutable record; do not merely move `nv2_matches` behind another wrapper. Entry does not hold a registry lock while executing, allocating, or invoking callbacks.

**Patch:** reuse observation field layout and immutable-borrow intent from P:126-148,412-424 only as design input. Discard their locked observation implementation and automatic activation P:264-278. Reuse paired recovery cleanup intent, not raw pointer lifetime assumptions. Closes G1/G2 infrastructure and G12; G1/G2 remain gated through 03/04.

**Tests/gate/acceptance:** injected allocation/ID failure before begin falls back before native effects; cache survives unrelated registration; nested unwind/park removes exactly one owned activation without UAF/leak. Instrument lock acquisition, allocation, collection and callbacks and trap if reached from proposed hot revalidation (success and failure). Existing driver remains dormant. Register source/include dependencies now, using Makefile:295,377, `meson.build:230`, boot list near :7737 as anchors; this begins G16 closure.

## 02 — Transactional frame identities at all creation and retirement seams

User-approved split: 02a identities/funcframe/cframe, 02b reset transaction, 02c tail staging, 02d unmarshal; failed transactions preserve observable slots, headers, top/offsets, sidecars, arguments, environment attachment and status, excluding capacity and data pointer. Orchestrator-approved refinement: eager identities only while process-global atomic attachment count is nonzero; frames predating admission return zero from noncreating observation and must refuse v2 entry (03), never receive a cold census. Pop retires existing identities even after last detach. Relaxed count gates establish no happens-before relation: a zero observation must refuse; visibility requires a lock, a thread join, or same-thread registration. Until 02c tail staging, successful tail replacement retires the old identity and reserves none, so lookup returns zero and v2 refuses. Known performance debt (AI-measured, 3 alternating native pairs, median user seconds): enabled dummy attachment binary-trees16 1.84→2.92 (+58.7%), fannkuch10 3.87→4.25 (+9.8%); no attachment 1.84→1.88 (+2.2%), 3.89→3.93 (+1.0%), load 8.77/6.55/5.90. Enabled eager allocation/hash/serial cost; refine to per-VM admission and per-fiber presence bits or serial slots in frame headers later (no public-layout extension here).

**Scope/files:** a frame-sidecar module/header, `fiber.c`, recovery module, deserialization module(s) discovered by write audit, focused frame tests and target. Inventory **all** writes to frame links/offsets and all creation/reset/free/load paths in the repository before editing. Initial anchors: `fiber.c:357,559-562,779-824,917-956,1057-1122,1124-1163`; completion cleanup `vm.c:4012`; function and C calls `vm.c:381,2993,3020,3048,3091,3116,3491,3503`. Include tail replacement, cframes, entrance frames, pop, fiber reset/address reuse, and restored image frames. Prove deserialization either constructs fresh identities before exposure or refuses unsupported active state; never serialize sidecars.

Prepare storage and never-reused serial before any stack/frame mutation, detach, optional-argument rewriting, or fallible growth that could leave half-installed identity. Use reserve/commit/cancel; preserve old tail identity until replacement commits. Sidecar OOM/serial exhaustion is a pre-mutation VM resource error, not `nv2_fatal`. Reservation cleanup must survive longjmp; collection-boundary fatal rules still apply. Already-issued frame IDs remain valid after exhaustion. Frame install work is not a poll helper.

**Patch:** reuse offset+serial concept and noncreating lookup P:296-338, pop/teardown intent P:33-40,342-357. Discard fatal malloc P:319-326 and early hooks P:17-32. Closes G3/G4 and supplies trusted frame state for G1/G2/G9.

**Tests/gate/acceptance:** table enumerates each audited write site and test or impossibility proof. Same-offset pop/reinstall, tail, C frame, reset, longjmp, storage growth failure, serial exhaustion, GC and unmarshalling never reuse identity or discard a still-live identity. Assert byte/field-equivalent old stack, frame, sidecar and arguments after each pre-commit failure. No first-use sidecar allocation remains in observation.

## 03 — Public open/view/check/poll and exit contract

**Scope/files:** new public-protocol module, activation engine/header, installed `bender-native-v2.h`, focused protocol/death tests, build lists. Implement signatures/constants/status documentation from ABI:25-85 without changing value layouts. Authenticate invocation pointer by comparison with current facade **before dereference**; authenticate all five handle fields through TLS before bound state. Zero full supplied outputs on ordinary results; null required output has its specified no-effect error. Independently observe actual committed frame via 02, not the cached entry view. Validate state, kind and declared PC even for false polls before any publication/accounting. Pending is terminal ERROR, not stale escape. A true valid poll invokes the legacy predicate exactly once; no-interrupt retains validation and cannot produce POLL authority.

Exit reason/token/null ordering must follow ABI:75-79,181-189. Only POLL reads a required token, after invocation/reason validation; all other reasons require NULL. Separate ordinary malformed pre-effect errors from nonallocating fatal unverifiable/post-effect misuse, missing executor result, conflicting pending exits, altered output or unmatched ledger. Verified DEOPT_ONLY permits VM only with saved last-issued identity, no fresh ID. FRAME validates both identities, never treats target as origin. Keep error and fatal cases explicitly tabulated; ERROR never permits effects.

**Patch:** signatures P:489-496 are reusable after ABI audit; rewrite P:150-208 rather than retaining publication-before-validation or ERROR-for-fatal shortcuts. Existing ledger seams `native_activation_v2.c:106-142,213-258` are references, not evidence public checks already exist. Closes G9/G10/G15 API portion; completes G1/G2 for these helpers.

**Tests/gate/acceptance:** full output-zero/status table for false/true, bad kind/PC, nulls, stale owner/generation/invocation/frame, noncurrent facade, pending repeated/false poll, fabricated/cross-frame/replayed tokens, every exit pair, missing/altered result; death tests verify fatal paths without allocation/locks/diagnostic formatting. Counter is untouched on every rejected/false case; one decrement per accepted true poll. Compile C/C++ layout assertions; no-interrupt tests preserve CUSTOM.

## 04 — Authenticate then reacquire on suspension resume

**Scope/files:** protocol/reacquisition module, activation/recovery engine, resume tests. Use `native_activation_v2.c:145-175` and ABI:209-227,241. First zero/validate output and authenticate owner, RUNNING stack incarnation, live TLS-top activation and single-use suspension serial; only then inspect actual VM/frame/definition/descriptor/epoch. Never resolve registry attachment before cookie authentication. Re-proof immutable record nonallocating/unlocked, with v1-equivalent off-switch, trace, profile, breakpoint, region, GC and structural policies audited against `vm.c:237-260,399-425,556-595`. Conservative epoch-change deopt is acceptable; document that choice consistently rather than claiming successful re-proof always resumes.

Consume a valid cookie once. Verified live pre-effect failure or invocation-ID exhaustion enters DEOPT_ONLY with zero handle and saved correlation, without minting a throwaway ID. Wrong-stack/frozen/abandoned/retired cookies install no top and grant no deopt escape; unverifiable state follows the fatal contract. Success alone mints a fresh invocation ID. Borrowed view/registers must be reacquired after the seam.

**Patch:** discard P:220-231 (observation before authentication and ID-before-gate); use suspend shape P:209-218 only after capability/output audit. Closes G8 reacquisition/G11 and remaining G1/G2 resume concerns.

**Tests/gate/acceptance:** cookie replay, wrong owner/stack/VM, frozen/abandoned, changed actual frame/definition/count/words/region, epoch/GC/off-switch/profile/debug mutations, exhaustion, valid unchanged resume. Assert old handles stale, exactly one cookie consumption, no old stack pointer reuse and no lock/allocation/callback in every resume path. Nested callback-local catch preserves ancestor cookie; crossing unwind abandons it.

## 05 — Checked call-enter transaction, still no VM dispatch

**Scope/files:** call transaction module, activation engine/header, minimal fiber reservation integration, focused call tests. ABI:187-189 and `vm.c:433-530` provide the checked all-or-nothing behavioral reference. Validate READY, capability, exact CALL metadata/committed PC, callee shape, argument count/publication, stack/arity/runtime policies before mutation. Require a preceding successful non-expiring CALL checkpoint for this invocation/site; retain bounded internal evidence invalidated by conflicting state changes (no new public token, no second decrement). Compare this rule against the ABI and document the evidence lifecycle in the internal header.

Reserve target serial and transition storage using 02 before effects. Suspend before any fallible preparation/allocating seam, with recovery ownership established first. Replace the patch's direct phase edits with a private checked transition that authenticates its internal transaction/cookie, observes the actual target at PC 0 and seals origin+target. Interpreter target descriptor zero is legal. Pre-effect refusal leaves READY/original PC/no transition; a real unwind after a fallible seam must not masquerade as pre-effect refusal. Only FRAME exit follows success.

**Patch:** reuse conservative callee-policy checklist P:246-251 and no-double-charge intent P:252-253; discard P:254-261, especially restoring old invocation manually. Existing frame ledger `native_activation_v2.c:130-142` needs a checked suspended-transaction completion, not bypass. Closes G6.

**Tests/gate/acceptance:** absent/false/expired/wrong-PC CALL evidence; invalid callee/arity/capability; every reservation failure; native/interpreted target; collection/reentry/unwind during preparation; origin correlation distinct from target; conflicting exits fatal. Compare frame/args/PC and poll charge with interpreted reference. No direct SUSPENDED→READY reset and no restored old authority.

## 06 — Family reservation and registration generation isolation

**Scope/files:** `native_registry.[ch]`, `native_registry_v2.[ch]`, attachment tests. Add a family-reservation query independent of structural eligibility: invalidating a v2 execution proof must not delete the reservation and then permit v1 overwrite. Reservation lasts until definition destruction (or successful same-family replacement); no detach API. Distinguish reserved-but-ineligible from runnable. Direct v1 refusal preserves existing fields; lazy v1 refusal occurs before attach-generation/attachment mutation. Maintain cross-family ambiguity rules.

Baseline destructive observation `native_registry_v2.c:239-250` cannot implement reservation. v1 anchors `native_registry.c:226-240,481-510`. Direct v2 admission may set the appropriate native-possible hint, but registration must not clear/reset an active poll generation; lazy metadata-only registration must not become invocation authority. Audit VM initialization/hints at `vm.c:4085,4104,4291,4547`.

**Patch:** discard re-proving exclusion P:379-391 and unconditional generation activation P:399-405; reuse intent only. Closes G13 and G14 generation portion.

**Tests/gate/acceptance:** both direct/lazy v1 attempts after valid and mutated-invalid v2 attachment; inverse v1→v2 conflict; failed same-family replacement preserves old record; destruction/address reuse clears reservation. Register during a suspended/live invocation and verify generation, cookie, token and unrelated handles unchanged. Metadata-only lazy admission does not reset accounting or execute.

## 07 — Enforce interim fork refusal with an admission barrier

**Scope/files:** registry/admission module, activation begin/retire/abandon, `os.c`, fork tests. Refuse supported fork whenever **any process-wide v2 activation exists**, including suspended/frozen/parked/pending/FRAME_READY/DEOPT_ONLY. Use a process-wide admission mutex shared by activation insertion/removal and fork guard, not merely an atomic live count. Acquire after event preparation and before final count check; hold across syscall (including EINTR retry). Entry must acquire the same barrier before making an activation live. Retire/abandon count exactly once under it, including longjmp. Release in parent, child and failure paths before event-child callbacks, allocation or panic. Under the supported single-thread fork contract the caller owns the inherited unlocked-by-owner barrier in the child; document platform mutex assumptions, and refuse a platform if this cannot be established. Do not claim this one barrier proves all runtime locks or permits threaded fork.

Anchors: `os.c:1587-1634`, registry mutex `native_registry_v2.c:11-22`, activation insertion/abandon/finish `native_activation_v2.c:99-103,198-210,240-258`. Specify lock order relative to metadata locks and never hold the admission barrier across callbacks. Plan 9/unsupported synchronization paths refuse conservatively where equivalent proof is unavailable. Raw embedder multithreaded fork remains unsupported, child exec/_exit only.

**Patch:** discard atomic-only P:57-84,284-287 and standalone early check P:448-455. Closes G5. This is the user-authorized **interim restriction**, not implementation of ABI:243-247's eventual suspended-caller fork support.

**Tests/gate/acceptance:** deterministic barrier test pauses a concurrent independent-VM entry between preparation and syscall; prove it either precedes refusal or waits until fork completes. Exercise every live phase/parked ancestor, clean fork, syscall failure/EINTR, child/parent unlock, exact-once unwind removal. No leaked lock on refusal/panic. Single-thread tests alone cannot establish race closure. Existing event fork behavior unchanged when no v2 activation exists.

## 08 — Real VM invocation through one cohesive hook

**Scope/files:** execution/trampoline module, minimal `vm.c` hook/header, real smoke test and build lists. Now connect 01–07 behind one call at the native-entry seam (`vm.c:237-260`), retaining existing result routing rather than duplicating GC/interrupt logic in the macro. Entry reserves and proves before invoking executor; return authenticates actual state and consumes exactly one exit. Reload stack/func/PC after every frame or allocating seam. Never invoke a v2 pointer through a v1 type.

FRAME sequence must be explicit: validate/seal target transition while origin still provides checked recovery coverage; perform the existing required collection check under a surviving suspended activation/transition guard; reacquire/re-proof target; consume/retire origin once; then create a fresh target invocation if eligible, otherwise return to interpreter. The guard must not make origin READY or preserve a pending token. Finalizers/nested VM entry during collection must see only legal suspended ancestors. Compare v1 loop `vm.c:556-595` and ABI:181,189,205. If the existing engine cannot represent this safely, add the private guard before wiring, not a post-retirement `maybe_collect` shortcut.

**Patch:** reuse result mapping P:279-282 and nil smoke fixture P:515-528,580-599 after tightening expected outcome. Discard macro expansion P:460-477, especially collection after finish, and automatic activation P:265. Closes G7, G8 entry and real-observation portions; verifies G12 on actual dispatch.

**Tests/gate/acceptance:** real nil VM exit, checked native→interpreted FRAME, native→native FRAME, POLL, CUSTOM; force collection at FRAME seam with reentering finalizer and suspended ancestor; mutate target proof during seam. Count entries/retirements and assert target PC 0, distinct frame IDs, current reloads and no callback under READY/pending authority. Default/v1 path remains behavior-identical.

## 09 — Lazy and private route parity

**Scope/files:** lookup/selection module and registry APIs, trampoline hook, route tests. Complete atomic lazy attachment after full cross-family unique proof and private executor selection bound to the same immutable descriptor. Existing prospective-only candidate `native_registry_v2.c:292-309` and private storage :31-35,213-233 are not dispatch. Gate PC0/specialized routes identically; no new bypass in oversized VM code. Define lock ordering/snapshot reconciliation across v1/v2 registries so concurrent registration cannot turn an ambiguous candidate into an accepted lease.

**Patch:** none supplies this work; do not infer support from P:272's direct-attachment test. Closes remaining G14.

**Tests/gate/acceptance:** direct/lazy cold/warm/private, ambiguous/poisoned/cross-family candidates, mutation before commit, private metadata/permission mismatch, concurrent unrelated registration; every accepted route uses the same helper/FRAME/recovery contract and count trace. If routes are deferred instead, mark 2b-iii incomplete and obtain explicit scope approval; do not silently call G14 closed.

## 10 — Behavioral differential traces (budgets 2 and 3)

**Scope/files:** split real-execution C fixtures, trace comparator, Makefile targets. Add a loop that terminates, deopt, frame call and nested native→VM→native. For **each budget separately**, compare interpreter and v2 semantic outputs, slots/effect trace, original PC at every conceptual true/false poll, total poll invocations, true poll charges, expiry counts and interrupt restart PC. Budgets 2 and 3 each require identical interpreter/v2 poll and expiry counts; they need not equal each other. Include precompiled v1 coexistence and each route from 09.

**Patch:** use P:529-579,600-603 only as a fixture sketch; independently verify opcode encoding, truthiness, numeric tags and PC2/PC3 restart. Never accept expiry-only comparison P:601-602 or a hung test as evidence. Use bounded execution/timeouts and consume results. Closes G17 and differential gaps in inventory:30-34.

**Tests/gate/acceptance:** deterministic exact expected traces plus paired equality, at both budgets and arena modes; count false checkpoints and retries (no already-charged continuation semantics). Explicitly test CALL has one charge across call-enter and superinstruction fallback. Keep budget 1/200 broader ABI acceptance separate, not silently waived.

## 11 — Real recovery, signals and CUSTOM integration

**Scope/files:** separate callback/signal/frozen-stack execution tests and targets; only fixes strictly identified by these tests. Suspend/resume across allocating callback and collection; callback-local try catches signal mid-executor through nested VM entry, preserving suspended ancestor; outer catch really crosses/abandons executor, including pending cancellation exactly once. Test GC-local catch versus forbidden GC-boundary crossing in subprocesses, freeze/park/load, injected resume/cancel, host/fiber chains and save/load refusal with only parked native ancestors. Exercise CUSTOM independently of POLL, including no-interrupt builds.

**Patch:** reuse collection smoke idea P:522-526, not its permissive success-or-deopt assertion as full reacquisition proof. Existing recovery anchors `native_recovery_v2.inc:54-134,140-194` and ABI:219-227 define obligations. Closes remaining integration coverage associated with G7/G8/G11/G12.

**Tests/gate/acceptance:** instrument actual API entry, callback, signal target, abandonment, cookie consumption and rekey traces; budgets 2 and 3 retain identical poll/expiry counts against interpreter where conceptual polls exist (CUSTOM has separate cause/count). No global TLS clearing, ancestor resurrection, leaked activation, stale automatic-pointer dereference or pending escape.

## 12 — Mutation/failure matrix and adversarial protocol gate

**Scope/files:** protocol/mutation test fixtures, machine-readable expected-results table, death-test harness. Each row records API, starting phase, injected change, expected status/fatal outcome, zero output, accounting delta, resulting phase/cookie disposition and actual observed result. Cover words, constants, scalar/count/flags, symbolmap verification, descriptor/family reservation, region, epoch, runtime off-switch, trace/profile/debug/GC, frame offset reuse, owner/VM/generation, stale facade/handle, cookie/token replay and every kind/PC/reason/output field. Include all issuance/storage exhaustion sites and null outputs. Run each applicable row before/after suspend and during nested callback, plus false and terminal polls. No arbitrary dangling output pointer tests outside the C contract.

**Patch:** no mutation work exists (inventory:33-34). Reuse none as evidence. Closes the inventory's missing mutation acceptance; independently challenges G1–G15.

**Tests/gate/acceptance:** every row has a deterministic executable assertion and counter/phase trace; fatal cases isolated and classified, not generic crashes. Traps demonstrate zero allocations/locks/callbacks/collection in hot helpers and their failure paths. Independent strong review signs off validation order and fatal-versus-error table against ABI before final acceptance.

## 13 — Clean build, sanitizer and symbol boundary acceptance

**Scope/files:** build/test targets, build dependency lists, test report documentation only; no unrelated runtime changes. Audit separate compilation and amalgamation inclusion/dependency regeneration, Meson, installed header and static/shared links. Original anchors Makefile:295,377,1428-1466; `meson.build:230`; P:5-9,89-91 include intent needs proper dependency tracking, not double inclusion. Close G16 and G15 default-symbol portion.

**Patch:** retain build-list intent only. Run clean default and native-enabled full suites, both GC arena modes, no-interrupt configuration, C/C++ header checks and ASan real execution/recovery/mutation tests; investigate sanitizer errors, do not suppress them. Inspect default final binary/library with `nm`, recording exact artifacts and symbol lists. Default must have no v2 **execution** helpers/hook symbols; baseline registration marker and UNAVAILABLE registration stubs (`native_registry_v2.c:195-237`) are an explicit allowlist, not a new regression. If a literal zero-v2-symbol requirement is demanded, stop for ABI/user decision rather than removing approved hard registration symbols. Assert native-enabled symbols link and execute on all routes; no default unresolved references.

**Acceptance:** clean rebuild after touching each new include proves dependencies; no stale generated source masks missing integration. All 01–12 gates and independent protocol/fork/lifetime review green; final diff contains only scoped runtime/tests/docs and no public layout change. Retain raw logs, trace tables, sanitizer configuration and symbol lists. This correctness gate does not claim ABI §9 performance acceptance: numerical throughput/latency tolerances still require user agreement before such a claim.

## User decisions and explicitly deferred work

* **No new decision needed** for immutable cache/reservation, frame sidecars, exact validation/fatal behavior, runtime-owned activation, checked call, family exclusion, no-interrupt validation, code lifetime or count-only semantics: these implement approved ABI decisions. The conservative epoch-change deopt policy is an implementation choice to document and test, not permission to skip current-state proof.
* **Interim fork refusal is user-directed for this task.** It intentionally narrows eventual approved suspended-caller fork support until a real runtime thread/lock census exists. Future relaxation needs that inventory and independent review; this plan does not invent one or excuse a check-then-fork race.
* **Default symbol wording:** use the baseline registration-stub allowlist described in 13. Only a request to remove those existing ABI symbols requires a user choice.
* **Performance:** user numerical tolerances remain outstanding under ABI:265; do not manufacture them or block correctness planning on them.
* No new public CALL token or public transition phase is proposed. If enforcing checked CALL evidence or the surviving FRAME collection guard proves to require an ABI-visible semantic change rather than private state, stop and ask the user before implementation. Lazy/private execution remains part of full 2b-iii completion here; narrowing it needs explicit scope approval.

The partial handoff's earlier focused passes are historical, limited observations only. They do not waive any gate above, and its latest loop/count edits were explicitly unverified.
