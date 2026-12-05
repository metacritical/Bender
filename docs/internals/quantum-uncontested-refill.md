# Uncontested quantum refill

*AI-authored design note (agent-implemented change; the user set the goal and
the exactness requirements).* Code: `src/core/quantum_refill.c`,
`src/core/quantum_refill.h`, hooks in `src/core/vm.c` (`vm_qrefill_or_suspend`,
label `vm_quantum_exit`), `src/core/ev.c` (`bender_loop1_turn`,
`bender_ev_qrefill_sched_step`), `src/core/ev_turn_body.inc` (arming),
`src/core/proc.c` (`bender_proc_inbox_attached`, `:quantum-refills`). Test:
`test/suite-quantum-refill.ben`. `BENDER_QUANTUM_REFILL=0` restores the
previous behaviour exactly; it is an internal, undocumented test hook for the
differential suites, not a user switch.

**Since the automatic quantum** (`quantum-automatic.md`, AI-authored): a
truly sole task runs dormant and never expires, so this refill now applies
only to a task that is armed but alone in the run queue, e.g. beside a
pending I/O listener. It also declines while a posted event is pending
(`quantum_posts`), so the turn can sample it at the yield, and an arm request
(`BENDER_AUTO_SUSPEND_ARM`) is consumed before the predicate runs.

## Problem

Every `JOP_CALL`, tail call, resume and taken back-edge polls the quantum
(`vm_poll_at`). After `BENDER_QUANTUM_BUDGET` (200) polls the fiber returns
`BENDER_SIGNAL_INTERRUPT`, the event-loop turn re-queues it at the tail, ends
the turn, and the next turn pops it and resumes it with a fresh budget; the
resume prologue of `run_vm` then re-executes the polling instruction. When the
fiber is the only runnable work this round trip changes nothing observable,
yet it cost e.g. 25,000 parks per `pi sum` call (8.2 ms vs 4.6 ms with quanta
off).

## Mechanism

1. The turn (only when driven by `bender_loop` or the root turn driver, i.e.
   `owned`, and only at top level, `bender_vm.fiber == NULL`) stores the task
   fiber in `bender_qrefill_armed` immediately before `bender_continue_signal`
   and clears it immediately after. A bare `bender_loop1()` from an embedder,
   and every direct `bender_continue` from C, never arms: those callers can
   run code between turns or observe the INTERRUPT themselves.
2. When a quantum poll trips, `run_vm` (`vm_qrefill_or_suspend`, used by
   `vm_maybe_auto_suspend` and by the native executor interrupt exit inside
   `vm_native`) commits `pc` and calls `bender_quantum_refill_vm(fiber)`.
3. If the predicate below holds, that function applies the net bookkeeping of
   park + re-queue + turn + pop + resume and returns 1; `run_vm` jumps to
   `vm_quantum_exit`, which is the resume prologue: `vm_restore()`,
   `vm_native_attach()`, then `vm_next()` (= `vm_native()` + dispatch of the
   unexecuted instruction). The instruction is therefore re-executed from its
   start, including its poll, exactly as after a real resume (the debit that
   lands on the fresh budget is the same one).
4. Otherwise it returns 0 and the old suspend path runs unchanged.

The check runs only at expiry (once per 200 polls); the non-expired poll path
is unchanged.

## Predicate (all required)

| # | Condition | Why |
|---|-----------|-----|
| P1 | `BENDER_QUANTUM_REFILL` is not `0` | Internal A/B test hook. |
| P2 | `fiber == bender_qrefill_armed == bender_vm.fiber` | The running fiber is the task that the current owned turn resumed at top level. An alive fiber cannot be resumed again, so this also pins resume depth 1: `bender_continue_no_check`'s nested-resume charge never applies, and child fibers (coroutines, `try`, top-level forms run by `run-context`) take the slow path. |
| P3 | `bender_vm.quantum` and `!auto_suspend` | The turn classifies the INTERRUPT as a quantum yield (`quantum_yield`, re-queue) only under exactly these conditions; an external quiesce must break out of the spawn loop. |
| P4a | spawn queue empty | Re-queue + pop returns F itself; nothing else runs; the root-exit lane stop (needs an empty queue) cannot fire; the poll section never calls the poller (queue non-empty under quanta), so listeners are irrelevant. |
| P4b | `tq_count == 0` | `bender_expire_timeouts`, the poll section's stale-timer drop and `bender_drop_deadlines_for(F)` in the resume are no-ops. |
| P4c | no lane inbox attached | `bender_proc_inbox_drain` at the top of the turn returns at once (otherwise it drains, may collect, and writes `:gc-roots`). |
| P4d | no run-next fiber | The pop takes the not-run-next branch (no slice inheritance, streak reset rule). |
| P4e | fairness tick not due | Either the tick does not reach its period, or it does and less than `BENDER_SCHED_FAIR_NS` passed since the last poll (then the turn only resets the tick). A due fair poll is observable, so it takes the slow path. |
| P5 | `stackn == 1`, `gc_suspend == 0`, `coerce_error == 0` | A fiber's parked registers start at zero and its trampoline `bender_try` raises `stackn` to 1; every nested `run_vm` (`bender_call`) or C `bender_try` raises it further. So the poll is in the fiber's outermost `run_vm` under the trampoline's own try, the trampoline's `bender_restore` + `vmregs_save` stores a fixed point, and the next resume's `vmregs_load` + `bender_try` reproduce today's live registers. (A poll inside `bender_call` would instead swap-suspend through the C chain.) |
| P6 | host `base_stackn < BENDER_RECURSION_GUARD`, `root_fiber == F` | `bender_check_can_resume` would succeed; `root_fiber` was NULL at the resume, so the resume does not `gcroot` F. |
| P7 | F: no `child`, no `FLAG_MASK`/`RESUME_SIGNAL` bits, no pending stack overflow, no `interrupt_requested`, no `ev_callback`, task `ROOT` set, `CANCELED`/`SUSPENDED` clear | The resume prologue (`bender_continue_no_check_inner`, `bender_fiber_did_resume`, `run_vm` entry) takes its plain path (no injected error/yield, no async teardown, no breakpoint or longjmp re-entry), and `bender_schedule_general` really re-queues (not dropped for `CANCELED`, no `active_tasks` insert). |

