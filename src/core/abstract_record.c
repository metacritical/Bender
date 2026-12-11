/* AI-authored: record-aware slow paths of the abstract accessors
 * (docs/internals/records-design.md section 4, step 3). Ordinary
 * abstracts never get here: bender_abstract_type/size (bender.h) take the
 * inline path when the int32 before the payload (record_guard) is zero.
 * GC records are not allocated yet; until the record registry exists
 * (step 4) every record id resolves to one placeholder type that matches
 * no other abstract type and has no hooks, so a forged or future record
 * can never pass an abstract type check.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "gc.h"
#endif

static const BenderAbstractType bender_record_placeholder_type = {
    "core/record",
    BENDER_ATEND_NAME
};

/* Step 4 replaces the placeholder with a registry lookup by the record
 * type id, ((uint32_t) gc.flags) >> 16. */
const BenderAbstractType *bender_abstract_type_slow(const void *abstract) {
    if (bender_abstract_is_record(abstract)) return &bender_record_placeholder_type;
    /* A nonzero guard on an ordinary abstract would be a corrupted header;
     * keep the historical reading. */
    return bender_abstract_head(abstract)->type;
}

size_t bender_abstract_size_slow(const void *abstract) {
    if (bender_abstract_is_record(abstract)) return 0; /* placeholder: no payload */
    return bender_abstract_head(abstract)->size;
}
