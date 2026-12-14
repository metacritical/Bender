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

/* AI-authored (G1 Step 5, docs/internals/gc-generational-step5-design.md
 * section 2): the private, inline half of the generational write barrier.
 *
 * - bender_gc_value_header: the GC header of a heap value, NULL for an
 *   immediate. Shared by the typed barrier entries (gc_young_pages.c), the
 *   minor verifier (gc_verify.c) and the generational verifiers.
 * - bender_gc_gen_barrier_container: the container-level record for raw
 *   stores of several values at once (the scratch tuple, bender_gc_touch).
 *
 * Nothing sets BENDER_MEM_OLD before the generational minors (Step 5.4), so
 * every test here is false at run time until then. */
#ifndef BENDER_GC_GEN_BARRIER_H
#define BENDER_GC_GEN_BARRIER_H

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "gc.h"
#endif

#if defined(__GNUC__) || defined(__clang__)
#define BENDER_GEN_INLINE static inline __attribute__((always_inline, unused))
#define BENDER_GEN_UNLIKELY(x) __builtin_expect(!!(x), 0)
#define BENDER_GEN_LIKELY(x) __builtin_expect(!!(x), 1)
#elif defined(_MSC_VER)
#define BENDER_GEN_INLINE static __forceinline
#define BENDER_GEN_UNLIKELY(x) (x)
#define BENDER_GEN_LIKELY(x) (x)
#else
#define BENDER_GEN_INLINE static inline
#define BENDER_GEN_UNLIKELY(x) (x)
#define BENDER_GEN_LIKELY(x) (x)
#endif

/* The GC header of a heap value: tuples and structs through their heads,
 * strings, symbols and keywords through the string head, abstracts (records
 * included) through bender_abstract_gcobject. NULL for nil, booleans,
 * numbers, cfunctions and pointers. */
BENDER_GEN_INLINE BenderGCObject *bender_gc_value_header(Bender v) {
    switch (bender_type(v)) {
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            return (BenderGCObject *) bender_string_head(bender_unwrap_string(v));
        case BENDER_ARRAY:
            return (BenderGCObject *) bender_unwrap_array(v);
        case BENDER_TUPLE:
            return (BenderGCObject *) bender_tuple_head(bender_unwrap_tuple(v));
        case BENDER_TABLE:
            return (BenderGCObject *) bender_unwrap_table(v);
        case BENDER_STRUCT:
            return (BenderGCObject *) bender_struct_head(bender_unwrap_struct(v));
        case BENDER_BUFFER:
            return (BenderGCObject *) bender_unwrap_buffer(v);
        case BENDER_FUNCTION:
            return (BenderGCObject *) bender_unwrap_function(v);
        case BENDER_FIBER:
            return (BenderGCObject *) bender_unwrap_fiber(v);
        case BENDER_ABSTRACT:
            return bender_abstract_gcobject(bender_unwrap_abstract(v));
        default:
            return NULL;
    }
}

/* Container-level record (design 2.3 items 1 and the bender_gc_touch row):
 * an old container that took a raw store of several values is logged once,
 * with no per-value test. The remembered log lands in commit 5.2; until then
 * this is empty. */
BENDER_GEN_INLINE void bender_gc_gen_barrier_container(BenderGCObject *c) {
    (void) c;
}

#endif