Anything else that could be pending (a cancel, a wake of another fiber, a
cross-VM post that queued work) makes the spawn queue non-empty (P4a).

## Equivalence, step by step

Today, from the tripping poll to the first instruction after the resume:

1. Poll trips: `NO_USEVAL|NO_SKIP` set, `pc` committed, `run_vm` returns
   INTERRUPT. *Refill*: the flags are cleared again by the resume prologue
   before anything reads them; `pc` is committed by both paths.
2. Trampoline: `bender_restore` (P5: equal registers), `out_payload = nil`,
   `out_signal = INTERRUPT`, `last_value = nil`, `in_value = nil`,
   `suspend_mode = 0`, status INTERRUPT, `vmregs_save` (fixed point), load
   host registers, swap. *Refill* writes the same fields; status ends ALIVE in
   both.
3. `bender_continue_no_check[_inner]` epilogue: `bender_vm.fiber = NULL`,
   `root_fiber = NULL`, no stack retire (not OK), no unroot (P6),
   `last_value = nil`; depth 1 -> no charge (P2).
4. Turn: `quantum_inherit = 0`; `quantum_yield` (P3) skips completion cleanup;
   `SUSPENDED` set + listener refcount +1; `bender_schedule_general`: wakes +1,
   `sched_id + 1`, push; `break`. Poll section: nothing (P4a, P4b). Root
   driver restart or `bender_loop` iteration: nothing observable.
5. Next turn: expire timers / inbox drain / root-exit check: nothing (P4);
   `auto_suspend` clear (P3); fair tick: advance or reset (P4e); pop F; not
   run-next: streak reset if below cap (P4d); `runq_now = 0`,
   `runq_max = max(runq_max, 0)`; `SUSPENDED` cleared + refcount -1;
   `sched_id` matches; `tasks_run + 1`; no inheritance.
6. Resume: `quantum_remaining = BENDER_QUANTUM_BUDGET`; `did_resume`: nothing
   (P4b, P7); `last_value = nil`; overflow / interrupt / child checks pass
   (P7); register exchange reproduces the live registers (P5); `in_value = nil`;
   `resume_ctx`/`resume_fiber` unchanged (host); shared stacks re-prime the
   same trampoline entry.
7. `run_vm` entry: `native_epoch + 1`; no smuggled signal; `vm_restore`; flags
   cleared; `vm_native_attach`; `vm_native`; dispatch `*pc`.

Net: probe `wakes`, `tasks_run` +1, `runq_now = 0`, `sched_id` +1, the tick
and streak updates, the fiber fields of step 2, `quantum_inherit = 0`, a fresh
budget, `native_epoch` +1, then step 7. That is exactly what the refill
applies before jumping to `vm_quantum_exit`. The `SUSPENDED` flag and the
listener refcount return to their prior values; another thread could only have
observed the transient +1 at a racy instant, which is a schedule the original
also permits. No collection or GC flag change happens anywhere on this path.

## Deliberately left on the slow path

- Nested fibers (P2): the INTERRUPT unwinds the child chain and the re-resume
  re-parents the child to the host, changes the nested-charge base and moves a
  GC check (`JOP_RESUME`'s `vm_checkgc_pcnext` vs. the resume prologue), so an
  in-place refill would not be exact. This includes top-level forms of a plain
  `bender file.ben` run, which execute in child fibers of the root task;
  `ev/go` tasks and AOT images whose main code runs directly in the task
  benefit.
- Any pending timer, run-next slot, attached lane inbox, due fair poll, cancel,
  interrupt request or queued task.
- Embedders driving `bender_loop1` or `bender_continue` themselves.

## Native executors

All native expiries leave through `vm_native`'s interrupt branch, which now
calls `vm_qrefill_or_suspend`; on success the re-entry runs `vm_native()`
again at the same `pc`, as the resume would (with full revalidation, since
`native_epoch` moved). Executors may also call the public, versioned
`bender_native_quantum_refill(BENDER_NATIVE_QUANTUM_REFILL_VERSION)`
(`bender-native-poll.h`): it returns 0 (suspend as before) or the fresh budget
after applying the same bookkeeping; the caller then re-executes the polling
instruction including its poll. The general loop strips
(`tools/native-loop-strip.ben`, `emit-expiry`) and the scalar strips (`tools/native-scalar-strip.ben`) call it at their final
latch poll (frame published) and, on success, re-execute the latch jump as
the resumed executor would (entry/tick/edge telemetry and its poll), so an
uncontested strip keeps running without leaving native code (AI-authored
follow-up; see `docs/internals/typed-arrays.md`). Other executors are
unchanged.

## Observability

`(proc/lanes-stats)` lanes carry `:quantum-refills`, the number of expiries
applied in place on that lane (always 0 with `BENDER_QUANTUM_REFILL=0`).
