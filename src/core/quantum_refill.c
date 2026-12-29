/* AI-authored: uncontested quantum refill (see quantum_refill.h and
 * docs/internals/quantum-uncontested-refill.md for the full argument).
 *
 * Today, when a task's quantum expires at a poll, the fiber unwinds to its
 * trampoline (INTERRUPT), the event-loop turn re-queues it at the tail,
 * finishes the turn, and the next turn pops it and resumes it with a fresh
 * budget; run_vm's resume prologue then re-executes the polling instruction.
 * When the task is the only runnable work and nothing else is pending, that
 * round trip changes nothing observable except bookkeeping. This module
 * decides, at the expiring poll, whether that is provably the case, and if so
 * applies exactly that bookkeeping in place. The caller (run_vm) then
 * re-enters through a copy of the resume prologue (epoch bump done here,
 * attach probe, native entry, dispatch at the committed pc), so the
 * instruction and its poll are re-executed exactly as after a real resume.
 *
 * Predicate (every condition is required; any failure = today's path):
 *  P1  refill enabled (BENDER_QUANTUM_REFILL unset or not "0", read once;
 *      an internal test hook, not a user switch).
 *  P2  fiber == bender_qrefill_armed == bender_vm.fiber: the running fiber is
 *      the task the current turn of an owned loop (bender_loop / root driver,
 *      never a bare bender_loop1 or a direct bender_continue from C) resumed
 *      at top level. A fiber cannot be resumed while alive, so this also
 *      pins resume depth 1 (no nested-resume charging applies).
 *  P3  quanta on and auto_suspend clear: the turn classifies the INTERRUPT as
 *      a quantum yield (re-queue), not an external quiesce.
 *  P4  spawn queue empty, no timers (tq_count == 0), no attached lane inbox,
 *      no run-next fiber, fairness tick not due: the re-queue/pop pair finds
 *      F alone; expire_timeouts, inbox drains, timer drops, fair polls and
 *      root-exit lane stops are all no-ops; the poll section never polls
 *      (spawn non-empty under quanta) so listeners are irrelevant.
 *  P5  stackn == 1, gc_suspend == 0, coerce_error == 0: the poll runs in the
 *      fiber's outermost run_vm under the trampoline's own try, so the
 *      trampoline's restore + the next resume's try reproduce the current
 *      registers exactly (no nested bender_call swap-suspend semantics).
 *  P6  host stackn below the recursion guard and root_fiber == F: the resume
 *      would pass bender_check_can_resume and would not gcroot F.
 *  P7  F has no child, no FLAG_MASK / RESUME_SIGNAL bits, no pending stack
 *      overflow, no interrupt request, no async op (ev_callback), task ROOT
 *      flag set and CANCELED / SUSPENDED clear: the resume prologue
 *      (bender_continue_no_check_inner, bender_fiber_did_resume, run_vm entry)
 *      takes its plain path and the re-queue is not dropped.
 *
 * Bookkeeping (net effect of park + re-queue + turn + pop + resume):
 *  probe wakes += 1 and tasks_run += 1, runq_now = 0 (runq_max unchanged),
 *  F->sched_id += 1, fairness tick / run-next streak as the pop would do
 *  (ev.c hook), F's last_value / in_value / out_payload = nil, out_signal =
 *  INTERRUPT, suspend_mode = 0, quantum_inherit = 0, quantum_remaining =
 *  BENDER_QUANTUM_BUDGET, native_epoch += 1 (run_vm entry). The SUSPENDED
 *  flag and the listener refcount are set then cleared by the round trip:
 *  net zero. Status goes INTERRUPT -> ALIVE: net ALIVE. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "state.h"
#include "fiber.h"
#include "quantum_refill.h"
#include "quantum_auto.h"
#endif
#include <bender-native-poll.h>
#include <stdlib.h>
#include <string.h>

#ifdef BENDER_EV

BENDER_THREAD_LOCAL BenderFiber *bender_qrefill_armed = NULL;

/* -1 = unread; 0 = off (today's behaviour exactly); 1 = on. */
static volatile int bender_qrefill_flag = -1;

static int bender_qrefill_on(void) {
    int v = bender_qrefill_flag;
    if (v < 0) {
        const char *e = getenv("BENDER_QUANTUM_REFILL");
        v = (NULL != e && 0 == strcmp(e, "0")) ? 0 : 1;
        bender_qrefill_flag = v;
    }
    return v;
}

static int qrefill_check_apply(BenderFiber *fiber);

/* A declined refill always ends in a park (INTERRUPT), so the arming has done
 * its job: disarm here too, not only after the resume returns, so a host panic
 * between arming and the turn's own clear cannot leave a stale arming behind
 * (review hardening 2). */
static int qrefill_vm(BenderFiber *fiber, int native_request);

int bender_quantum_refill_vm(BenderFiber *fiber) {
    return qrefill_vm(fiber, 0);
}

/* native_request: called from bender_native_quantum_refill, whose declined
 * expiry comes back through run_vm's exit and is counted there; count only a
 * granted one here, so every expiry is counted once. */
