/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "gc.h"
#include "util.h"
#include "gc_minor_reclaim.h"
#include "state.h"
#include "gc_alloc_fast.h"
#endif

#include <string.h>

#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
/* Private GC object, only born at the opted-in VM MAKE_ARRAY n8 seam. */
typedef struct {
    BenderArray array;
    Bender values[8];
} BenderArrayInline8;
typedef struct { char pad; Bender value; } BenderInline8Alignment;
typedef char BenderInline8Pointer64[sizeof(void *) == 8 ? 1 : -1];
typedef char BenderInline8ValueAlignment[offsetof(BenderInline8Alignment, value) <= 8 ? 1 : -1];
typedef char BenderInline8HeaderFirst[offsetof(BenderArrayInline8, array) == 0 ? 1 : -1];
typedef char BenderInline8TailAligned[
    offsetof(BenderArrayInline8, values) % offsetof(BenderInline8Alignment, value) == 0 ? 1 : -1];
typedef char BenderInline8TailFits[
    sizeof(BenderArrayInline8) >= offsetof(BenderArrayInline8, values) + 8 * sizeof(Bender) ? 1 : -1];

BenderArray *bender_array_vm8(const Bender *elements) {
    BenderArrayInline8 *object = bender_gcalloc(BENDER_MEMORY_ARRAY, sizeof(BenderArrayInline8));
    BenderArray *array = &object->array;
    array->gc.flags |= BENDER_ARRAY_FLAG_INLINE8;
    array->count = 8;
    array->capacity = 8;
    array->data = object->values;
    memcpy(array->data, elements, 8 * sizeof(Bender));
    return array;
}
#endif

/* AI-authored: inline small-array storage (array_cells.h). An inline array
 * fills the slab class its size rounds to. The sizes come in three tiers,
 * each a compile-time constant so the bump allocation inlines: the class one
 * element rounds to, the next class up, and the class BENDER_ARRAY_INLINE_MAX
 * elements round to (tiers that coincide fold together). */
#define BENDER_ARRAY_INLINE_BYTES(n) (BENDER_ARRAY_INLINE_OFFSET + (size_t) (n) * sizeof(Bender))
static inline size_t bender_array_inline_fit(size_t bytes) {
    int cls = bender_gcalloc_fast_class(bytes);
    return cls >= 0 ? bender_slab_classes[cls] : bytes;
}
#define BENDER_ARRAY_INLINE_SLOTS(bytes) \
    ((int32_t) ((bender_array_inline_fit(bytes) - BENDER_ARRAY_INLINE_OFFSET) / sizeof(Bender)))
#define BENDER_ARRAY_INLINE_T1 BENDER_ARRAY_INLINE_SLOTS(BENDER_ARRAY_INLINE_BYTES(1))
#define BENDER_ARRAY_INLINE_T2 BENDER_ARRAY_INLINE_SLOTS(BENDER_ARRAY_INLINE_BYTES(BENDER_ARRAY_INLINE_T1 + 1))
#define BENDER_ARRAY_INLINE_T3 BENDER_ARRAY_INLINE_SLOTS(BENDER_ARRAY_INLINE_BYTES(BENDER_ARRAY_INLINE_MAX))

/* Allocates an empty inline array with room for n (1..MAX) elements, or
 * returns NULL when n is outside that range. `major` is the charge to the
 * major trigger: what the classic constructor charged (header, plus the
 * element bytes when it charged those), so collection pacing is unchanged. */
