/* AI-authored: uncontested quantum refill. When a scheduler-owned task's
 * quantum expires and the scheduler's next actions would provably be
 * "re-queue it, run a turn that does nothing observable, pop and resume it
 * with a fresh budget", the expiring poll applies exactly that bookkeeping in
 * place and keeps executing. The predicate, the bookkeeping and the
 * equivalence argument live in quantum_refill.c and
 * docs/internals/quantum-uncontested-refill.md. */
#ifndef BENDER_QUANTUM_REFILL_H
#define BENDER_QUANTUM_REFILL_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

#ifdef BENDER_EV
/* The task fiber the event-loop turn is resuming right now from a loop it
 * owns (bender_loop, the root turn driver), or NULL. Set immediately before
 * that turn's bender_continue_signal and cleared immediately after it. */
extern BENDER_THREAD_LOCAL BenderFiber *bender_qrefill_armed;

/* Called by run_vm when a quantum poll trips (interpreter poll sites and the
 * native-executor interrupt exit). Returns 1 after applying the park/turn/
 * resume bookkeeping (the caller then re-enters exactly as run_vm's resume
 * prologue does, re-executing the instruction at the committed pc), or 0 when
 * the caller must suspend with BENDER_SIGNAL_INTERRUPT as before. */
int bender_quantum_refill_vm(BenderFiber *fiber);

/* ev.c hook: the scheduler-static part of the predicate and bookkeeping
 * (run-next slot, fairness tick, run-next streak). Returns 0 without mutating
 * anything when the slow path is required. */
int bender_ev_qrefill_sched_step(void);

/* proc.c hook: 1 when a lane control inbox is attached to this VM, in which
 * case every turn drains it (and may collect) -- the slow path. */
int bender_proc_inbox_attached(void);

#define BENDER_QREFILL_TRY(F) bender_quantum_refill_vm(F)
#else
#define BENDER_QREFILL_TRY(F) 0
#endif

#endif
