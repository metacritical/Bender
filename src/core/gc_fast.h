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

/* AI-authored switch contract (Phase 3h): undefined or 0 skips the barrier
 * call for an immediate value in an in-range array overwrite, in the VM's
 * generic stores and in native code alike (src/include/bender-native-inline.h
 * reads the same switch), so both tiers keep identical barrier telemetry.
 * The barrier returns before any effect for exactly these values, so only
 * the work_barrier_calls counter can tell the difference. Any nonzero value
 * (a bare -D defines it to 1) restores the full barrier call everywhere, the
 * diagnostic arm. Growth stores always call the full barrier. */
#ifndef BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
#define BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE 0
#endif

/* AI-authored (nursery Step 1; the generic-entry wrapper lost its last
 * caller in G1 Step 5.1): the immediate-elide policy through the typed entries,
 * which exit early for a young value stored into a young container of the
 * same owner (gc_young_pages.c). The generic function stays for callers whose
 * container is not known to be a GC object, and for native code. */
static inline void bender_gc_barrier_array_value(BenderArray *array, Bender value) {
#if BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
    bender_gc_barrier_array(array, value);
#else
    if (!bender_gc_value_immediate(value)) bender_gc_barrier_array(array, value);
#endif
}

static inline void bender_gc_barrier_object_value(BenderGCObject *object, Bender value) {
#if BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
    bender_gc_barrier_object(object, value);
#else
    if (!bender_gc_value_immediate(value)) bender_gc_barrier_object(object, value);
#endif
}

static inline void bender_gc_barrier_record_value(void *header, Bender value) {
#if BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
    bender_gc_barrier_record(header, value);
#else
    if (!bender_gc_value_immediate(value)) bender_gc_barrier_record(header, value);
#endif
}

#endif
