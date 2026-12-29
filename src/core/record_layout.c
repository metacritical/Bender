/* AI-authored: C-layout engine shared by ffi/defstruct (now) and GC records
 * (later; docs/internals/records-design.md section 11). The walk is the one
 * ffi/defstruct used to do in boot.ben, moved to C so both forms share it.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "record_layout.h"
#include "util.h"
#endif

/* Layouts larger than this are refused: offsets travel as Bender numbers
 * and ffi descriptors store uint32 sizes. */
#define BENDER_LAYOUT_MAX ((size_t) INT32_MAX)

int bender_layout_compute(const BenderLayoutField *fields, int32_t n,
                          size_t *offsets, size_t *size, size_t *align) {
    size_t cur = 0;
    size_t maxalign = 1;
    if (n < 0) return -1;
    for (int32_t i = 0; i < n; i++) {
        size_t al = fields[i].align;
        size_t sz = fields[i].size;
        if (al == 0 || al > BENDER_LAYOUT_MAX || sz > BENDER_LAYOUT_MAX) return -1;
        if (al > maxalign) maxalign = al;
        cur += (al - (cur % al)) % al;
        offsets[i] = cur;
        cur += sz;
        if (cur > BENDER_LAYOUT_MAX) return -1;
    }
    cur += (maxalign - (cur % maxalign)) % maxalign;
    if (cur > BENDER_LAYOUT_MAX) return -1;
    *size = cur;
    *align = maxalign;
    return 0;
}

#ifdef BENDER_FFI

BENDER_CORE_FN(cfun_ffi_layout,
               "(ffi/layout & ffi-types)",
               "Compute the C layout of a struct whose fields have the given "
               "ffi types, in order, with natural alignment (no packing). "
               "Returns `{:offsets [byte offsets...] :size bytes :align bytes}`. "
               "`ffi/defstruct` uses this; the result matches `ffi/struct` for "
               "the same unpacked field types.") {
    bender_arity(argc, 0, -1);
    BenderLayoutField *fields = bender_smalloc(sizeof(BenderLayoutField) * (size_t)(argc > 0 ? argc : 1));
    size_t *offsets = bender_smalloc(sizeof(size_t) * (size_t)(argc > 0 ? argc : 1));
    for (int32_t i = 0; i < argc; i++) {
        bender_ffi_type_layout(argv[i], &fields[i].size, &fields[i].align);
    }
    size_t size = 0, align = 1;
    if (bender_layout_compute(fields, argc, offsets, &size, &align)) {
        bender_sfree(fields);
        bender_sfree(offsets);
        bender_panic("ffi/layout: field type has zero alignment or layout is too large");
    }
    Bender *offv = bender_tuple_begin(argc);
    for (int32_t i = 0; i < argc; i++) {
        offv[i] = bender_wrap_number((double) offsets[i]);
    }
    bender_sfree(fields);
    bender_sfree(offsets);
    BenderKV *st = bender_struct_begin(3);
    bender_struct_put(st, bender_ckeywordv("offsets"), bender_wrap_tuple(bender_tuple_end(offv)));
    bender_struct_put(st, bender_ckeywordv("size"), bender_wrap_number((double) size));
    bender_struct_put(st, bender_ckeywordv("align"), bender_wrap_number((double) align));
    return bender_wrap_struct(bender_struct_end(st));
}

void bender_lib_record_layout(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("ffi/layout", cfun_ffi_layout),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}

#endif
