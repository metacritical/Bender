# Automatic (contention-armed) quantum

*AI-authored design note for an agent-implemented change; the user set the
goal (preemption must be automatic, with no new flags) and the verification
requirements.* Code: `src/core/quantum_auto.c`, `src/core/quantum_auto.h`;
hooks in `src/core/ev.c`, `src/core/ev_turn_body.inc`,
`src/core/ev_root_driver.inc`, `src/core/vm.c`, `src/core/quantum_refill.c`.
Tests: `test/suite-quantum-auto.ben` (workload
`test/fixtures/quantum-auto.ben`).

## Problem

With quanta on (the default), every task resume grants
`BENDER_QUANTUM_BUDGET` (200) polls. A compute task with nothing else to do
still hit the expiry path every 200 polls: in the interpreter a trip to
`vm_quantum_exit` plus the uncontested-refill predicate
(`quantum-uncontested-refill.md`), in a native loop strip an exit from the
chunk loop and a `bender_native_quantum_refill` call. Typed-array axpy over
1e6 doubles took 0.37 to 0.41 ms instead of 0.25 ms with `BENDER_TIMESLICE=0`.
The slices protect nobody when nothing else can run.

## State

| Field (BenderVM) | Meaning |
|---|---|
| `quantum` | Unchanged: quanta enabled (`ev/timeslice`, `BENDER_TIMESLICE`). |
| `quantum_dormant` | Set only by an owned event-loop turn that found the VM uncontested. While it is set, a resume grants `BENDER_QUANTUM_DORMANT_BUDGET` (2^30 - 1 polls) instead of 200, so no expiry happens in practice. Written by the VM's own thread; read atomically by posting threads. |
| `quantum_posts` | Events posted to this VM (self-pipe, P2 event queue, IOCP, threaded-call completions) and not yet handled. |
| `quantum_io` | Active async I/O listeners (`bender_async_start_fiber` / `bender_async_end`). |
| `auto_suspend` bit `BENDER_AUTO_SUSPEND_ARM` | Arm request. Every poll (interpreter `vm_poll_at`, the native poll view, recursive executors) already reads `auto_suspend` first, so the request is seen at the next poll. Code that asks whether an external quiesce is pending uses `bender_vm_quiesce_pending()`, which masks the bit. |

The count itself is untouched: polls still decrement `quantum_remaining` when
`quantum` is set. Dormancy is only a budget that cannot run out.

## Disarming (armed -> dormant)

Only in `bender_quantum_auto_turn`, called by the turn immediately before it
resumes a popped task, and only when all hold:

1. the turn is owned (`bender_loop` or the root turn driver; a bare
   `bender_loop1` from an embedder, and any direct `bender_continue` from C,
   keep the old always-armed behaviour);
2. `quantum` is set;
3. the run queue is empty after the pop (no other runnable task, no run-next);
4. no timer or deadline is pending (`tq_count == 0`);
5. no async I/O listener is active (`quantum_io == 0`);
6. no posted event is pending (`quantum_posts == 0`);
7. no attached lane inbox has undrained work (`bender_proc_inbox_pending`).

The turn publishes `quantum_dormant = 1` first, then clears a stale arm bit,
then evaluates 3 to 7, and clears the flag again if any fails. When an owned
loop returns (`bender_loop`, root driver), the flag is cleared, so code
resumed directly from C afterwards runs armed as before.

Fibers parked on local channels, `proc/recv`, or `ev/thread` waits are not
contention by themselves: only a same-thread action (which arms, below) or a
post (which arms, below) can wake them.

## Arming (dormant -> armed)

