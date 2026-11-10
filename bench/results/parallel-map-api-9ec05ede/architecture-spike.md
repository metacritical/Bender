# Yield/cancellation architecture checkpoint (NOT final implementation)

Initial library proc/map test51/51 only covered fast callbacks/replies; liveness test exposed nested shared-stack guard. Preserve as partial evidence, not safe API. Initial defer/protect nesting cannot suspend under shared ev/go/proc ancestors; exact error `nested fiber suspended under a shared-stack ancestor (await outside protect, or use private fibers for coroutines)`.

Source audit:
- fiber.c:520 initial fibers private (`shared_stack=0`).
- ev.c:4929..4957: ev/go FUNCTION sets shared_stack from VM; supplied fiber leaves it private.
- vm.c:2980,3030,3405: nested resume/propagate await with shared ancestor rejected. Private child alone does not help if ancestor shared.
- ev.c:856 cancel schedules error to target task only; no ownership cascade.
- boot.ben defer/protect/try resume nested fibers. ev/with-deadline targets root and checks actual current fiber.
- fiber status dead/error terminal, cannot resume(vm.c3419); pending/new/debug/suspended/interrupted not proof abandonment. No public reset found.

Bounded primitive spikes exit0:
1. lifetime-spike: explicit private ev/go(fiber/new...) protect+actual await succeeds; actual invocation child becomes error on caught deadline with root alive; separate task cancellation while root alive.
2. coordinator-spike-v2: private coordinator holds actual invoking fiber strongly, watches terminal status; caught deadline/live root and canceled child/live root both trigger cleanup-requested then observable owned proc death; worker forced death ends coordinator; buffer1 late reply doesn't block. Initial v1 incorrectly used proc/self under nested-spawner env(returnednil); corrected native proc/self-pid. Retain failure.
3. shared-callers-spike: actual ev/go FUNCTION(shared) caller canceled, main-lane proc caller killed, main root remains alive; cleanup-requested then owned proc deaths; nil-worker completion. No arbitrary C blocking cancellation claim.

These spikes prove tested primitive behaviors, NOT a complete map ownership implementation. No public API rewrite performed yet. Existing boot implementation remains experimental/unsafe under long awaits and not committed.

Option A candidate: O(1) private coordinator and private watcher per invocation, no per-chunk tasks. Worker directly executes map f (no nested protect), so callback may await; unexpected callback/result encoding death yields generic worker failure rather than original callback error. Watcher holds actual invoking fiber and per-call state, not root; terminal while pending requests cleanup/cancel of coordinator/workers, state disambiguates normal completion; buffered1 final result safe if caller gone. Private coordinator defer cleanup safe, no shared ancestor. Error cleanup never waits; success awaits worker exits. Need prove full setup/config/submission/result/error/cancel state machine before shipping. Poll interval is not a hard bound under scheduler blockage. Manually abandoned nonterminal coroutine/debugger suspension not observable; narrow supported task terminal cancellation semantics required.

Option B candidate: computational non-yielding callbacks only under protect preserves original callback error; still requires private coordinator and exact-invoker lifetime handling (non-yielding callbacks do not fix coordinator waits). Fits benchmark but narrower, should not silently claim arbitrary callback support.

Recommendation A minimal O(1) coordination if parent approves these lifetime limitations; otherwise strict arbitrary abandonment without runtime hook is a library-only blocker. Await parent decision before public semantics/implementation changes. No runtime C/compiler changes.
