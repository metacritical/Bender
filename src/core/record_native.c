/* AI-authored (records step 9; docs/internals/records-step9-design.md
 * sections 1.3 and 2.2): the runtime side of native record static site
 * tables and keyed constructors. Generated code includes
 * src/include/bender-native-record.h; native_init binds every record type
 * of the program once, before any native code is reachable, and generated
 * field sites compare an object's masked header word against the bound
 * guard words. Appended at the end of the amalgamation (no earlier code
 * moves). SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "gc_fast.h"
#include "state.h"
#include "tvec.h"
#include "record.h"
#endif

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include "tvec_layout.h"
#include "num_kind.h"
#include "record_fast.h"
#include <bender-native-record.h>

/* The guard mask keeps only the type id and the memory type: every mutable
 * GC header bit must lie outside it, or a promoted, aged, remembered or
 * isolated record would miss (or an epoch change would). */
#define RECORD_NATIVE_MUTABLE_BITS (BENDER_MEM_YOUNG | BENDER_MEM_DISABLED | \
        BENDER_MEM_ISOLATED | BENDER_MEM_EPOCH_MASK | BENDER_MEM_OLD | \
        BENDER_MEM_REMEMBERED | BENDER_MEM_AGED)
_Static_assert((BENDER_RECORD_GUARD_MASK & (uint32_t) RECORD_NATIVE_MUTABLE_BITS) == 0,
               "record guard mask must exclude every mutable GC header bit");
_Static_assert((BENDER_RECORD_MEMTYPE & ~BENDER_GC_TYPE_MASK) == 0,
               "the record memory type must fit BENDER_GC_TYPE_MASK");
_Static_assert(BENDER_MEMORY_RECORD == BENDER_RECORD_MEMTYPE,
               "record memory type mismatch");
_Static_assert((BENDER_RECORD_GUARD_NONE & BENDER_RECORD_GUARD_MASK) != BENDER_RECORD_GUARD_NONE,
               "the refused guard word must never equal a masked header word");
_Static_assert(BENDER_RECORD_KIND_VALUE == 10 && TV_F64 == 9 && TV_U8 == 0,
               "record field kind numbering is part of the generated-code ABI");

#ifdef BENDER_TEST_RECORD_SLOW
#define RECORD_NATIVE_DISABLED 1
#else
#define RECORD_NATIVE_DISABLED 0
#endif

static uint32_t record_native_refuse(const void **desc_out, int32_t *large_out) {
    if (desc_out) *desc_out = NULL;
    if (large_out) *large_out = 0;
    return BENDER_RECORD_GUARD_NONE;
}

BENDER_API uint32_t bender_record_native_bind(const char *module, const char *name,
        int32_t nfields, const char *const *field_names, const uint8_t *kinds,
        const uint32_t *expect_offsets, uint32_t expect_size,
        const void **desc_out, int32_t *large_out) {
    if (RECORD_NATIVE_DISABLED || NULL == module || NULL == name ||
            nfields < 0 || nfields > BENDER_RECORD_MAX_FIELDS ||
            (nfields > 0 && (NULL == field_names || NULL == kinds || NULL == expect_offsets)))
        return record_native_refuse(desc_out, large_out);
    size_t *lens = NULL;
    if (nfields > 0) {
        lens = malloc(sizeof(size_t) * (size_t) nfields);
        if (NULL == lens) return record_native_refuse(desc_out, large_out);
        for (int32_t i = 0; i < nfields; i++) {
            if (NULL == field_names[i]) {
                free(lens);
                return record_native_refuse(desc_out, large_out);
            }
            lens[i] = strlen(field_names[i]);
        }
    }
    const char *err = NULL;
    const BenderRecordType *d = bender_record_intern(module, strlen(module), name, strlen(name),
                                nfields, field_names, lens, kinds, &err);
    free(lens);
    if (NULL == d || d->size != expect_size || d->nfields != nfields)
        return record_native_refuse(desc_out, large_out);
    for (int32_t i = 0; i < nfields; i++) {
        if (d->offsets[i] != expect_offsets[i] || d->kinds[i] != kinds[i])
            return record_native_refuse(desc_out, large_out);
    }
    if (desc_out) *desc_out = d;
    if (large_out) *large_out = d->slab_class < 0;
    return (d->id << 16) | (uint32_t) BENDER_RECORD_MEMTYPE;
}

BENDER_API const void *bender_record_native_type_desc(Bender callee) {
    if (RECORD_NATIVE_DISABLED || !bender_checktype(callee, BENDER_ABSTRACT)) return NULL;
    return bender_record_type_unwrap(callee);
}

BENDER_API void bender_record_native_barrier(void *payload, Bender value) {
    const BenderRecordType *d = bender_record_desc(payload);
    if (NULL != d) bender_record_barrier(d, payload, value);
}

BENDER_API int bender_record_native_store_ref(void *payload, uint32_t off, Bender value) {
    if (!bender_gc_value_immediate(value) && bender_vm.heap_strict_live) return 0;
    memcpy((char *) payload + off, &value, sizeof(Bender));
    bender_record_native_barrier(payload, value);
    return 1;
}