static inline BenderArray *bender_array_inline_new(enum BenderMemoryType type, int32_t n, size_t major) {
#if BENDER_ARRAY_INLINE_MAX > 0
    BenderArray *array;
    int32_t slots;
    if (n < 1 || n > BENDER_ARRAY_INLINE_MAX) return NULL;
    /* The minor-collection triggers (the requester's nursery bytes and the
     * global young bytes) count the header's slot only, as they did when the
     * elements were a separate malloc'd buffer. Charging the whole slot
     * doubled the minors on 4-slot trees (merkletrees) and their marking.
     * The allocator charges the whole slot on whichever path it takes, so
     * the credit is applied only to the counters that grew. */
    BenderFiber *req = NULL != bender_vm.gc_alloc_ctx ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
    size_t nursery0 = NULL != req ? req->gc_nursery_bytes : 0;
    size_t young0 = bender_vm.gc_young_bytes;
    if (type != BENDER_MEMORY_ARRAY) {
        slots = n <= BENDER_ARRAY_INLINE_T1 ? BENDER_ARRAY_INLINE_T1
              : n <= BENDER_ARRAY_INLINE_T2 ? BENDER_ARRAY_INLINE_T2 : BENDER_ARRAY_INLINE_T3;
        array = bender_gcalloc_inline_charge(type, BENDER_ARRAY_INLINE_BYTES(slots), major);
    } else if (n <= BENDER_ARRAY_INLINE_T1) {
        slots = BENDER_ARRAY_INLINE_T1;
        array = bender_gcalloc_inline_charge(BENDER_MEMORY_ARRAY, BENDER_ARRAY_INLINE_BYTES(BENDER_ARRAY_INLINE_T1), major);
    } else if (n <= BENDER_ARRAY_INLINE_T2) {
        slots = BENDER_ARRAY_INLINE_T2;
        array = bender_gcalloc_inline_charge(BENDER_MEMORY_ARRAY, BENDER_ARRAY_INLINE_BYTES(BENDER_ARRAY_INLINE_T2), major);
    } else {
        slots = BENDER_ARRAY_INLINE_T3;
        array = bender_gcalloc_inline_charge(BENDER_MEMORY_ARRAY, BENDER_ARRAY_INLINE_BYTES(BENDER_ARRAY_INLINE_T3), major);
    }
    {
        size_t extra = bender_array_inline_fit(BENDER_ARRAY_INLINE_BYTES(slots))
                     - bender_array_inline_fit(sizeof(BenderArray));
        if (array->gc.flags & BENDER_MEM_YOUNG) {
            /* AI-authored (nursery Step 2): a young birth charges its
             * counters when its page is synced; the credit is folded in
             * then (bender_young_sync). The young route has no override, so
             * req is the running fiber. */
            req->young_credit_minor += (uint32_t) extra;
        } else {
            if (NULL != req && req->gc_nursery_bytes >= nursery0 + extra) req->gc_nursery_bytes -= extra;
            if (bender_vm.gc_young_bytes >= young0 + extra) bender_vm.gc_young_bytes -= extra;
        }
    }
    array->gc.flags |= BENDER_ARRAY_FLAG_INLINE;
    array->count = 0;
    array->capacity = slots;
    array->data = ((BenderArrayInline *) array)->values;
    return array;
#else
    (void) type;
    (void) n;
    (void) major;
    return NULL;
#endif
}

static void bender_array_impl(BenderArray *array, int32_t capacity) {
    Bender *data = NULL;
    if (capacity > 0) {
        bender_vm.next_collection += capacity * sizeof(Bender); BENDER_PRESSURE_CATEGORY(capacity * sizeof(Bender), BENDER_PRESSURE_ARRAY);
        data = (Bender *) bender_array_cells_alloc(capacity);
        if (NULL == data) {
            BENDER_OUT_OF_MEMORY;
        }
    }
    array->count = 0;
    array->capacity = capacity;
    array->data = data;
    /* AI-authored (nursery Step 1): separate storage from birth. */
    if (NULL != data) bender_young_note_storage(array);
}

/* Creates a new array */
BenderArray *bender_array(int32_t capacity) {
    BenderArray *array = bender_array_inline_new(BENDER_MEMORY_ARRAY, capacity,
        sizeof(BenderArray) + (size_t) (capacity > 0 ? capacity : 0) * sizeof(Bender));
    if (array) return array;
    array = bender_gcalloc_inline(BENDER_MEMORY_ARRAY, sizeof(BenderArray));
    bender_array_impl(array, capacity);
    return array;
}

/* Creates a new array with weak references */
BenderArray *bender_array_weak(int32_t capacity) {
    BenderArray *array = bender_array_inline_new(BENDER_MEMORY_ARRAY_WEAK, capacity,
        sizeof(BenderArray) + (size_t) (capacity > 0 ? capacity : 0) * sizeof(Bender));
    if (!array) {
        array = bender_gcalloc(BENDER_MEMORY_ARRAY_WEAK, sizeof(BenderArray));
        bender_array_impl(array, capacity);
    }
    bender_gc_weak_born(array); /* AI-authored: gc_minor_reclaim.c */
    return array;
}

