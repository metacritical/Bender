/* AI-authored: shared VM and generated-light-frame collection thresholds.
 * Include after the definition of BenderFiber. This code reads only pressure;
 * the VM owns collection and the frame/PC state at each checkpoint. */
#ifndef BENDER_NATIVE_GC_GATE_H_defined
#define BENDER_NATIVE_GC_GATE_H_defined
#include <stddef.h>

#define BENDER_FIBER_MINOR_SCALE 256
#define BENDER_FULL_SCALE 1024
/* Plain-fiber pace measured against the million-fiber wave and tree RSS:
 * 128 bytes per live block plus an 8 MiB base was the lowest tested value
 * that reliably recovered the spawn regression without returning to the
 * 256-byte pace's much larger tree footprint. See the GC policy note. */
#define BENDER_PLAIN_FIBER_MINOR_SCALE 128
#define BENDER_PLAIN_FIBER_MINOR_BASE ((size_t) 8 << 20)
#define BENDER_FIBER_MINOR_EXTRA(f) (NULL != (f)->proc \
    ? (size_t) (f)->gc_minor_blocks * BENDER_FIBER_MINOR_SCALE \
    : BENDER_PLAIN_FIBER_MINOR_BASE + (size_t) (f)->gc_minor_blocks * BENDER_PLAIN_FIBER_MINOR_SCALE)

static inline int bender_gc_gate_major(size_t pressure, size_t interval, size_t live_blocks) {
    return pressure >= interval + live_blocks * BENDER_FULL_SCALE;
}

/* Keep the common below-threshold check in the dispatch loop. */
#if defined(__clang__) || defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline int bender_gc_gate_scoped(const BenderFiber *f, size_t threshold) {
    if (!f || f->gc_nursery_bytes < threshold) return 0;
    /* Use the uncapped live-block snapshot taken after the previous scoped
     * collection. The live count can grow as fast as the pressure itself. */
    if (!(f->heap_strict && f->proc)) threshold += BENDER_FIBER_MINOR_EXTRA(f);
    return f->gc_nursery_bytes >= threshold;
}

static inline int bender_gc_gate_global(size_t young, size_t threshold, size_t blocks) {
    return young >= threshold + blocks * BENDER_FIBER_MINOR_SCALE;
}

/* `get` reads either a VM field or the same field via the light-frame view.
 * Short-circuit in dispatch order; a declined scoped check still tries global. */
#define BENDER_GC_GATE_DUE(get, state, fiber) ( \
    bender_gc_gate_major(get(state, next_collection), get(state, gc_interval), \
                         get(state, gc_major_live_blocks)) || \
    bender_gc_gate_scoped(fiber, get(state, gc_minor_threshold)) || \
    bender_gc_gate_global(get(state, gc_young_bytes), get(state, gc_minor_threshold), \
                          get(state, block_count)))

#endif