| Source | Hook | Mechanism |
|---|---|---|
| A task scheduled: `ev/go`, `ev/spawn`, channel give/take waking another fiber, `ev/cancel`, `proc/spawn-local`, `proc/send` waking a local receiver, run-next handoffs, signal handler fibers | `bender_schedule_general` -> `bender_quantum_auto_note` | arm bit if a fiber is running, else clear the flag |
| A timer: `ev/sleep`, deadlines, timeouts | `add_timeout` -> `bender_quantum_auto_note` | same |
| An I/O listener | `bender_async_start_fiber` -> `bender_quantum_auto_io(1)` | count + same |
| Cross-thread or signal-handler post: thread channels, `ev/thread` completions, lane and proc inbox messages and spawns, pool completions, `os/sigaction` handlers, deadline threads, `bender_loop1_interrupt` | `bender_ev_post_event`, `bender_ev_post_internal`, `bender_thread_body` (threaded calls) -> `bender_quantum_auto_post(vm)` | `quantum_posts += 1`; if the target is dormant, fetch-or the arm bit into the target's `auto_suspend`. Lock-free, signal-safe. |

At the next poll the trip reaches `bender_quantum_auto_trip` (through
`run_vm`'s shared `vm_quantum_exit`, or `bender_native_quantum_refill` from a
loop strip, or the native executor's interrupt exit, which also reaches
`vm_quantum_exit`). It clears the bit, and, if the VM was dormant, clears the
flag and sets `quantum_remaining = BENDER_QUANTUM_BUDGET`: **the slice is
counted from the moment contention became visible**, not from the task's
resume. If no external quiesce is pending, execution continues in place: the
interpreter re-enters exactly as the refill does (`vm_restore`,
`vm_native_attach`, dispatch of the unexecuted instruction including its
poll); a strip re-executes its latch poll. Nothing is suspended, so an arm
request is never observable as an interrupt. An already-armed VM ignores
further requests (no budget refresh), so a stream of posts cannot extend a
slice.

Race with a poster: the poster increments `quantum_posts` before reading
`quantum_dormant`; the turn writes `quantum_dormant = 1` before clearing the
bit and reading `quantum_posts` (all sequentially consistent). Either the turn
sees the post and stays armed, or the poster sees the flag and sets the bit
after the turn cleared it.

