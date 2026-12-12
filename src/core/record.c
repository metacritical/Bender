/* AI-authored: GC record instances and their abstract hooks
 * (docs/internals/records-design.md sections 4, 6 and 8). Construction
 * validates and converts every argument before allocating, so no
 * partially initialised record ever exists; it then takes the inline bump
 * path with the descriptor's cached slab class. Every :value store into an
 * existing record runs the write barrier after the store; numeric stores
 * never do. Numeric conversions are num_kind.h's, shared with tvec.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_fast.h"
#include "gc_alloc_fast.h"
#include "state.h"
#include "record.h"
#endif

#include <string.h>
#include <math.h>
#include <float.h>
#include <stdio.h>
#include "tvec_layout.h"
#include "num_kind.h"

#define RECORD_HEADER(payload) ((void *)((char *)(payload) - sizeof(BenderGCObject)))

/* The write barrier for a :value store into an existing record, after the
 * store. A record on the malloc-large path has no slab page, where
 * bender_gc_barrier stops after its strict-export check; its owner-0
 * cross-fiber edge is recorded by gc_record.c. Test hook (mutant build,
 * test-record-gc-mutant): BENDER_TEST_RECORD_NO_BARRIER drops both. */
static void record_barrier(const BenderRecordType *d, void *payload, Bender v) {
#ifdef BENDER_TEST_RECORD_NO_BARRIER
    (void) d; (void) payload; (void) v;
#else
    bender_gc_barrier_value(RECORD_HEADER(payload), v);
    if (d->slab_class < 0) bender_record_barrier_large(RECORD_HEADER(payload), v);
#endif
}

int bender_record_check(Bender x) {
    return bender_checktype(x, BENDER_ABSTRACT) &&
           bender_abstract_is_record(bender_unwrap_abstract(x)) &&
           NULL != bender_record_desc(bender_unwrap_abstract(x));
}

/* ---- allocation ---- */

static void *record_gcalloc(const BenderRecordType *d) {
    size_t size = d->obj_size;
    void *mem = NULL;
#ifdef BENDER_NATIVE_V2_TEST
    bender_native_v2_test_effect();
#endif
    /* As bender_gcalloc_inline_charge, with the cached class: charge the
     * real object size (records have no external storage). */
    if (d->slab_class >= 0 && !BENDER_WORK_COUNTING_FAST())
        mem = bender_gcalloc_fast_class_charge(BENDER_MEMORY_RECORD, d->slab_class, size, size);
    if (NULL == mem) mem = bender_gcalloc_slow_charge(BENDER_MEMORY_RECORD, size, size);
    BenderGCObject *h = mem;
    h->flags = (int32_t)((uint32_t) h->flags | (d->id << 16));
    void *payload = (char *) mem + sizeof(BenderGCObject);
    memset(payload, 0, d->size);
    return payload;
}

void *bender_record_alloc(const BenderRecordType *d) {
    void *payload = record_gcalloc(d);
    for (int32_t i = 0; i < d->nrefs; i++) {
        Bender nil = bender_wrap_nil();
        memcpy((char *) payload + d->ref_offsets[i], &nil, sizeof(Bender));
    }
    return payload;
}

static const char *record_store_error(int status) {
    switch (status) {
        case NUM_KIND_EXPECTED_NUMBER: return "expected number";
        case NUM_KIND_EXPECTED_EXACT_INTEGER: return "expected exact integer";
        case NUM_KIND_EXPECTED_INTEGER: return "expected integer";
        default: return "integer out of range";
    }
}

static void record_numeric_panic(const BenderRecordType *d, int32_t i, int status, Bender v) {
    bender_panicf("record %s: field :%s (%s): %s, got %v", d->name, d->field_names[i],
                  bender_record_kind_name(d->kinds[i]), record_store_error(status), v);
}

