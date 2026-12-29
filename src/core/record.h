/* AI-authored: GC-managed C-layout records (docs/internals/records-design.md,
 * steps 4-6). A record is a bare BenderGCObject (memory type
 * BENDER_MEMORY_RECORD, the record type id in flags bits 16..31) followed by
 * a C-layout payload; the Bender value is an abstract pointing at the
 * payload. Descriptors are process-global and immortal; the type object a
 * program sees (`core/record-type`) is a per-VM abstract, canonical per VM.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_RECORD_H
#define BENDER_RECORD_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif
#include <stddef.h>
#include <stdint.h>

/* Field kinds: 0..9 are the typed-vector kinds (TV_U8 .. TV_F64,
 * tvec_layout.h), so numeric fields share num_kind.h's conversions. */
#define BENDER_RECORD_KIND_VALUE 10
#define BENDER_RECORD_NKINDS 11

/* Limits. They bound untrusted marshal input as well as defrecord. The
 * payload limit keeps every offset in a uint16_t ref_offsets entry. */
#define BENDER_RECORD_MAX_FIELDS 1024
#define BENDER_RECORD_MAX_PAYLOAD 65528u
#define BENDER_RECORD_MAX_NAME 1024
#define BENDER_RECORD_MAX_MODULE 4096
#define BENDER_RECORD_MAX_TYPES 65535u
/* Untrusted marshal data may create at most this many new types per
 * process, and never the last BENDER_RECORD_RESERVED_TYPES ids. */
#define BENDER_RECORD_MAX_WIRE_TYPES 16384u
#define BENDER_RECORD_RESERVED_TYPES 4096u
/* Payloads up to this size are marked through the refmap word bitmap
 * (bit i: a :value at payload offset 8*i); larger ones through
 * ref_offsets. :value fields are always 8-byte aligned. */
#define BENDER_RECORD_REFMAP_BYTES 512u

typedef struct BenderRecordType BenderRecordType;
struct BenderRecordType {
    /* Instance vtable. atype.name is `name`, so (type r) is :Name. */
    BenderAbstractType atype;
    uint32_t id;              /* 1..65535 */
    int32_t nfields;
    uint32_t size;            /* payload bytes */
    uint32_t align;           /* payload alignment (<= 8) */
    uint32_t obj_size;        /* sizeof(BenderGCObject) + size */
    int32_t slab_class;       /* cached slab class; -1: malloc-large path */
    const char *module;       /* defining module ("" when none) */
    const char *name;
    const char *const *field_names;
    const uint32_t *field_lens;
    const uint8_t *kinds;
    const uint32_t *offsets;
    uint64_t refmap;          /* valid when size <= BENDER_RECORD_REFMAP_BYTES */
    int32_t nrefs;
    const uint16_t *ref_offsets; /* every :value offset, declaration order */
    uint32_t hash;            /* structural key hash */
    BenderRecordType *bucket_next;
    /* Field lookup for the VM and native fast paths (record_fast.h), built
     * at registration by bender_record_build_lookup. field_hashes[i] is
     * bender_string_calchash of field i's name, the hash a keyword carries
     * in its string head. lookup (when not NULL) is a perfect hash:
     * lookup[(h >> lookup_shift) & lookup_mask] is 1 + the only field index
     * whose hash lands there, or 0. A NULL field_hashes (out of memory)
     * disables the fast paths for this type; a NULL lookup means a linear
     * scan of field_hashes. */
    const uint32_t *field_hashes;
    const uint16_t *lookup;
    uint32_t lookup_mask;
    uint32_t lookup_shift;
};

/* ---- Registry (record_registry.c) ---- */

/* Lock-free id -> descriptor lookup: 256 chunks of 256 entries. A chunk is
 * allocated under the registry lock before any of its ids is published;
 * ids reach other threads only through marshal, which re-interns under
 * the lock. These plain reads rely on that lock-ordered handoff (no
 * atomics, records-design.md section 12): any future path that shares raw
 * ids or descriptors between threads must use release/acquire. */
extern BenderRecordType **bender_record_chunks[256];

static BENDER_HDR_INLINE const BenderRecordType *bender_record_type_by_id(uint32_t id) {
    BenderRecordType **chunk;
    if (id == 0 || id > BENDER_RECORD_MAX_TYPES) return NULL;
    chunk = bender_record_chunks[id >> 8];
    return chunk ? chunk[id & 0xFF] : NULL;
}

/* A record's type id, from the gc.flags word just before the payload. */
static BENDER_HDR_INLINE uint32_t bender_record_id(const void *payload) {
    return ((uint32_t) bender_abstract_guard_word(payload)) >> 16;
}

static BENDER_HDR_INLINE const BenderRecordType *bender_record_desc(const void *payload) {
    return bender_record_type_by_id(bender_record_id(payload));
}

/* Structural interning: (module, name, field names, kinds). Validates its
 * input (it is reachable from untrusted marshal data); on failure returns
 * NULL and sets *err to a static message. Never panics, never allocates
 * GC memory. */