static int qrefill_vm(BenderFiber *fiber, int native_request) {
    /* AI-authored automatic quantum: an arm request (contention arose while
     * this VM was dormant) trips the poll without an expiry; it is consumed
     * here and execution continues in place, armed. */
    if (bender_quantum_auto_trip() &&
            (!bender_vm.quantum || bender_vm.quantum_remaining > 0)) return 1;
    int expiry = bender_vm.quantum && !bender_vm_quiesce_pending();
    int ok = qrefill_check_apply(fiber);
    if (expiry && (ok || !native_request)) bender_lane_probe_self()->quantum_expiries += 1;
    if (!ok && NULL != fiber && fiber == bender_qrefill_armed) bender_qrefill_armed = NULL;
    return ok;
}

static int qrefill_check_apply(BenderFiber *fiber) {
    /* P2 first: an unarmed resume costs one compare. */
    if (NULL == fiber || fiber != bender_qrefill_armed || fiber != bender_vm.fiber) return 0;
    if (!bender_qrefill_on()) return 0;                                   /* P1 */
    if (!bender_vm.quantum) return 0;                                     /* P3 */
    if (bender_atomic_load_relaxed(&bender_vm.auto_suspend)) return 0;   /* incl. arm bit */
    if (bender_vm.spawn.head != bender_vm.spawn.tail) return 0;          /* P4 */
    if (0 != bender_vm.tq_count) return 0;
    /* A pending post must reach the turn, which samples it at this quantum
     * yield (quantum_auto.c bender_quantum_auto_sample_posts). */
    if (0 != bender_atomic_load_relaxed(&bender_vm.quantum_posts)) return 0;
    if (bender_vm.stackn != 1 || bender_vm.gc_suspend != 0 ||
            bender_vm.coerce_error != 0) return 0;                        /* P5 */
    if (bender_vm.base_stackn >= BENDER_RECURSION_GUARD) return 0;       /* P6 */
    if (bender_vm.root_fiber != fiber) return 0;
    if (NULL != fiber->child) return 0;                                   /* P7 */
    if (fiber->flags & (BENDER_FIBER_FLAG_MASK | BENDER_FIBER_RESUME_SIGNAL)) return 0;
    if (fiber->stack_overflowed || fiber->interrupt_requested) return 0;
    if (NULL != fiber->ev_callback) return 0;
    if ((fiber->gc.flags & (BENDER_FIBER_EV_GCFLAG_ROOT |
                            BENDER_FIBER_EV_GCFLAG_CANCELED |
                            BENDER_FIBER_EV_GCFLAG_SUSPENDED)) != BENDER_FIBER_EV_GCFLAG_ROOT)
        return 0;
    if (bender_proc_inbox_attached()) return 0;                           /* P4 */
    /* Last: run-next / fairness tick. Mutates the tick and the streak only
     * when it returns 1, i.e. only on the refill path. */
    if (!bender_ev_qrefill_sched_step()) return 0;

    BenderLaneProbe *pr = bender_lane_probe_self();
    /* Re-queue (bender_schedule_general): one wake, a new schedule id. */
    pr->wakes += 1;
    fiber->sched_id++;
    /* Pop of the only task: depth left behind is 0; runq_max >= 0 already. */
    pr->runq_now = 0.0;
    if (pr->runq_max < 0.0) pr->runq_max = 0.0;
    pr->tasks_run += 1;
    pr->quantum_refills += 1;
    /* Trampoline publish + resume: the values a parked-and-resumed fiber
     * holds once run_vm is re-entered. */
    fiber->out_payload = bender_wrap_nil();
    fiber->out_signal = BENDER_SIGNAL_INTERRUPT;
    fiber->suspend_mode = 0;
    fiber->in_value = bender_wrap_nil();
    fiber->last_value = bender_wrap_nil();
    bender_vm.quantum_inherit = 0;
    bender_vm.quantum_remaining = bender_quantum_fresh_budget();
#ifdef BENDER_NATIVE_EXECUTORS
    /* run_vm entry: invalidate cached native verdicts, as every resume does. */
    bender_vm.native_epoch++;
#endif
    return 1;
}

#endif /* BENDER_EV */

/* Public, versioned request for native executors (bender-native-poll.h). */
int32_t bender_native_quantum_refill(uint32_t version) {
    if (BENDER_NATIVE_QUANTUM_REFILL_VERSION != version) return 0;
#if defined(BENDER_EV) && !defined(BENDER_NO_INTERPRETER_INTERRUPT)
    /* AI-authored automatic quantum: the poll tripped on an arm request
     * alone; continue in place with the (now armed) remaining budget. */
    if (bender_quantum_auto_trip()) {
        if (!bender_vm.quantum) return (int32_t) BENDER_QUANTUM_BUDGET;
        if (bender_vm.quantum_remaining > 0) return bender_vm.quantum_remaining;
    }
    /* Only at an actual expiry (review hardening 1): the executor has synced
     * its count to the poll view's `remaining`, which is then <= 0. */
    if (bender_vm.quantum_remaining > 0) return 0;
    return qrefill_vm(bender_vm.fiber, 1) ? bender_vm.quantum_remaining : 0;
#else
    return 0;
#endif
}
