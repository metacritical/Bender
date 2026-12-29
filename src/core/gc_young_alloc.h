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

/* AI-authored (G1/G2 nursery Step 2, docs/internals/gc-nursery-design.md
 * sections 4.5-4.7): the young birth of the VM's own constructors. It is the
 * bump of bender-native-alloc.h on the running fiber's one-word cursor, plus
 * the per-object charge recorded as a credit against the slot (the counters
 * themselves move when bender_young_sync folds the page in). A NULL result
 * sends the caller to the slow path, whose young branch refills the cursor
 * (bender_young_bump) and records the same credit. */
#ifndef BENDER_GC_YOUNG_ALLOC_H
#define BENDER_GC_YOUNG_ALLOC_H

#ifndef BENDER_AMALG
#include "gc_internal.h"
#include "gc_young.h"
#include <bender-native-alloc.h>
#endif

/* Record what a young birth of `slot` bytes charges the major trigger when
 * its requested charge is `charge`: the difference is a credit, or, for a
 * charge above the slot (no young-eligible constructor does that today), an
 * immediate extra charge. */
static inline void bender_young_charge(BenderFiber *f, size_t slot, size_t charge) {
    if (charge < slot) {
        f->young_credit_major += (uint32_t) (slot - charge);
    } else if (charge > slot) {
        bender_vm.next_collection += charge - slot; BENDER_PRESSURE_CHARGE(charge - slot);
    }
}

/* A young-eligible birth of `type` (class cls) on the running fiber `req`,
 * which has no construction override; NULL when its cursor has no room or it
 * has none (a shy, proc or strict fiber never has one). */
BENDER_NA_INLINE void *bender_young_alloc_fast(BenderFiber *req, enum BenderMemoryType type, int cls,
                                               size_t size, size_t charge) {
    size_t slot = bender_slab_classes[cls];
    void *mem = bender_native_young_bump(&req->young_top[cls], slot);
    (void) size; /* read only by the BENDER_ALLOC_COUNT hook */
    if (BENDER_NA_UNLIKELY(NULL == mem)) return NULL;
    BENDER_SLAB_UNPOISON(mem, slot);
#ifdef BENDER_ALLOC_COUNT
    BENDER_WORK_ALLOC(type, size);
#endif
    bender_young_charge(req, slot, charge);
    bender_native_young_header(mem, (int32_t) type);
    return mem;
}

#endif
