/* AI-authored (Phase 3b, src/core/native_helper.c): statically resolved
 * helper calls from native executors (tools/native-helper.ben).
 *
 * The identity proof is bender_native_inline_ok's, except that closures are
 * allowed (helper bodies read the live closure's upvalues) and a callee that
 * never reached a VM attach point is attached lazily.
 * bender_native_helper_prove returns 1 after the full proof (live callee,
 * fiber, profiler) and fills `gate` with the poll view and the
 * code-mutation epoch (+1, as native_inline_epoch) the proof holds for; 0
 * refuses and touches nothing but `gate`. Within one executor invocation no
 * Bender code runs, so a proven definition stays proven and the gate stays
 * valid: the executor caches both in C locals. bender_native_helper_budget
 * is the number of polls a body may charge without any of them tripping
 * (0: refuse) -- exactly the largest n with bender_native_poll_room(n);
 * bender_native_helper_consume charges them after a successful body. */
#ifndef BENDER_NATIVE_HELPER_H_defined
#define BENDER_NATIVE_HELPER_H_defined
#include <bender.h>
#include <bender-native-poll.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    BenderNativePollView view;
    uint64_t epoch1;
} BenderNativeHelperGate;
BENDER_API int bender_native_helper_prove(BenderFiber *fiber, Bender callee,
        const BenderNativeCode *code, int32_t argc, BenderNativeHelperGate *gate);
BENDER_API int bender_native_helper_nested_ok(Bender callee, const BenderNativeCode *code,
        int32_t argc);
/* Borrow numeric cells for one nonallocating zero-argument call. No VM
 * reentry, safepoint or callback until the borrow ends; never cache it.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDER_API Bender *bender_native_state_call(BenderFiber *f, Bender callee,
        const BenderNativeCode *code, int32_t last_slot, uintptr_t sp);
/* Final poll and accounting. On success the generated store is mandatory. */
BENDER_API int bender_native_state_commit(void);
/* Two fixed frames, one captured store. The generated suffix may read
 * disjoint indexed data but must roll back FP status on any refusal.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDER_API Bender *bender_native_state_chain(BenderFiber *f, Bender outer,
        const BenderNativeCode *parent, int32_t binding,
        const BenderNativeCode *leaf, int32_t last_slot, uintptr_t sp);
BENDER_API int bender_native_state_chain_commit(int32_t ticks, unsigned pairs);
/* AI-authored (Phase 3h step 5, src/core/native_strip_call.c): the entry
 * gate of loop strips with inlined call sites: 1 when the fiber state the
 * inlined calls' JOP_CALL would consult lets them run in place. */
BENDER_API int bender_native_strip_call_ok(BenderFiber *f, int32_t headroom, int fns);
/* Recheck observers and stack limits before borrowing integer arrays for
 * a bounded sequence of calls. AI-authored by OpenAI GPT-6.3 Astra. */
BENDER_API int bender_native_retained_room(BenderFiber *f, int32_t slots);
BENDER_API void bender_native_retained_account(unsigned calls);
/* Out-of-line budget, for runtimes or compilers without the inline view. */
BENDER_API int32_t bender_native_poll_budget(void);

#if (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && !defined(BENDER_PLAN9) && !defined(BENDER_USE_STDATOMIC)
#define BENDER_INLINE_HELPER_BUDGET
#endif
static inline int32_t bender_native_helper_budget(const BenderNativeHelperGate *g) {
#ifdef BENDER_INLINE_HELPER_BUDGET
    const BenderNativePollView *view = &g->view;
    /* No compiler barrier (unlike the strips' poll helpers): a helper site
     * publishes nothing -- a refusal exits at the call PC through the
     * ordinary path, and quantum_remaining belongs to this thread. */
    if (view->auto_suspend) {
        if (__atomic_load_n(view->auto_suspend, __ATOMIC_RELAXED)) return 0;
        if (!*view->quantum) return INT32_MAX;
        return *view->remaining > 1 ? *view->remaining - 1 : 0;
    }
#else
    (void)g;
#endif
    return bender_native_poll_budget();
}
static inline void bender_native_helper_consume(const BenderNativeHelperGate *g, int32_t n) {
#ifdef BENDER_INLINE_HELPER_BUDGET
    if (g->view.auto_suspend) {
        if (*g->view.quantum) *g->view.remaining -= n;
        return;
    }
#endif
    bender_native_poll_consume(n);
}
/* 1 when an interrupt has been requested (another thread's auto_suspend):
 * helper bodies re-read it at every back edge and deopt, so the VM takes the
 * interrupt at its own poll. A relaxed load, as vm_poll_condition's. */
BENDER_API int bender_native_suspend_pending(void);
static inline int bender_native_helper_suspended(const BenderNativeHelperGate *g) {
#ifdef BENDER_INLINE_HELPER_BUDGET
    if (g->view.auto_suspend) return __atomic_load_n(g->view.auto_suspend, __ATOMIC_RELAXED) != 0;
#endif
    (void)g;
    return bender_native_suspend_pending();
}
#undef BENDER_INLINE_HELPER_BUDGET
#ifdef __cplusplus
}
#endif
#endif