/* Creates a new array from n elements. */
BenderArray *bender_array_n(const Bender *elements, int32_t n) {
    /* Like the classic path below, charge the header only. */
    BenderArray *array = bender_array_inline_new(BENDER_MEMORY_ARRAY, n, sizeof(BenderArray));
    if (array) {
        array->count = n;
        memcpy(array->data, elements, sizeof(Bender) * (size_t) n);
        return array;
    }
    array = bender_gcalloc_inline(BENDER_MEMORY_ARRAY, sizeof(BenderArray));
    array->capacity = n;
    array->count = n;
    array->data = bender_array_cells_alloc((size_t) n);
    if (!array->data) {
        BENDER_OUT_OF_MEMORY;
    }
    bender_young_note_storage(array); /* separate storage from birth */
    safe_memcpy(array->data, elements, sizeof(Bender) * n);
    return array;
}

/* Ensure the array has enough capacity for elements */
void bender_array_ensure(BenderArray *array, int32_t capacity, int32_t growth) {
    Bender *newData;
    Bender *old = array->data;
    if (capacity <= array->capacity) return;
    if (capacity < 1) bender_panic("expected positive integer capacity");
    if (growth < 1) bender_panic("expected positive integer growth");
    int64_t new_capacity = ((int64_t) capacity) * growth;
    if (new_capacity > INT32_MAX) new_capacity = INT32_MAX;
    if (new_capacity < capacity || new_capacity < array->count ||
            (uint64_t) new_capacity > SIZE_MAX / sizeof(Bender)) {
        bender_panic("array overflow");
    }
    capacity = (int32_t) new_capacity;
    /* Inline storage (either layout) spills to a separate buffer. */
    if (array->gc.flags & BENDER_ARRAY_FLAGS_IN_OBJECT) {
        newData = bender_array_cells_alloc((size_t) capacity);
        if (NULL == newData) {
            BENDER_OUT_OF_MEMORY;
        }
        memcpy(newData, old, (size_t) array->count * sizeof(Bender));
        /* First spill owns a full external payload; the inline tail remains
         * part of the GC object, so a capacity delta would undercharge. */
        bender_vm.next_collection += (size_t) capacity * sizeof(Bender); BENDER_PRESSURE_CATEGORY((size_t) capacity * sizeof(Bender), BENDER_PRESSURE_ARRAY);
        array->data = newData;
        array->capacity = capacity;
        array->gc.flags &= ~BENDER_ARRAY_FLAGS_IN_OBJECT;
        bender_young_note_storage(array); /* AI-authored (nursery Step 1): spilled */
        return;
    }
    newData = bender_array_cells_resize(old, (size_t) (array->capacity > 0 ? array->capacity : 0) * sizeof(Bender), (size_t) capacity * sizeof(Bender));
    if (NULL == newData) {
        BENDER_OUT_OF_MEMORY;
    }
    /* Widen before subtraction for a negative constructor capacity. Keep the
     * existing unsigned size_t pressure accounting, not a new saturation policy. */
    bender_vm.next_collection +=
        (size_t) ((int64_t) capacity - array->capacity) * sizeof(Bender); BENDER_PRESSURE_CATEGORY((size_t) ((int64_t) capacity - array->capacity) * sizeof(Bender), BENDER_PRESSURE_ARRAY);
    array->data = newData;
    array->capacity = capacity;
    bender_young_note_storage(array); /* AI-authored (nursery Step 1): storage attached */
}

/* Set the count of an array. Extend with nil if needed. */
void bender_array_setcount(BenderArray *array, int32_t count) {
    if (count < 0)
        return;
    if (count > array->count) {
        int32_t i;
        bender_array_ensure(array, count, 1);
        for (i = array->count; i < count; i++) {
            array->data[i] = bender_wrap_nil();
        }
    }
    array->count = count;
}

/* Push a value to the top of the array */
void bender_array_push(BenderArray *array, Bender x) {
    if (array->count == INT32_MAX) {
        bender_panic("array overflow");
    }
    int32_t newcount = array->count + 1;
    bender_array_ensure(array, newcount, 2);
    array->data[array->count] = x;
    array->count = newcount;
    /* Generational barrier (Phase 2b-iii): old array, new edge. */
    bender_gc_barrier_array(array, x);
}

/* Pop a value from the top of the array */
Bender bender_array_pop(BenderArray *array) {
    if (array->count) {
        return array->data[--array->count];
    } else {
        return bender_wrap_nil();
    }
}

/* Look at the last value in the array */
Bender bender_array_peek(BenderArray *array) {
    if (array->count) {
        return array->data[array->count - 1];
    } else {
        return bender_wrap_nil();
    }
}

