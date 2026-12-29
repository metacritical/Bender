/* AI-authored: marshal support for records (docs/internals/records-design.md
 * section 8, step 6). Records travel as LB_ABSTRACT under the reserved name
 * "core/record" (marsh.c), so no new lead byte exists.
 *
 * Record payload: version byte 0, the record's type object (marshalled as a
 * value, so it is written once per marshal call and referenced after
 * that), then each field in declaration order: :value fields as marshalled
 * values, numeric fields as raw little-endian bytes (as for tvec). The
 * record registers itself for reference sharing AFTER its type object and
 * BEFORE its fields, on both sides, so cycles and shared identity survive.
 *
 * Type object payload ("core/record-type"): version byte 0, then the
 * structural key: module, name, field count, and per field its name and
 * kind byte. Unmarshal validates the key as untrusted input (the registry
 * checks names, kinds, uniqueness and limits), interns it (AOT images and
 * lane messages therefore re-intern at load) and returns this VM's
 * canonical type object.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "state.h"
#include "record.h"
#endif

#include <string.h>

static const uint8_t record_kind_bytes[BENDER_RECORD_NKINDS] = {1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 0};

static void record_marshal_str(BenderMarshalContext *ctx, const char *s, size_t n) {
    bender_marshal_int(ctx, (int32_t) n);
    if (n) bender_marshal_bytes(ctx, (const uint8_t *) s, n);
}

/* Reads a length-prefixed string into scratch memory (NUL-terminated). */
static char *record_unmarshal_str(BenderMarshalContext *ctx, size_t max, size_t *len) {
    int32_t n = bender_unmarshal_int(ctx);
    if (n < 0 || (size_t) n > max) bender_panic("record: invalid name length in marshal data");
    if (n) bender_unmarshal_ensure(ctx, (size_t) n - 1);
    char *s = bender_smalloc((size_t) n + 1);
    if (n) bender_unmarshal_bytes(ctx, (uint8_t *) s, (size_t) n);
    s[n] = 0;
    *len = (size_t) n;
    return s;
}

void bender_record_type_marshal(void *p, BenderMarshalContext *ctx) {
    const BenderRecordType *d = bender_record_type_unwrap(bender_wrap_abstract(p));
    bender_marshal_abstract(ctx, p);
    bender_marshal_byte(ctx, 0);
    record_marshal_str(ctx, d->module, strlen(d->module));
    record_marshal_str(ctx, d->name, strlen(d->name));
    bender_marshal_int(ctx, d->nfields);
    for (int32_t i = 0; i < d->nfields; i++) {
        record_marshal_str(ctx, d->field_names[i], d->field_lens[i]);
        bender_marshal_byte(ctx, d->kinds[i]);
    }
}

void *bender_record_type_unmarshal(BenderMarshalContext *ctx) {
    if (bender_unmarshal_byte(ctx) != 0) bender_panic("record: unknown record type wire version");
    size_t mlen, nlen;
    char *module = record_unmarshal_str(ctx, BENDER_RECORD_MAX_MODULE, &mlen);
    char *name = record_unmarshal_str(ctx, BENDER_RECORD_MAX_NAME, &nlen);
    int32_t n = bender_unmarshal_int(ctx);
    if (n < 0 || n > BENDER_RECORD_MAX_FIELDS) bender_panic("record: invalid field count in marshal data");
    const char **names = bender_smalloc(sizeof(char *) * (size_t)(n ? n : 1));
    size_t *lens = bender_smalloc(sizeof(size_t) * (size_t)(n ? n : 1));
    uint8_t *kinds = bender_smalloc((size_t)(n ? n : 1));
    for (int32_t i = 0; i < n; i++) {
        names[i] = record_unmarshal_str(ctx, BENDER_RECORD_MAX_NAME, &lens[i]);
        kinds[i] = bender_unmarshal_byte(ctx);
    }
    const char *err = NULL;
    const BenderRecordType *d = bender_record_intern_wire(module, mlen, name, nlen, n,
                                                     names, lens, kinds, &err);
    for (int32_t i = 0; i < n; i++) bender_sfree((void *) names[i]);
    bender_sfree(names);
    bender_sfree(lens);
    bender_sfree(kinds);
    bender_sfree(module);
    bender_sfree(name);
    if (!d) bender_panicf("%s (in marshal data)", err);
    void *p = bender_unwrap_abstract(bender_record_type_value(d));
    bender_unmarshal_abstract_reuse(ctx, p);
    return p;
}

void bender_record_marshal(void *p, BenderMarshalContext *ctx) {
    const BenderRecordType *d = bender_record_desc(p);
    bender_marshal_byte(ctx, 0);
    bender_marshal_bender(ctx, bender_record_type_value(d));
    bender_marshal_abstract(ctx, p);
    for (int32_t i = 0; i < d->nfields; i++) {
        const uint8_t *slot = (const uint8_t *) p + d->offsets[i];
        if (d->kinds[i] == BENDER_RECORD_KIND_VALUE) {
            Bender v;
            memcpy(&v, slot, sizeof(Bender));
            bender_marshal_bender(ctx, v);
            continue;
        }
        uint8_t z = record_kind_bytes[d->kinds[i]];
        uint64_t raw = 0;
        switch (z) {
            case 1: raw = slot[0]; break;
            case 2: { uint16_t x; memcpy(&x, slot, 2); raw = x; break; }
            case 4: { uint32_t x; memcpy(&x, slot, 4); raw = x; break; }
            default: memcpy(&raw, slot, 8); break;
        }
        uint8_t le[8];
        for (uint8_t b = 0; b < z; b++) le[b] = (uint8_t)(raw >> (8 * b));
        bender_marshal_bytes(ctx, le, z);
    }
}

void *bender_record_unmarshal(BenderMarshalContext *ctx) {
    if (bender_unmarshal_byte(ctx) != 0) bender_panic("record: unknown record wire version");
    Bender t = bender_unmarshal_bender(ctx);
    const BenderRecordType *d = bender_record_type_unwrap(t);
    if (!d) bender_panicf("record: expected a record type in marshal data, got %v", t);
    /* Every :value field is nil and every numeric field zero before the
     * record becomes reachable through the reference table, so a cycle
     * back to it (or a panic on bad data) never sees garbage. */
    void *p = bender_record_alloc(d);
    bender_unmarshal_abstract_reuse(ctx, p);
    for (int32_t i = 0; i < d->nfields; i++) {
        uint8_t *slot = (uint8_t *) p + d->offsets[i];
        if (d->kinds[i] == BENDER_RECORD_KIND_VALUE) {
            bender_record_store(d, p, i, bender_unmarshal_bender(ctx));
            continue;
        }
        uint8_t z = record_kind_bytes[d->kinds[i]];
        uint8_t le[8];
        bender_unmarshal_bytes(ctx, le, z);
        uint64_t raw = 0;
        for (uint8_t b = 0; b < z; b++) raw |= (uint64_t) le[b] << (8 * b);
        switch (z) {
            case 1: slot[0] = (uint8_t) raw; break;
            case 2: { uint16_t x = (uint16_t) raw; memcpy(slot, &x, 2); break; }
            case 4: { uint32_t x = (uint32_t) raw; memcpy(slot, &x, 4); break; }
            default: memcpy(slot, &raw, 8); break;
        }
    }
    return p;
}
