/* AI-authored: record-aware slow paths of the abstract accessors
 * (docs/internals/records-design.md section 4). Ordinary abstracts never
 * get here: bender_abstract_type/size (bender.h) take the inline path when
 * the int32 before the payload (record_guard) is zero. A GC record's type
 * comes from the process-global registry by its id, ((uint32_t) gc.flags)
 * >> 16 (record_registry.c). An id with no descriptor (a forged or corrupt
 * header) resolves to the "core/record" wire type, which has no instance
 * hooks and matches no other abstract type, so it can never pass an
 * abstract type check.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "gc.h"
#include "record.h"
#endif

const BenderAbstractType *bender_abstract_type_slow(const void *abstract) {
    if (bender_abstract_is_record(abstract)) {
        const BenderRecordType *d = bender_record_desc(abstract);
        return d ? &d->atype : &bender_record_wire_type;
    }
    /* A nonzero guard on an ordinary abstract would be a corrupted header;
     * keep the historical reading. */
    return bender_abstract_head(abstract)->type;
}

size_t bender_abstract_size_slow(const void *abstract) {
    if (bender_abstract_is_record(abstract)) {
        const BenderRecordType *d = bender_record_desc(abstract);
        return d ? d->size : 0;
    }
    return bender_abstract_head(abstract)->size;
}