/* C Functions */

BENDER_CORE_FN(cfun_array_new,
              "(array/new capacity)",
              "Creates and returns a new empty array with a pre-allocated "
              "capacity. The same as `array` but can be more efficient if "
              "the maximum size is known.") {
    bender_fixarity(argc, 1);
    int32_t cap = bender_getinteger(argv, 0);
    BenderArray *array = bender_array(cap);
    return bender_wrap_array(array);
}

BENDER_CORE_FN(cfun_array_weak,
              "(array/weak capacity)",
              "Creates and returns a new empty array with a pre-allocated "
              "capacity and support for weak references. Similar to "
              "`array/new`.") {
    bender_fixarity(argc, 1);
    int32_t cap = bender_getinteger(argv, 0);
    BenderArray *array = bender_array_weak(cap);
    return bender_wrap_array(array);
}

BENDER_CORE_FN(cfun_array_new_filled,
              "(array/new-filled n &opt val)",
              "Creates and returns a new array of `n` values, all set to "
              "`val`, which defaults to nil.") {
    bender_arity(argc, 1, 2);
    int32_t count = bender_getnat(argv, 0);
    Bender x = (argc == 2) ? argv[1] : bender_wrap_nil();
    BenderArray *array = bender_array(count);
    for (int32_t i = 0; i < count; i++) {
        array->data[i] = x;
    }
    array->count = count;
    return bender_wrap_array(array);
}

BENDER_CORE_FN(cfun_array_fill,
              "(array/fill arr &opt val)",
              "Replace all values of an array `arr` with `val` "
              "(defaulting to nil) without changing the length of `arr`. "
              "Returns `arr`.") {
    bender_arity(argc, 1, 2);
    BenderArray *array = bender_getarray(argv, 0);
    Bender x = (argc == 2) ? argv[1] : bender_wrap_nil();
    for (int32_t i = 0; i < array->count; i++) {
        array->data[i] = x;
    }
    /* Generational barrier (Phase 2b-iii): old array, new edge. One call
     * covers the bulk fill (same value everywhere). */
    bender_gc_barrier_array(array, x);
    return argv[0];
}

BENDER_CORE_FN(cfun_array_pop,
              "(array/pop arr)",
              "Remove and return the last value of an array `arr`. If "
              "`arr` is empty, returns nil. Modifies `arr`.") {
    bender_fixarity(argc, 1);
    BenderArray *array = bender_getarray(argv, 0);
    return bender_array_pop(array);
}

BENDER_CORE_FN(cfun_array_peek,
              "(array/peek arr)",
              "Returns the last value of an array `arr`. Does not modify "
              "`arr`.") {
    bender_fixarity(argc, 1);
    BenderArray *array = bender_getarray(argv, 0);
    return bender_array_peek(array);
}

BENDER_CORE_FN(cfun_array_push,
              "(array/push arr & xs)",
              "Push all the values of `xs` to the end of an array `arr`. "
              "Returns `arr`.") {
    bender_arity(argc, 1, -1);
    BenderArray *array = bender_getarray(argv, 0);
    if (INT32_MAX - argc + 1 <= array->count) {
        bender_panic("array overflow");
    }
    int32_t newcount = array->count - 1 + argc;
    bender_array_ensure(array, newcount, 2);
    if (argc > 1) {
        /* Generational barrier: the memcpy bulk path skips the
         * per-element write barrier, so an old array bulk-pushing
         * young values would leave the old<-young edges unrecorded.
         * Record each edge before the copy (barrier is header-only,
         * value semantics unaffected). Same discipline array/insert
         * already applies to its argv chunk. */
        for (int32_t i = 1; i < argc; i++)
            bender_gc_barrier_array(array, argv[i]);
        memcpy(array->data + array->count, argv + 1, (size_t)(argc - 1) * sizeof(Bender));
    }
    array->count = newcount;
    return argv[0];
}

BENDER_CORE_FN(cfun_array_ensure,
              "(array/ensure arr capacity growth)",
              "Ensures that the memory backing the array `arr` is large "
              "enough for `capacity` items at the given rate `growth`. "
              "`capacity` and `growth` must be integers, and `capacity` "
              "must be positive. If the backing capacity is already enough, "
              "then there is no change and `growth` is ignored. Otherwise, "
              "`growth` must be positive, and the backing memory will be "
              "reallocated so that there is enough space. Returns `arr`.") {
    bender_fixarity(argc, 3);
    BenderArray *array = bender_getarray(argv, 0);
    int32_t newcount = bender_getinteger(argv, 1);
    int32_t growth = bender_getinteger(argv, 2);
    if (newcount < 1) bender_panic("expected positive integer");
    bender_array_ensure(array, newcount, growth);
    return argv[0];
}

