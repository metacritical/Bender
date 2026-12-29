/* AI-authored (records step 9, C4; docs/internals/records-step9-design.md
 * section 1.4): the GC side of the inline young record birth that generated
 * keyed constructors use (bender_native_young_record, bender-native-alloc.h).
 * The GC owns the header policy, so a change to birth rules (G1 Step 5's
 * birth state, a new header bit) changes this one function: the shape below
 * reproduces exactly what bender_record_new's allocation (record.c,
 * record_gcalloc -> bender_gcalloc_fast_class_charge -> the young branch,
 * bender_young_alloc_fast) builds and charges. Whether an inline birth may
 * happen at all (work counters, poisoning, construction overrides, a fiber
 * without a young cursor) is decided at native entry, where NfCtx.ytop is
 * NULL in every such case. Appended at the end of the amalgamation.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_young.h"
#include "record.h"
#include <bender-native-alloc.h>
#endif

#include <stddef.h>

_Static_assert(sizeof(BenderGCObject) % 8 == 0, "record payloads follow an 8-aligned header");
_Static_assert(BENDER_NA_MEM_YOUNG == BENDER_MEM_YOUNG, "young header bit mismatch");

BENDER_API void bender_native_young_record_shape(const void *desc, BenderNativeYoungShape *out) {
    const BenderRecordType *d = (const BenderRecordType *) desc;
    out->cls = -1;
    out->slot = 0;
    out->charge = 0;
    out->flags = 0;
    out->size = 0;
#if BENDER_GC_YOUNG
    if (NULL == d || d->slab_class < 0 || !bender_young_type_ok(BENDER_MEMORY_RECORD)) return;
    size_t slot = bender_slab_classes[d->slab_class];
    /* record_gcalloc charges the object size; a young birth credits the
     * rest of the slot (bender_young_charge). */
    if (d->obj_size > slot) return;
    out->slot = (uint32_t) slot;
    out->charge = d->obj_size;
    /* bender_young_alloc_fast's header (type | young, added by
     * bender_native_young_header) plus record_gcalloc's type id. */
    out->flags = (int32_t) ((uint32_t) BENDER_MEMORY_RECORD | (d->id << 16));
    out->size = d->size;
    out->cls = d->slab_class;
#else
    (void) d;
#endif
}
