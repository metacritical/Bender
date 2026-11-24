/* AI-authored narrow GC fast paths shared by generic and native array stores. */
#ifndef BENDER_GC_FAST_H
#define BENDER_GC_FAST_H

/* These values cannot contain GC references and cannot violate strict-heap
 * export ownership. Skipping the barrier is therefore equivalent to its
 * first type switch, while avoiding the call/TLS/counter cost entirely.
 * Keep this list synchronized with bender_gc_barrier's immediate return. */
static inline int bender_gc_value_immediate(Bender value) {
    BenderType type = bender_type(value);
    return type == BENDER_NIL || type == BENDER_BOOLEAN ||
           type == BENDER_NUMBER || type == BENDER_CFUNCTION ||
           type == BENDER_POINTER;
}

/* AI-authored switch contract: undefined or any nonzero integer constant uses the full barrier.
 * Explicit numeric 0 enables the unapproved experiment for testing only.
 * A bare -D defines it to 1. */
#ifndef BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
#define BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE 1
#endif

static inline void bender_gc_barrier_value(void *object, Bender value) {
#if BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
    bender_gc_barrier(object, value);
#else
    if (!bender_gc_value_immediate(value)) bender_gc_barrier(object, value);
#endif
}

#endif
