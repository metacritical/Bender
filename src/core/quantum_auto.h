/* AI-authored: automatic, contention-armed quantum preemption. While the
 * owned event loop has proved the VM uncontested (the resumed task is the
 * only runnable work and nothing else is pending), the quantum is DORMANT:
 * resumes grant BENDER_QUANTUM_DORMANT_BUDGET, so no expiry (and no expiry
 * work) happens. Contention arms it with a fresh BENDER_QUANTUM_BUDGET:
 * same-thread sources through bender_quantum_auto_note(), cross-thread and
 * signal-handler posts through bender_quantum_auto_post(), both by setting
 * BENDER_AUTO_SUSPEND_ARM in auto_suspend, which every poll already reads.
 * Rules and the equivalence argument: docs/internals/quantum-automatic.md. */
#ifndef BENDER_QUANTUM_AUTO_H
#define BENDER_QUANTUM_AUTO_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#endif

/* Budget granted to a dormant resume: large enough that expiry never
 * happens in practice (about 1e9 polls), small enough that every executor's
 * int32 / double arithmetic on the count stays exact. Should it ever run
 * out, the ordinary expiry path runs (refill or park), and the next turn
 * re-decides. */
#define BENDER_QUANTUM_DORMANT_BUDGET ((int32_t) 0x3FFFFFFF)

/* Dormancy is compiled in only where the event loop, interpreter
 * interrupts and lock-free fetch-or exist, and not in the tiny-budget
 * stress builds (BENDER_QUANTUM_BUDGET 1 or 2), which exist to force an
 * expiry at nearly every poll and so keep today's always-armed quantum. */
#if defined(BENDER_EV) && !defined(BENDER_NO_INTERPRETER_INTERRUPT) && \
    !defined(BENDER_PLAN9) && (BENDER_QUANTUM_BUDGET >= 16)
#define BENDER_QUANTUM_AUTO 1
#else
#define BENDER_QUANTUM_AUTO 0
#endif

/* Budget for a resume that starts now: dormant or fresh. */
#define bender_quantum_fresh_budget() \
    (bender_vm.quantum_dormant ? BENDER_QUANTUM_DORMANT_BUDGET : (int32_t) BENDER_QUANTUM_BUDGET)

#ifdef BENDER_EV
/* Event-loop turn, immediately before resuming a popped task: decide
 * dormant (owned turn, quanta on, uncontested) or armed. */
void bender_quantum_auto_turn(int owned);
/* An owned loop (bender_loop, root driver) returns: leave the VM armed, so
 * code resumed directly from C afterwards keeps today's quantum. */
void bender_quantum_auto_loop_exit(void);
/* Same-thread contention source (a task scheduled, a timer added, an I/O
 * listener started). */
void bender_quantum_auto_note(void);
/* Async I/O listener started (+1) or ended (-1). */
void bender_quantum_auto_io(int delta);
/* An event is being posted to `vm` (any thread, also signal handlers:
 * lock-free atomics only). Paired with bender_quantum_auto_post_done() on
 * the owning thread when the event is handled. */
void bender_quantum_auto_post(BenderVM *vm);
void bender_quantum_auto_post_done(void);
/* The posted event could not be delivered: undo its count (any thread). */
void bender_quantum_auto_post_abort(BenderVM *vm);
/* Quantum-yield poll section: 1 when a posted event is pending and the
 * yielding task is the only runnable one, so the turn should sample I/O
 * with a zero deadline instead of skipping the poller. */
int bender_quantum_auto_sample_posts(void);
#endif

/* A poll tripped (run_vm's shared quantum exit, native refill request).
 * Consumes a pending arm request (arming a dormant quantum with a fresh
 * budget). Returns 1 when that request was the only reason for the trip,
 * i.e. execution must simply continue; 0 otherwise. */
int bender_quantum_auto_trip(void);

#endif