const BenderRecordType *bender_record_intern(const char *module, size_t module_len,
        const char *name, size_t name_len, int32_t nfields,
        const char *const *field_names, const size_t *field_lens,
        const uint8_t *kinds, const char **err);

/* As bender_record_intern, for keys read from marshal data: new types are
 * bounded (BENDER_RECORD_MAX_WIRE_TYPES, BENDER_RECORD_RESERVED_TYPES). */
const BenderRecordType *bender_record_intern_wire(const char *module, size_t module_len,
        const char *name, size_t name_len, int32_t nfields,
        const char *const *field_names, const size_t *field_lens,
        const uint8_t *kinds, const char **err);

/* Kind keyword name ("value", "u8", ...) and lookup by name; -1 if unknown. */
const char *bender_record_kind_name(int kind);
int bender_record_kind_from_name(const uint8_t *s, int32_t len);

/* ---- Records (record.c) ---- */

/* The wire / placeholder type "core/record": the type of an unknown record
 * id (never matches another abstract type) and the marshal registry entry
 * whose unmarshal hook rebuilds records. */
extern const BenderAbstractType bender_record_wire_type;
extern const BenderAbstractType bender_record_type_type; /* core/record-type */

/* Is x a GC record value? */
int bender_record_check(Bender x);
/* Construct: arity-checked, every argument validated before allocation. */
Bender bender_record_new(const BenderRecordType *desc, int32_t argc, const Bender *argv);
/* Allocate with :value fields nil and numeric fields zero (unmarshal). */
void *bender_record_alloc(const BenderRecordType *desc);
/* Field index of a keyword key, or -1. */
int32_t bender_record_field_index(const BenderRecordType *desc, Bender key);
/* Load field i; panics for a 64-bit integer outside +-2^53. */
Bender bender_record_load(const BenderRecordType *desc, const void *payload, int32_t i);
/* Numeric field i as text (exact digits for 64-bit integers past 2^53). */
void bender_record_describe_numeric(BenderBuffer *buf, const BenderRecordType *desc,
                                    const void *payload, int32_t i);
/* Store into field i with tvec conversion rules and the write barrier. */
void bender_record_store(const BenderRecordType *desc, void *payload, int32_t i, Bender v);
/* The canonical per-VM type object for a descriptor. */
Bender bender_record_type_value(const BenderRecordType *desc);
/* The descriptor behind a type object, or NULL. */
const BenderRecordType *bender_record_type_unwrap(Bender x);
/* Field keywords (tuple) of a type object's descriptor. */
Bender bender_record_type_fields(const BenderRecordType *desc);
void bender_lib_record(BenderTable *env);

/* ---- Fast paths (record_fast.c, record_fast.h) ---- */
/* Fill field_hashes and the perfect-hash lookup of a new descriptor (under
 * the registry lock, before publication). Out of memory leaves the fast
 * paths off for that type; never fails otherwise. */
void bender_record_build_lookup(BenderRecordType *d);
/* VM probes at GET/IN/PUT and the one-argument call superinstructions:
 * typed vectors first, then records. 1: done (*out set / stored, barrier
 * run); 0: nothing happened, take the generic path. Never raise, allocate
 * GC memory or call Bender code. */
int bender_abstract_fast_get(Bender x, Bender key, Bender *out);
int bender_abstract_fast_put(Bender x, Bender key, Bender value);
/* Record only (callable records, `(n :field)`). */
int bender_record_fast_call(Bender x, Bender key, Bender *out);
/* Native N1 probes (tools/loop-executor-record.ben): the same functions. */
BENDER_API int bender_record_native_get(Bender x, Bender key, Bender *out);
BENDER_API int bender_record_native_put(Bender x, Bender key, Bender value);
/* Native positional construction: admit (NULL = exit to the VM, which
 * raises) then new (allocates; the arguments must be GC-rooted). */
BENDER_API const void *bender_record_native_ctor_admit(Bender callee, int32_t argc,
        const Bender *argv);
BENDER_API Bender bender_record_native_ctor_new(const void *desc, int32_t argc,
        const Bender *argv);

/* ---- Marshal (record_marshal.c) ---- */
void bender_record_marshal(void *p, BenderMarshalContext *ctx);
void *bender_record_unmarshal(BenderMarshalContext *ctx);
void bender_record_type_marshal(void *p, BenderMarshalContext *ctx);
void *bender_record_type_unmarshal(BenderMarshalContext *ctx);

/* ---- GC (gc_record.c) ---- */
/* Mark a record and every :value field (bounded by bender_mark's depth
 * budget). Called from bender_mark_abstract. */
void bender_mark_record(void *payload);
/* Visit every :value slot (verifiers and the nursery oracle). */
typedef void (*BenderRecordRefFn)(void *ctx, Bender value);
void bender_record_each_ref(const void *payload, BenderRecordRefFn fn, void *ctx);
/* Write-barrier tail for a record on the malloc-large path (no slab page):
 * records the owner-0 cross-fiber edge for a young owned value. */
void bender_record_barrier_large(void *obj, Bender value);

#endif
