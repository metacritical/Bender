/* AI-authored: automatic, contention-armed quantum preemption (see
 * quantum_auto.h and docs/internals/quantum-automatic.md).
 *
 * State (BenderVM, state.h):
 *   quantum            unchanged meaning: quanta enabled (ev/timeslice,
 *                      BENDER_TIMESLICE). Polls count only while it is set.
 *   quantum_dormant    set by an owned turn that proved the VM uncontested;
 *                      resumes then grant BENDER_QUANTUM_DORMANT_BUDGET.
 *   quantum_posts      events posted to this VM and not yet handled.
 *   quantum_io         active async I/O listeners.
 *   auto_suspend       carries BENDER_AUTO_SUSPEND_ARM, the arm request.
 *
 * Dormant -> armed: a same-thread source while a fiber runs, or any post,
 * sets the arm bit; the next poll trips (it reads auto_suspend first),
 * bender_quantum_auto_trip() clears the bit, grants a fresh
 * BENDER_QUANTUM_BUDGET and execution continues in place. Same-thread
 * sources with no fiber running simply clear the flag (nothing polls until
 * the next resume, which re-decides anyway).
 *
 * Armed -> dormant: only at an owned turn, right before a resume.
 *
 * Same-thread conditions (spawn queue, timers, I/O listeners) are checked
 * first and need no ordering; only when they say uncontested does the turn
 * do the dormant store and the cross-thread loads below.
 *
 * Posting threads read quantum_dormant to skip the bit when the target is
 * already armed. The turn publishes dormant=1 BEFORE clearing the bit and
 * sampling quantum_posts; a poster increments quantum_posts BEFORE reading
 * quantum_dormant (all sequentially consistent), so either the turn sees
 * the post and stays armed, or the poster sees dormant=1 and sets the bit
 * after the turn cleared it. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "state.h"
#include "quantum_auto.h"
#endif
#ifdef BENDER_USE_STDATOMIC
#include <stdatomic.h>
#endif
#ifdef _MSC_VER
#include <intrin.h>
#endif

static BenderAtomicInt qa_fetch_or(volatile BenderAtomicInt *x, BenderAtomicInt v) {
#ifdef _MSC_VER
    return _InterlockedOr(x, v);
#elif defined(BENDER_USE_STDATOMIC)
    return atomic_fetch_or_explicit(x, v, memory_order_seq_cst);
#elif defined(BENDER_PLAN9)
    BenderAtomicInt old = *x; *x = old | v; return old; /* dormancy is off */
#else
    return __atomic_fetch_or(x, v, __ATOMIC_SEQ_CST);
#endif
}

static BenderAtomicInt qa_fetch_and(volatile BenderAtomicInt *x, BenderAtomicInt v) {
#ifdef _MSC_VER
    return _InterlockedAnd(x, v);
#elif defined(BENDER_USE_STDATOMIC)
    return atomic_fetch_and_explicit(x, v, memory_order_seq_cst);
#elif defined(BENDER_PLAN9)
    BenderAtomicInt old = *x; *x = old & v; return old; /* dormancy is off */
#else
    return __atomic_fetch_and(x, v, __ATOMIC_SEQ_CST);
#endif
}

static void qa_add(volatile BenderAtomicInt *x, BenderAtomicInt v) {
#ifdef _MSC_VER
    (void) _InterlockedExchangeAdd(x, v);
#elif defined(BENDER_USE_STDATOMIC)
    (void) atomic_fetch_add_explicit(x, v, memory_order_seq_cst);
#elif defined(BENDER_PLAN9)
    (void) aincl((void *)x, v);
#else
    (void) __atomic_add_fetch(x, v, __ATOMIC_SEQ_CST);
#endif
}

static BenderAtomicInt qa_load(volatile BenderAtomicInt *x) {
#ifdef _MSC_VER
    return _InterlockedOr(x, 0);
#elif defined(BENDER_USE_STDATOMIC)
    return atomic_load_explicit(x, memory_order_seq_cst);
#elif defined(BENDER_PLAN9)
    return agetl((void *)x);
#else
    return __atomic_load_n(x, __ATOMIC_SEQ_CST);
#endif
}

static void qa_store(volatile BenderAtomicInt *x, BenderAtomicInt v) {
#ifdef _MSC_VER
    (void) _InterlockedExchange(x, v);
#elif defined(BENDER_USE_STDATOMIC)
    atomic_store_explicit(x, v, memory_order_seq_cst);
#elif defined(BENDER_PLAN9)
    *x = v;
#else
    __atomic_store_n(x, v, __ATOMIC_SEQ_CST);
#endif
}