Nested resumes: while dormant, every resume (including a child fiber's)
grants the dormant budget. If a child arms the quantum, the nested-resume
charge does not restore the parent's dormant-sized budget
(`bender_continue_no_check`), so the arming survives the child's return.

## Serving posts within one budget

A post that arms a dormant hog must be served promptly. Today's turn skips
the poller after a quantum yield whenever runnable tasks are queued, and the
uncontested refill ignored pending posts; both relied on the fairness tick
(every 61 pops and at least 1 ms). Two narrow changes: the refill declines
while `quantum_posts > 0`, and when the yielding task is the only runnable
one and a post is pending, the turn samples I/O with a zero deadline and
drains the lane inboxes (`bender_quantum_auto_sample_posts`), exactly what a
fairness tick does. Multi-task contention keeps the fairness-tick cadence.

## What programs can observe

Only preemption points and interleavings change:

- An uncontested task is never preempted. Preemption only reorders runnable
  tasks; with no other runnable task, a park/turn/resume round trip changes
  nothing a program can see (the uncontested refill already did it in place).
- Fairness guarantee: once another task is runnable, or a timer, an I/O
  listener, an inbox item or a post is pending, the running task yields
  within one budget (200 polls) plus one native reservation chunk of the
  moment the contention appeared. While dormant, native strips reserve whole
  chunks of polls without reading `auto_suspend`: up to 4096 crossings for
  vector kernels (`tools/native-loop-strip-vector.ben`), 128 for loop and
  scalar strips, and up to 4096 resident ops in `tvec-resident`. The arm
  request is therefore seen at the next chunk boundary; in real time that is
  microseconds to a few tens of microseconds. The same bound applies to
  external interrupts (`bender_interpreter_interrupt`, the sigaction
  interrupt mode, `bender_loop1_interrupt`), which are noticed at the same
  poll boundaries. A timer added while a hog runs arms immediately; a timer
  already pending keeps the VM armed, so expired timers fire within a
  budget; posts are sampled at the yield; I/O readiness is sampled by the
  fairness tick, as before. A slice now starts at arming, not at resume, so
  the first slice after contention appears can be longer than a budget (by
  at most the polls run dormant before it). It can also be shorter than 200:
  in a `:calls` strip a callee that trips mid-chunk is granted a fresh 200,
  and the strip then subtracts the crossings it had reserved, so the first
  armed slice may be shorter. Only the bound above is guaranteed.
- Results are unchanged: preemption was already transparent
  (`RESUME_NO_USEVAL | NO_SKIP`), and the arm path suspends nothing.
- Lane counters (`(proc/lanes-stats)`): `:quantum-refills` no longer counts
  sole tasks (they do not expire); new `:quantum-dormant` (dormant resumes),
  `:quantum-arms` (dormant -> armed during a run), `:quantum-expiries`
  (budget expiries that reached the expiry path).

## Flags

- No new flag. `BENDER_TIMESLICE=0` and `(ev/timeslice false)` still turn
  quanta off (compatibility override); turning them on starts armed.
- `BENDER_QUANTUM_REFILL` is no longer a user switch: dormancy removes the
  case it was for (sole tasks), and it stays only as an undocumented internal
  test hook for the refill differential suites (an armed but uncontested task
  still refills, e.g. beside a pending I/O listener).
- Build-time: dormancy is compiled in when the event loop and interpreter
  interrupts exist and `BENDER_QUANTUM_BUDGET >= 16`. The tiny-budget stress
  builds (`-DBENDER_QUANTUM_BUDGET=1` or `2`) keep the old always-armed
  quantum so they still force an expiry at nearly every poll; Plan 9 builds
  keep it too (no fetch-or).

## Tests

`test/suite-quantum-auto.ben` runs `test/fixtures/quantum-auto.ben` in the
interpreter, in the interpreter with the refill hook off, and as an AOT
`--native` image (typed-array loop strips with vector kernels, the
recursive `fib` executor). All three print identical lines and every
`fact` is true: sole tasks and top-level code run dormant with zero expiries;
a hog beside an `ev/go` peer interleaves; a timer, a thread-channel delivery
from `ev/thread` and a proc-lane message each stop a hog within the deadline;
`ev/cancel` and `ev/interrupt` reach a dormant hog through a cross-thread
wake; arming from inside a coroutine interleaves a peer; dormancy returns
once contention ends. `test/suite-quantum-refill.ben` and
`test/suite-native-typed-arrays.ben` keep exercising the in-place refill with
a pending pipe read beside a single compute task.

## Measurements (2026-12-05, Apple Silicon, AI-run)

AOT `--native` images, `BENDER_NO_PROFILE=1`, five alternating blocks with a
400 ms busy spin before each run, medians. Typed arrays (1e6 f64, GEMM
i-k-j, same harness for both builds):

| Kernel | this change, default | this change, `BENDER_TIMESLICE=0` | master, default | master, `BENDER_TIMESLICE=0` |
|---|---|---|---|---|
| axpy | 0.259 ms | 0.254 ms | 0.373 ms | 0.257 ms |
| dot | 0.862 ms | 0.861 ms | 0.931 ms | 0.861 ms |
| GEMM n=1000 | 11.27 GFLOP/s | 11.25 | 5.79 | 11.17 |

JuliaLang `perf.ben` image (OpenBLAS, one thread), ms, this change / master:
fibonacci 0.031 / 0.051, parse_integers 0.088 / 0.090, mandelbrot 0.074 /
0.080, quicksort 1.113 / 1.198, pi_sum 4.308 / 4.360, matrix_statistics
158.6 / 184.1, matrix_multiply 61.7 / 65.6, print_to_file 11.33 / 11.34.
Check lines and printed bytes are identical.
