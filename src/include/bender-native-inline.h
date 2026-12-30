/* AI-authored inline fast paths for generated Tier-B executor code (Phase 3h,
 * docs/internals/extended-suite-gap-analysis-2026-12-07.md fix 4).
 *
 * Generated executors used to call three runtime helpers per hot operation:
 * bender_native_poll (a thread-local lookup per back edge and call),
 * bender_native_array_put_fast / bender_native_buffer_put_fast (out of line,
 * the array one always calling bender_gc_barrier) and bender_native_set_pc.
 * This header gives generated code exact inline equivalents. Nothing here
 * exposes VM layout beyond what bender.h and bender-native-poll.h already
 * publish (stack frames, arrays, buffers, the borrowed poll view).
 *
 * Polls. A BenderNativePollCache lives in one executor invocation. Its first
 * poll borrows the current thread's poll view (bender_native_poll_view, one
 * TLS lookup); every later poll of that invocation is
 * bender_native_poll_visible: the same short-circuit and the same single
 * decrement of the same memory as vm_poll_at, so poll points, interrupt
 * delivery and quantum accounting are unchanged. Inside one invocation no
 * Bender code runs and nothing can move the invocation to another thread
 * (calls that could, such as the FFI alias call, leave the executor), so the
 * borrowed addresses stay those of the running thread; they are never kept
 * across an exit. Where the view is unsupported (MSVC, BENDER_PLAN9,
 * BENDER_USE_STDATOMIC, BENDER_NO_INTERPRETER_INTERRUPT) the cache falls back
 * to bender_native_poll for the rest of the invocation. Native TLS and GCC
 * emutls behave alike: only the runtime takes the address.
 *
 * Stores. An in-range array overwrite is bender_put's store; the generational
 * barrier that follows returns at its first test for a value of type nil,
 * boolean, number, cfunction or pointer (gc_barrier.c), so for those values
 * the store alone is the whole effect. The barrier policy is the runtime's
 * (src/core/gc_fast.h, BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE, the same compile-
 * time switch): with it set to a nonzero value every store keeps the full
 * barrier call, as the VM's array stores then do. Every other case calls the
 * exported helper, which performs the store and full barrier or refuses. */
#ifndef BENDER_NATIVE_INLINE_H_defined
#define BENDER_NATIVE_INLINE_H_defined
#include <bender.h>
#include <bender-native-poll.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Forced inline: executors are large functions with many sites, where the
 * compilers' size heuristics otherwise keep these as calls (measured with
 * clang -O2 on nbody's advance executor). Strict-FP loop strips also carry a
 * GCC optimize attribute, and GCC refuses to inline plain static inline
 * functions into them. These helpers contain no floating-point arithmetic
 * beyond exact compares and an int32 conversion. */
#if defined(__GNUC__) || defined(__clang__)
#define BENDER_NATIVE_INLINE_FN static inline __attribute__((always_inline))
#elif defined(_MSC_VER)
#define BENDER_NATIVE_INLINE_FN static __forceinline
#else
#define BENDER_NATIVE_INLINE_FN static inline
#endif

#ifndef BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
#define BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE 0
#endif

/* ---- polls ---- */

typedef struct {
    BenderNativePollView view; /* auto_suspend != NULL: borrowed and usable */
    int state;                 /* 0 not yet borrowed, 1 borrowed, 2 unsupported */
} BenderNativePollCache;
#define BENDER_NATIVE_POLL_CACHE_INIT {{NULL, NULL, NULL}, 0}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline, unused))
#endif
static int bender_native_poll_cache_fill(BenderNativePollCache *c) {
    if (c->state == 0) {
        BenderNativePollView v = {NULL, NULL, NULL};
        c->state = 2;
        if (bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, (uint32_t) sizeof v, &v) &&
                v.auto_suspend && v.quantum && v.remaining) {
            c->view = v;
            c->state = 1;
            return 1;
        }
    }
    return 0;
}

/* The poll view's inline accesses exist where bender-native-poll.h has them
 * (GCC/clang atomics); elsewhere the view is never borrowed. */
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && !defined(BENDER_PLAN9) && !defined(BENDER_USE_STDATOMIC)
#define BENDER_NATIVE_POLL_CACHE_INLINE 1
#define BENDER_NATIVE_COMPILER_FENCE() __asm__ __volatile__("" ::: "memory")

/* bender_native_poll_visible(v, 1), bender_native_poll_room_visible and
 * bender_native_poll_consume_visible on a borrowed view: their bodies (the
 * same compiler barriers around the same reads and decrement), forced
 * inline. */