Bender bender_record_new(const BenderRecordType *d, int32_t argc, const Bender *argv) {
    bender_fixarity(argc, d->nfields);
    /* Validate every numeric argument first (a scratch store has the exact
     * rules of the real one), so a conversion error raises before any
     * allocation. */
    if (d->nrefs != d->nfields) {
        for (int32_t i = 0; i < d->nfields; i++) {
            if (d->kinds[i] == BENDER_RECORD_KIND_VALUE) continue;
            union { uint64_t u; double f; } scratch;
            int status = num_kind_store(d->kinds[i], &scratch, 0, argv[i]);
            if (status) record_numeric_panic(d, i, status, argv[i]);
        }
    }
    void *payload = record_gcalloc(d);
    /* Birth stores need no barrier (bender_array_n): the object is new. */
    for (int32_t i = 0; i < d->nfields; i++) {
        char *slot = (char *) payload + d->offsets[i];
        if (d->kinds[i] == BENDER_RECORD_KIND_VALUE) memcpy(slot, &argv[i], sizeof(Bender));
        else (void) num_kind_store(d->kinds[i], slot, 0, argv[i]);
    }
    /* Except a large record: it counts as old and shared from birth, so
     * its young owned values need the owner-0 record (gc_record.c) under
     * narrow scoped marking (BENDER_GC_SCOPED_FULLROOTS=0). */
#ifndef BENDER_TEST_RECORD_NO_BARRIER
    if (d->slab_class < 0) {
        for (int32_t i = 0; i < d->nrefs; i++) {
            Bender v;
            memcpy(&v, (char *) payload + d->ref_offsets[i], sizeof(Bender));
            bender_record_barrier_large(RECORD_HEADER(payload), v);
        }
    }
#endif
    return bender_wrap_abstract(payload);
}

/* ---- field access ---- */

int32_t bender_record_field_index(const BenderRecordType *d, Bender key) {
    if (!bender_checktype(key, BENDER_KEYWORD)) return -1;
    const uint8_t *k = bender_unwrap_keyword(key);
    uint32_t len = (uint32_t) bender_string_length(k);
    for (int32_t i = 0; i < d->nfields; i++) {
        if (d->field_lens[i] == len && !memcmp(d->field_names[i], k, len)) return i;
    }
    return -1;
}

Bender bender_record_load(const BenderRecordType *d, const void *payload, int32_t i) {
    const char *slot = (const char *) payload + d->offsets[i];
    Bender out;
    if (d->kinds[i] == BENDER_RECORD_KIND_VALUE) {
        memcpy(&out, slot, sizeof(Bender));
        return out;
    }
    if (!num_kind_load(d->kinds[i], slot, 0, &out))
        bender_panicf("record %s: field :%s (%s) exceeds 2^53; cannot represent exactly as a number",
                      d->name, d->field_names[i], bender_record_kind_name(d->kinds[i]));
    return out;
}

void bender_record_store(const BenderRecordType *d, void *payload, int32_t i, Bender v) {
    char *slot = (char *) payload + d->offsets[i];
    if (d->kinds[i] == BENDER_RECORD_KIND_VALUE) {
        memcpy(slot, &v, sizeof(Bender));
        record_barrier(d, payload, v);
        return;
    }
    int status = num_kind_store(d->kinds[i], slot, 0, v);
    if (status) record_numeric_panic(d, i, status, v);
}

/* ---- instance hooks (installed per descriptor) ---- */

static int record_get(void *p, Bender key, Bender *out) {
    const BenderRecordType *d = bender_record_desc(p);
    int32_t i = bender_record_field_index(d, key);
    if (i < 0) return 0;
    *out = bender_record_load(d, p, i);
    return 1;
}

static void record_put(void *p, Bender key, Bender value) {
    const BenderRecordType *d = bender_record_desc(p);
    int32_t i = bender_record_field_index(d, key);
    if (i < 0) bender_panicf("record %s: unknown field %v", d->name, key);
    bender_record_store(d, p, i, value);
}

static Bender record_next(void *p, Bender key) {
    const BenderRecordType *d = bender_record_desc(p);
    int32_t i = 0;
    if (!bender_checktype(key, BENDER_NIL)) {
        i = bender_record_field_index(d, key);
        if (i < 0) return bender_wrap_nil();
        i++;
    }
    if (i >= d->nfields) return bender_wrap_nil();
    return bender_keywordv((const uint8_t *) d->field_names[i], (int32_t) d->field_lens[i]);
}

static size_t record_length(void *p, size_t len) {
    (void) len;
    return (size_t) bender_record_desc(p)->nfields;
}

