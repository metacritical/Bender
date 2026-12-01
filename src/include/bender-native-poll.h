/* AI-authored optional AOT poll visibility. No VM layout exposed; pointers are
 * invocation-local, current-thread borrows for call-free executor regions. */
#ifndef BENDER_NATIVE_POLL_H_defined
#define BENDER_NATIVE_POLL_H_defined
#include <bender.h>
#ifdef __cplusplus
extern "C" {
#endif
#define BENDER_NATIVE_POLL_VIEW_VERSION 1u
typedef struct {
    volatile BenderAtomicInt *auto_suspend;
    volatile int32_t *quantum;
    volatile int32_t *remaining;
} BenderNativePollView;
/* Exact version+size: supported runtime fills pointers, unsupported zeroes.
 * Invalid version/size/null returns zero WITHOUT WRITING caller storage.
 * Caller MUST zero-initialize its own view and honor rejection by disabling
 * auto_suspend, even if a future/alternate accessor leaves output untouched. */
BENDER_API int bender_native_poll_view(uint32_t version, uint32_t size,
                                      BenderNativePollView *out);

#if (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && !defined(BENDER_PLAN9) && !defined(BENDER_USE_STDATOMIC)
#define BENDER_INLINE_POLL_VIEW
#endif

/* Same short-circuit predicate as vm_poll_condition. Explicit compiler memory
 * barriers preserve publication around the former opaque helper call; volatile
 * alone would not order ordinary frame stores. No CPU fence is added. */
static inline int bender_native_poll_visible(const BenderNativePollView *view,
                                              int condition) {
    if (!condition) return 0;
#ifdef BENDER_INLINE_POLL_VIEW
    if (view->auto_suspend) {
        int result;
        __asm__ __volatile__("" ::: "memory");
        if (__atomic_load_n(view->auto_suspend, __ATOMIC_RELAXED)) result = 1;
        else result = *view->quantum && --*view->remaining <= 0;
        __asm__ __volatile__("" ::: "memory");
        return result;
    }
#else
    (void)view;
#endif
    return bender_native_poll(condition);
}

/* AI-authored: the strip's room check and charge mirror the runtime helpers.
 * Only addresses are borrowed. In particular, sample the interrupt flag for
 * every reservation and publish frame stores before charging the backedges. */
static inline int bender_native_poll_room_visible(const BenderNativePollView *view, int32_t n) {
#ifdef BENDER_INLINE_POLL_VIEW
    if (view->auto_suspend) {
        __asm__ __volatile__("" ::: "memory");
        int room = !__atomic_load_n(view->auto_suspend, __ATOMIC_RELAXED)
                   && (!*view->quantum || *view->remaining > n);
        __asm__ __volatile__("" ::: "memory");
        return room;
    }
#else
    (void)view;
#endif
    return bender_native_poll_room(n);
}

static inline void bender_native_poll_consume_visible(const BenderNativePollView *view, int32_t n) {
#ifdef BENDER_INLINE_POLL_VIEW
    if (view->auto_suspend) {
        __asm__ __volatile__("" ::: "memory");
        if (*view->quantum) *view->remaining -= n;
        __asm__ __volatile__("" ::: "memory");
        return;
    }
#else
    (void)view;
#endif
    bender_native_poll_consume(n);
}
#undef BENDER_INLINE_POLL_VIEW
#ifdef __cplusplus
}
#endif
#endif
