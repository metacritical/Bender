/* AI-authored (G1/G2 nursery Step 2 and Goose #13, top-pointer caching;
 * docs/internals/gc-nursery-design.md sections 4.5, 4.6 and 5.1): the young
 * bump fast path, for generated native code and for the runtime's own
 * constructors (src/core/gc_young_alloc.h builds on it).
 *
 * A plain fiber's young cursor is one word per slab class,
 * BenderFiber.young_top[cls]: the next free byte of its young cursor page, or
 * NULL. The page is (top - 1) rounded down to its 4 KiB boundary, so a full
 * page's top (the next page's base) still maps back, and a NULL top always
 * fails the room test. A birth is a load, a mask-and-compare, a store and the
 * header stores; it takes no thread-local lookup and never collects.
 * Accounting is deferred: the runtime charges a page's births to the
 * collection counters when the cursor leaves the page or a collection
 * syncs it (bender_young_sync), less the per-fiber credits below, so the GC
 * schedule is that of a per-object charge.
 *
 * Generated code gets the cursor array from NfCtx.ytop, which the runtime
 * sets at native entry only when an inline birth is exactly what the runtime
 * would do (a plain fiber, no construction override, no work counters, no
 * poisoning build); otherwise it is NULL and the generated code calls the
 * runtime constructor. Any refusal of the inline path (no room, NULL cursor,
 * a size outside the inline tiers) falls back to that constructor, which
 * refills the cursor.
 *
 * The layout constants below are checked against the runtime's private
 * definitions by static asserts in src/core/gc_young_alloc.c;
 * BENDER_NATIVE_ALLOC_ABI is part of the native frame version
 * (bender-native-frame.h), so code built against another layout is refused
 * at entry (fail closed). */
#ifndef BENDER_NATIVE_ALLOC_H_defined
#define BENDER_NATIVE_ALLOC_H_defined
#include <bender.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ABI 2 (AI-authored, G1 Step 5): the GC header gains the OLD and REMEMBERED
 * bits below, and the native scratch-tuple store must log an old container. */
#define BENDER_NATIVE_ALLOC_ABI 2u

/* The slab page size, the young header bit (BENDER_MEM_YOUNG) and the GC
 * memory type of an array (BENDER_MEMORY_ARRAY). */
#define BENDER_NA_PAGE_SIZE 4096u
#define BENDER_NA_MEM_YOUNG 0x100
/* The generational header bits (BENDER_MEM_OLD, BENDER_MEM_REMEMBERED). */
#define BENDER_NA_MEM_OLD 0x8000
#define BENDER_NA_MEM_REMEMBERED 0x80
#define BENDER_NA_MEMORY_ARRAY 3
/* Inline small arrays (src/core/array_cells.h): the header flag, the offset
 * of the in-object elements, and the three size tiers (slab class index,
 * slot bytes and element capacity). An inline array charges the minor
 * counters the slot of a bare header, BENDER_NA_ARRAY_HEADER_SLOT. */
#define BENDER_NA_ARRAY_FLAG_INLINE 0x20000
#define BENDER_NA_ARRAY_INLINE_OFFSET 32u
#define BENDER_NA_ARRAY_HEADER_SLOT 32u
#define BENDER_NA_ARRAY_T1_CLS 1
#define BENDER_NA_ARRAY_T1_SLOT 48u
#define BENDER_NA_ARRAY_T1_CAP 2
#define BENDER_NA_ARRAY_T2_CLS 2
#define BENDER_NA_ARRAY_T2_SLOT 64u
#define BENDER_NA_ARRAY_T2_CAP 4
#define BENDER_NA_ARRAY_T3_CLS 3
#define BENDER_NA_ARRAY_T3_SLOT 96u
#define BENDER_NA_ARRAY_T3_CAP 8

/* Log an old array after a raw scratch-tuple copy into it (G1 Step 5;
 * gc_remember.c). Generated code calls it only when the array's header has
 * BENDER_NA_MEM_OLD and not BENDER_NA_MEM_REMEMBERED. */
BENDER_API void bender_native_gc_remember(void *gcobject);

#if defined(__GNUC__) || defined(__clang__)
#define BENDER_NA_INLINE static inline __attribute__((always_inline, unused))
#define BENDER_NA_UNLIKELY(x) __builtin_expect(!!(x), 0)
#elif defined(_MSC_VER)
#define BENDER_NA_INLINE static __forceinline
#define BENDER_NA_UNLIKELY(x) (x)
#else
#define BENDER_NA_INLINE static inline
#define BENDER_NA_UNLIKELY(x) (x)
#endif

/* Take `slot` bytes from the cursor *topp, or NULL when its page has no room
 * (or there is no cursor). The caller writes the object header. */
BENDER_NA_INLINE void *bender_native_young_bump(char **topp, size_t slot) {
    char *p = *topp;
    uintptr_t off = ((uintptr_t) p - 1u) & (uintptr_t) (BENDER_NA_PAGE_SIZE - 1u);
    if (BENDER_NA_UNLIKELY(off + slot > (uintptr_t) (BENDER_NA_PAGE_SIZE - 1u))) return NULL;
    *topp = p + slot;
    return p;
}

/* The young header: flags (type | young) and a NULL list link. */
BENDER_NA_INLINE void bender_native_young_header(void *mem, int32_t flags) {
    BenderGCObject *o = (BenderGCObject *) mem;
    o->flags = flags | BENDER_NA_MEM_YOUNG;
    o->data.next = NULL;
}

/* An empty inline array with room for n (1..8) elements, born young on the
 * fiber `f` whose cursor array is `ytop` (NfCtx.ytop). `major` is what the
 * runtime constructor charges the major trigger for it (bender_array: the
 * header plus n elements; bender_array_n: the header). NULL when the inline
 * path declines; the caller then calls that constructor. */
BENDER_NA_INLINE BenderArray *bender_native_young_array(BenderFiber *f, char **ytop, int32_t n,
                                                        size_t major) {
    int cls;
    size_t slot;
    int32_t cap;
    BenderArray *a;
    if (NULL == ytop || n < 1 || n > BENDER_NA_ARRAY_T3_CAP) return NULL;
    if (n <= BENDER_NA_ARRAY_T1_CAP) {
        cls = BENDER_NA_ARRAY_T1_CLS; slot = BENDER_NA_ARRAY_T1_SLOT; cap = BENDER_NA_ARRAY_T1_CAP;
    } else if (n <= BENDER_NA_ARRAY_T2_CAP) {
        cls = BENDER_NA_ARRAY_T2_CLS; slot = BENDER_NA_ARRAY_T2_SLOT; cap = BENDER_NA_ARRAY_T2_CAP;
    } else {
        cls = BENDER_NA_ARRAY_T3_CLS; slot = BENDER_NA_ARRAY_T3_SLOT; cap = BENDER_NA_ARRAY_T3_CAP;
    }
    a = (BenderArray *) bender_native_young_bump(&ytop[cls], slot);
    if (BENDER_NA_UNLIKELY(NULL == a)) return NULL;
    /* The runtime's per-object charges, as credits against the slot. */
    f->young_credit_minor += (uint32_t) (slot - BENDER_NA_ARRAY_HEADER_SLOT);
    if (major < slot) f->young_credit_major += (uint32_t) (slot - major);
    bender_native_young_header(a, BENDER_NA_MEMORY_ARRAY | BENDER_NA_ARRAY_FLAG_INLINE);
    a->count = 0;
    a->capacity = cap;
    a->data = (Bender *) ((char *) a + BENDER_NA_ARRAY_INLINE_OFFSET);
    return a;
}

#ifdef __cplusplus
}
#endif
#endif