static Bender record_call(void *p, int32_t argc, Bender *argv) {
    bender_arity(argc, 1, 2);
    Bender out;
    if (record_get(p, argv[0], &out)) return out;
    return argc == 2 ? argv[1] : bender_wrap_nil();
}

/* "<title 0x...>", the address format of every abstract description
 * (pp.c string_description_b), portable (no %p). */
static void record_push_address(BenderBuffer *buf, const char *title, const void *ptr) {
    char s[96];
#if defined(BENDER_NANBOX_64)
    int digits = 12;
#else
    int digits = (int)(2 * sizeof(void *));
#endif
    snprintf(s, sizeof s, "<%.32s 0x%0*llX>", title, digits,
             (unsigned long long)(uintptr_t) ptr);
    bender_buffer_push_cstring(buf, s);
}

/* A numeric field as text: exact digits for 64-bit integers beyond the
 * +-2^53 that a number can carry, the loaded number otherwise. */
void bender_record_describe_numeric(BenderBuffer *buf, const BenderRecordType *d,
                                    const void *payload, int32_t i) {
    const char *slot = (const char *) payload + d->offsets[i];
    Bender n;
    if (num_kind_load(d->kinds[i], slot, 0, &n)) {
        bender_description_b(buf, n);
        return;
    }
    char s[32];
    if (d->kinds[i] == TV_U64) {
        uint64_t u;
        memcpy(&u, slot, 8);
        snprintf(s, sizeof s, "%llu", (unsigned long long) u);
    } else {
        int64_t v;
        memcpy(&v, slot, 8);
        snprintf(s, sizeof s, "%lld", (long long) v);
    }
    bender_buffer_push_cstring(buf, s);
}

/* One level only: a nested record or container prints as <Name 0x...>, so
 * a deep tree never prints recursively (pp/%m recurse with depth limits
 * instead, pp_record.h). */
static void record_tostring(void *p, BenderBuffer *buf) {
    const BenderRecordType *d = bender_record_desc(p);
    for (int32_t i = 0; i < d->nfields; i++) {
        if (i) bender_buffer_push_u8(buf, ' ');
        bender_buffer_push_u8(buf, ':');
        bender_buffer_push_bytes(buf, (const uint8_t *) d->field_names[i], (int32_t) d->field_lens[i]);
        bender_buffer_push_u8(buf, ' ');
        if (d->kinds[i] != BENDER_RECORD_KIND_VALUE) {
            bender_record_describe_numeric(buf, d, p, i);
            continue;
        }
        Bender v;
        memcpy(&v, (const char *) p + d->offsets[i], sizeof(Bender));
        switch (bender_type(v)) {
            case BENDER_ABSTRACT:
                record_push_address(buf, bender_abstract_type(bender_unwrap_abstract(v))->name,
                                    bender_unwrap_abstract(v));
                break;
            case BENDER_ARRAY:
            case BENDER_TABLE:
            case BENDER_TUPLE:
            case BENDER_STRUCT:
            case BENDER_FIBER:
            case BENDER_FUNCTION:
                record_push_address(buf, bender_type_names[bender_type(v)], bender_unwrap_pointer(v));
                break;
            default:
                bender_description_b(buf, v);
                break;
        }
    }
}

/* Installed on each new descriptor by the registry, under its lock. */
void bender_record_init_atype(BenderRecordType *d) {
    memset(&d->atype, 0, sizeof(d->atype));
    d->atype.name = d->name;
    d->atype.get = record_get;
    d->atype.put = record_put;
    d->atype.marshal = bender_record_marshal;
    d->atype.tostring = record_tostring;
    d->atype.next = record_next;
    d->atype.call = record_call;
    d->atype.length = record_length;
}

/* ---- the "core/record" wire and placeholder type ---- */

const BenderAbstractType bender_record_wire_type = {
    "core/record",
    NULL, NULL, NULL, NULL, NULL,
    bender_record_unmarshal,
    BENDER_ATEND_UNMARSHAL
};

/* ---- type objects (core/record-type, canonical per VM) ---- */

typedef struct {
    const BenderRecordType *desc;
    Bender fields; /* tuple of field keywords */
} RecordTypeObject;