BENDER_CORE_FN(cfun_array_slice,
              "(array/slice ind &opt start end)",
              "Same as `tuple/slice`, but returns an array.") {
    BenderView view = bender_getindexed(argv, 0);
    BenderRange range = bender_getslice(argc, argv);
    BenderArray *array = bender_array(range.end - range.start);
    if (array->data)
        memcpy(array->data, view.items + range.start, sizeof(Bender) * (range.end - range.start));
    array->count = range.end - range.start;
    return bender_wrap_array(array);
}

BENDER_CORE_FN(cfun_array_concat,
              "(array/concat arr & parts)",
              "Concatenates `parts`, a variable number of arrays and "
              "tuples, into the first argument `arr` which must be an "
              "array. If any of `parts` are arrays or tuples, their values "
              "are inserted into `arr`. Otherwise, each value in `parts` "
              "will be appended to `arr` in order. Returns `arr`.") {
    int32_t i;
    bender_arity(argc, 1, -1);
    BenderArray *array = bender_getarray(argv, 0);
    for (i = 1; i < argc; i++) {
        switch (bender_type(argv[i])) {
            default:
                bender_array_push(array, argv[i]);
                break;
            case BENDER_ARRAY:
            case BENDER_TUPLE: {
                int32_t j, len = 0;
                const Bender *vals = NULL;
                bender_indexed_view(argv[i], &vals, &len);
                if (array->data == vals) {
                    int32_t newcount = array->count + len;
                    bender_array_ensure(array, newcount, 2);
                    bender_indexed_view(argv[i], &vals, &len);
                }
                for (j = 0; j < len; j++)
                    bender_array_push(array, vals[j]);
            }
            break;
        }
    }
    return bender_wrap_array(array);
}

BENDER_CORE_FN(cfun_array_join,
              "(array/join arr & parts)",
              "Join `parts`, a variable number of arrays and tuples, into "
              "the first argument `arr` which must be an array. Returns "
              "`arr`.") {
    int32_t i;
    bender_arity(argc, 1, -1);
    BenderArray *array = bender_getarray(argv, 0);
    for (i = 1; i < argc; i++) {
        int32_t j, len = 0;
        const Bender *vals = NULL;
        if (!bender_indexed_view(argv[i], &vals, &len)) {
            bender_panicf("expected indexed type for argument %d, got %v", i, argv[i]);
        }
        if (array->data == vals) {
            int32_t newcount = array->count + len;
            bender_array_ensure(array, newcount, 2);
            bender_indexed_view(argv[i], &vals, &len);
        }
        for (j = 0; j < len; j++)
            bender_array_push(array, vals[j]);
    }
    return bender_wrap_array(array);
}

BENDER_CORE_FN(cfun_array_insert,
              "(array/insert arr at & xs)",
              "Insert all `xs` into array `arr` at index `at`. `at` can be "
              "an integer between 0 and the length of `arr`. If `at` is "
              "negative, will index backwards from the end of `arr`, "
              "inserting after the index such that inserting at -1 appends "
              "to `arr`. Returns `arr`.") {
    size_t chunksize, restsize;
    bender_arity(argc, 2, -1);
    BenderArray *array = bender_getarray(argv, 0);
    int32_t at = bender_getinteger(argv, 1);
    if (at < 0) {
        at = array->count + at + 1;
    }
    if (at < 0 || at > array->count)
        bender_panicf("insertion index %d out of range [0,%d]", at, array->count);
    chunksize = (argc - 2) * sizeof(Bender);
    restsize = (array->count - at) * sizeof(Bender);
    if (INT32_MAX - (argc - 2) < array->count) {
        bender_panic("array overflow");
    }
    bender_array_ensure(array, array->count + argc - 2, 2);
    if (restsize) {
        memmove(array->data + at + argc - 2,
                array->data + at,
                restsize);
    }
    safe_memcpy(array->data + at, argv + 2, chunksize);
    array->count += (argc - 2);
    /* Generational barrier (Phase 2b-iii): the memmoved prefix keeps its
     * old edges, but the argv values are new -- cover each of them. */
    for (int32_t i = 2; i < argc; i++) {
        bender_gc_barrier_array(array, argv[i]);
    }
    return argv[0];
}