BENDER_NATIVE_INLINE_FN int bender_native_view_poll(const BenderNativePollView *v) {
    volatile BenderAtomicInt *as = v->auto_suspend;
    volatile int32_t *quantum = v->quantum, *remaining = v->remaining;
    int result;
    BENDER_NATIVE_COMPILER_FENCE();
    if (__atomic_load_n(as, __ATOMIC_RELAXED)) result = 1;
    else result = *quantum && --*remaining <= 0;
    BENDER_NATIVE_COMPILER_FENCE();
    return result;
}
BENDER_NATIVE_INLINE_FN int bender_native_view_room(const BenderNativePollView *v, int32_t n) {
    volatile BenderAtomicInt *as = v->auto_suspend;
    volatile int32_t *quantum = v->quantum, *remaining = v->remaining;
    int room;
    BENDER_NATIVE_COMPILER_FENCE();
    room = !__atomic_load_n(as, __ATOMIC_RELAXED) && (!*quantum || *remaining > n);
    BENDER_NATIVE_COMPILER_FENCE();
    return room;
}
BENDER_NATIVE_INLINE_FN void bender_native_view_consume(const BenderNativePollView *v, int32_t n) {
    volatile int32_t *quantum = v->quantum, *remaining = v->remaining;
    BENDER_NATIVE_COMPILER_FENCE();
    if (*quantum) *remaining -= n;
    BENDER_NATIVE_COMPILER_FENCE();
}
#else
#define bender_native_view_poll(v) bender_native_poll_visible((v), 1)
#define bender_native_view_room(v, n) bender_native_poll_room_visible((v), (n))
#define bender_native_view_consume(v, n) bender_native_poll_consume_visible((v), (n))
#endif

/* The borrowed view, or NULL where it is unsupported (then the runtime's
 * own helpers are the only exact polls). */
BENDER_NATIVE_INLINE_FN const BenderNativePollView *bender_native_poll_cache_view(BenderNativePollCache *c) {
#ifdef BENDER_NATIVE_POLL_CACHE_INLINE
    if (c->view.auto_suspend || bender_native_poll_cache_fill(c)) return &c->view;
#endif
    (void) c;
    return NULL;
}

/* bender_native_poll(condition), exactly. */
BENDER_NATIVE_INLINE_FN int bender_native_poll_cached(BenderNativePollCache *c, int condition) {
    const BenderNativePollView *v;
    if (!condition) return 0;
    v = bender_native_poll_cache_view(c);
    return v ? bender_native_view_poll(v) : bender_native_poll(1);
}

/* bender_native_poll_room(n), exactly. */
BENDER_NATIVE_INLINE_FN int bender_native_poll_room_cached(BenderNativePollCache *c, int32_t n) {
    const BenderNativePollView *v = bender_native_poll_cache_view(c);
    return v ? bender_native_view_room(v, n) : bender_native_poll_room(n);
}

/* bender_native_poll_consume(n), exactly. */
BENDER_NATIVE_INLINE_FN void bender_native_poll_consume_cached(BenderNativePollCache *c, int32_t n) {
    const BenderNativePollView *v = bender_native_poll_cache_view(c);
    if (v) bender_native_view_consume(v, n);
    else bender_native_poll_consume(n);
}

/* ---- frame PC ---- */

/* bender_native_set_pc(fiber, pc), exactly (vm.c). */
BENDER_NATIVE_INLINE_FN void bender_native_set_pc_inline(BenderFiber *fiber, uint32_t *pc) {
    ((BenderStackFrame *)(fiber->data + fiber->frame - BENDER_FRAME_SIZE))->pc = pc;
}

/* ---- stores ---- */

/* AI-authored: check the separately linked runtime before a batch of
 * immediate array stores. Generated code must also check its own policy. */
BENDER_API int bender_native_array_elision_ok(void);

/* The values bender_gc_barrier returns for before any other effect
 * (src/core/gc_barrier.c; keep in sync with gc_fast.h). */
BENDER_NATIVE_INLINE_FN int bender_native_value_untraced(Bender value) {
    BenderType t = bender_type(value);
    return t == BENDER_NUMBER || t == BENDER_NIL || t == BENDER_BOOLEAN ||
           t == BENDER_CFUNCTION || t == BENDER_POINTER;
}

/* bender_checkint(key) and its int32 value. */
BENDER_NATIVE_INLINE_FN int bender_native_index_inline(Bender key, int32_t *out) {
    if (!bender_checktype(key, BENDER_NUMBER)) return 0;
    double k = bender_unwrap_number(key);
    if (!bender_checkintrange(k)) return 0;
    *out = (int32_t) k;
    return 1;
}

/* bender_native_array_put_fast(ds, key, value), exactly: 1 after the store
 * (and the barrier the runtime's policy requires), 0 with nothing changed. */
BENDER_NATIVE_INLINE_FN int bender_native_array_put_inline(Bender ds, Bender key, Bender value) {
    if (!bender_checktype(ds, BENDER_ARRAY)) return 0;
#if !BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
    if (bender_native_value_untraced(value)) {
        int32_t i;
        BenderArray *a = bender_unwrap_array(ds);
        if (!bender_native_index_inline(key, &i) || i < 0 || i >= a->count) return 0;
        a->data[i] = value;
        return 1;
    }
#endif
    return bender_native_array_put_fast(ds, key, value);
}

/* bender_native_buffer_put_fast(ds, key, value), exactly (value.c). */
BENDER_NATIVE_INLINE_FN int bender_native_buffer_put_inline(Bender ds, Bender key, Bender value) {
    int32_t i, v;
    if (!bender_checktype(ds, BENDER_BUFFER)) return 0;
    if (!bender_native_index_inline(key, &i) || !bender_native_index_inline(value, &v)) return 0;
    if (i < 0) return 0;
    BenderBuffer *b = bender_unwrap_buffer(ds);
    if (i >= b->count) return 0;
    b->data[i] = (uint8_t)(v & 0xFF);
    return 1;
}

#ifdef __cplusplus
}
#endif
#endif