static int record_type_gcmark(void *p, size_t len) {
    (void) len;
    bender_mark(((RecordTypeObject *) p)->fields);
    return 0;
}

static Bender record_type_call(void *p, int32_t argc, Bender *argv) {
    return bender_record_new(((RecordTypeObject *) p)->desc, argc, argv);
}

/* "Name [f1 f2 :f64 ...]", the defrecord spelling. */
static void record_type_tostring(void *p, BenderBuffer *buf) {
    const BenderRecordType *d = ((RecordTypeObject *) p)->desc;
    bender_buffer_push_cstring(buf, d->name);
    bender_buffer_push_cstring(buf, " [");
    for (int32_t i = 0; i < d->nfields; i++) {
        if (i) bender_buffer_push_u8(buf, ' ');
        bender_buffer_push_bytes(buf, (const uint8_t *) d->field_names[i], (int32_t) d->field_lens[i]);
        if (d->kinds[i] != BENDER_RECORD_KIND_VALUE) {
            bender_buffer_push_cstring(buf, " :");
            bender_buffer_push_cstring(buf, bender_record_kind_name(d->kinds[i]));
        }
    }
    bender_buffer_push_u8(buf, ']');
}

const BenderAbstractType bender_record_type_type = {
    "core/record-type",
    NULL,
    record_type_gcmark,
    NULL,
    NULL,
    bender_record_type_marshal,
    bender_record_type_unmarshal,
    record_type_tostring,
    NULL,
    NULL,
    NULL,
    record_type_call,
    BENDER_ATEND_CALL
};

/* The canonical type object belongs to the VM, not to whichever fiber
 * asks first: that may be a strict (isolated-heap) process, whose objects
 * must never reach the shared record_types table, and must not become
 * what every other fiber binds. So the table, the type object and its
 * fields tuple are host births (no running fiber, no attribution
 * override: owner 0, global heap lists, no isolated bit), exactly as
 * marsh_native_original.c builds VM-level objects. Nothing here can
 * panic short of out-of-memory, and allocation never collects, so
 * detaching the running fiber cannot hide its stack from a collector.
 * A strict process only reads the shared type object (an import). */
static Bender record_type_value_host(const BenderRecordType *d, Bender key);
Bender bender_record_type_value(const BenderRecordType *d) {
    Bender key = bender_wrap_number((double) d->id);
    if (NULL != bender_vm.record_types) {
        Bender found = bender_table_get(bender_vm.record_types, key);
        if (!bender_checktype(found, BENDER_NIL)) return found;
    }
    BenderFiber *fiber = bender_vm.fiber;
    BenderFiber *ctx = bender_vm.gc_alloc_ctx;
    bender_vm.fiber = NULL;
    bender_vm.gc_alloc_ctx = NULL;
    Bender value = record_type_value_host(d, key);
    bender_vm.fiber = fiber;
    bender_vm.gc_alloc_ctx = ctx;
    return value;
}
static Bender record_type_value_host(const BenderRecordType *d, Bender key) {
    if (NULL == bender_vm.record_types) {
        bender_vm.record_types = bender_table(4);
        bender_gcroot(bender_wrap_table(bender_vm.record_types));
    }
    Bender *kw = bender_tuple_begin(d->nfields);
    for (int32_t i = 0; i < d->nfields; i++)
        kw[i] = bender_keywordv((const uint8_t *) d->field_names[i], (int32_t) d->field_lens[i]);
    Bender fields = bender_wrap_tuple(bender_tuple_end(kw));
    RecordTypeObject *o = bender_abstract(&bender_record_type_type, sizeof(RecordTypeObject));
    o->desc = d;
    o->fields = fields;
    Bender value = bender_wrap_abstract(o);
    bender_table_put(bender_vm.record_types, key, value);
    return value;
}

const BenderRecordType *bender_record_type_unwrap(Bender x) {
    RecordTypeObject *o = bender_checkabstract(x, &bender_record_type_type);
    return o ? o->desc : NULL;
}

Bender bender_record_type_fields(const BenderRecordType *d) {
    RecordTypeObject *o = bender_unwrap_abstract(bender_record_type_value(d));
    return o->fields;
}