BENDER_CORE_FN(cfun_array_remove,
              "(array/remove arr at &opt n)",
              "Remove up to `n` values starting at index `at` in array "
              "`arr`. `at` can index from the end of the array with a "
              "negative index, and `n` must be a non-negative integer. "
              "By default `n` is 1. Returns `arr`.") {
    bender_arity(argc, 2, 3);
    BenderArray *array = bender_getarray(argv, 0);
    int32_t at = bender_getinteger(argv, 1);
    int32_t n = 1;
    if (at < 0) {
        at = array->count + at;
    }
    if (at < 0 || at > array->count)
        bender_panicf("removal index %d out of range [0,%d]", at, array->count);
    if (argc == 3) {
        n = bender_getinteger(argv, 2);
        if (n < 0)
            bender_panicf("expected non-negative integer for argument n, got %v", argv[2]);
    }
    if (at + n > array->count) {
        n = array->count - at;
    }
    memmove(array->data + at,
            array->data + at + n,
            (array->count - at - n) * sizeof(Bender));
    array->count -= n;
    return argv[0];
}

BENDER_CORE_FN(cfun_array_trim,
              "(array/trim arr)",
              "Set the backing capacity of an array `arr` to its current "
              "length. Returns `arr`.") {
    bender_fixarity(argc, 1);
    BenderArray *array = bender_getarray(argv, 0);
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
    if (array->gc.flags & BENDER_ARRAY_FLAG_INLINE8) {
        array->capacity = array->count;
        if (!array->count) {
            array->data = NULL;
            array->gc.flags &= ~BENDER_ARRAY_FLAG_INLINE8;
        }
        return argv[0];
    }
#endif
    /* AI-authored: inline small-array storage is part of the object, so there
     * is no memory to give back (array_cells.h). Still lower the logical
     * capacity to the count, as the docstring promises: a later ensure past
     * it takes the normal validated growth path and spills (count elements). */
    if (array->gc.flags & BENDER_ARRAY_FLAG_INLINE) {
        array->capacity = array->count;
        if (!array->count) {
            array->data = NULL;
            array->gc.flags &= ~BENDER_ARRAY_FLAG_INLINE;
        }
        return argv[0];
    }
    if (array->count) {
        if (array->count < array->capacity) {
            Bender *newData = bender_array_cells_resize(array->data, (size_t) array->count * sizeof(Bender), array->count * sizeof(Bender));
            if (NULL == newData) {
                BENDER_OUT_OF_MEMORY;
            }
            array->data = newData;
            array->capacity = array->count;
        }
    } else {
        array->capacity = 0;
        bender_array_cells_free(array->data);
        array->data = NULL;
    }
    return argv[0];
}

BENDER_CORE_FN(cfun_array_clear,
              "(array/clear arr)",
              "Empties an array `arr`, setting its count to 0 but does not "
              "free the backing capacity. Returns `arr`.") {
    bender_fixarity(argc, 1);
    BenderArray *array = bender_getarray(argv, 0);
    array->count = 0;
    return argv[0];
}

/* Load the array module */
void bender_lib_array(BenderTable *env) {
    BenderRegExt array_cfuns[] = {
        BENDER_CORE_REG("array/new", cfun_array_new),
        BENDER_CORE_REG("array/weak", cfun_array_weak),
        BENDER_CORE_REG("array/new-filled", cfun_array_new_filled),
        BENDER_CORE_REG("array/fill", cfun_array_fill),
        BENDER_CORE_REG("array/pop", cfun_array_pop),
        BENDER_CORE_REG("array/peek", cfun_array_peek),
        BENDER_CORE_REG("array/push", cfun_array_push),
        BENDER_CORE_REG("array/ensure", cfun_array_ensure),
        BENDER_CORE_REG("array/slice", cfun_array_slice),
        BENDER_CORE_REG("array/concat", cfun_array_concat),
        BENDER_CORE_REG("array/insert", cfun_array_insert),
        BENDER_CORE_REG("array/remove", cfun_array_remove),
        BENDER_CORE_REG("array/trim", cfun_array_trim),
        BENDER_CORE_REG("array/clear", cfun_array_clear),
        BENDER_CORE_REG("array/join", cfun_array_join),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, array_cfuns);
}