int bender_quantum_auto_trip(void) {
#if BENDER_QUANTUM_AUTO
    if (!(bender_atomic_load_relaxed(&bender_vm.auto_suspend) & BENDER_AUTO_SUSPEND_ARM)) return 0;
    BenderAtomicInt old = qa_fetch_and(&bender_vm.auto_suspend, ~BENDER_AUTO_SUSPEND_ARM);
    if (bender_vm.quantum_dormant) {
        qa_store(&bender_vm.quantum_dormant, 0);
        /* Fresh slice, counted from the moment contention became visible. */
        bender_vm.quantum_remaining = BENDER_QUANTUM_BUDGET;
        bender_lane_probe_self()->quantum_arms += 1;
    }
    return 0 == (old & ~BENDER_AUTO_SUSPEND_ARM);
#else
    return 0;
#endif
}

#ifdef BENDER_EV

int bender_proc_inbox_pending(void);
int32_t bender_ev_runq_count(void);

/* Same-thread sources: only this thread changes them, so no ordering
 * against posting threads is needed. */
static int qa_local_contended(void) {
    if (bender_vm.spawn.head != bender_vm.spawn.tail) return 1;   /* runnable / run-next */
    if (0 != bender_vm.tq_count) return 1;                         /* timers, deadlines */
    if (bender_vm.quantum_io > 0) return 1;                        /* I/O listeners */
    return 0;
}

/* Cross-thread sources (posts, signals, lane inbox). Must run after the
 * dormant=1 store. */
static int qa_remote_contended(void) {
    if (qa_load(&bender_vm.quantum_posts) > 0) return 1;
    if (bender_proc_inbox_pending()) return 1;
    return 0;
}

void bender_quantum_auto_turn(int owned) {
#if BENDER_QUANTUM_AUTO
    int dormant = owned && bender_vm.quantum;
    /* Cheap same-thread checks first; the seq-cst dormant store and the
     * posts/inbox loads (the Dekker part) only when those say uncontested. */
    if (dormant && qa_local_contended()) dormant = 0;
    if (dormant) qa_store(&bender_vm.quantum_dormant, 1);
    if (bender_atomic_load_relaxed(&bender_vm.auto_suspend) & BENDER_AUTO_SUSPEND_ARM)
        (void) qa_fetch_and(&bender_vm.auto_suspend, ~BENDER_AUTO_SUSPEND_ARM);
    if (dormant && qa_remote_contended()) dormant = 0;
    if (dormant) {
        bender_lane_probe_self()->quantum_dormant += 1;
    } else if (bender_vm.quantum_dormant) {
        qa_store(&bender_vm.quantum_dormant, 0);
    }
#else
    (void) owned;
#endif
}

void bender_quantum_auto_loop_exit(void) {
    if (bender_vm.quantum_dormant) qa_store(&bender_vm.quantum_dormant, 0);
}

void bender_quantum_auto_note(void) {
    if (!bender_vm.quantum_dormant) return;
    if (NULL != bender_vm.fiber) {
        (void) qa_fetch_or(&bender_vm.auto_suspend, BENDER_AUTO_SUSPEND_ARM);
    } else {
        qa_store(&bender_vm.quantum_dormant, 0);
    }
}

void bender_quantum_auto_io(int delta) {
    bender_vm.quantum_io += delta;
    if (delta > 0) bender_quantum_auto_note();
}

void bender_quantum_auto_post(BenderVM *vm) {
    qa_add(&vm->quantum_posts, 1);
#if BENDER_QUANTUM_AUTO
    if (qa_load(&vm->quantum_dormant))
        (void) qa_fetch_or(&vm->auto_suspend, BENDER_AUTO_SUSPEND_ARM);
#endif
}

void bender_quantum_auto_post_done(void) {
    qa_add(&bender_vm.quantum_posts, -1);
}

void bender_quantum_auto_post_abort(BenderVM *vm) {
    qa_add(&vm->quantum_posts, -1);
}

int bender_quantum_auto_sample_posts(void) {
#if BENDER_QUANTUM_AUTO
    return qa_load(&bender_vm.quantum_posts) > 0 && 1 == bender_ev_runq_count();
#else
    return 0;
#endif
}

#endif /* BENDER_EV */
