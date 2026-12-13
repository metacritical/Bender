/* AI-authored record field fast paths (docs/internals/records-design.md
 * sections 9, 10 and 13, step 7). The one text behind both the VM probes
 * (bender_abstract_fast_get/put, bender_record_fast_call) and the native N1
 * probes (bender_record_native_get/put), all defined in record_fast.c, and
 * the write barrier of record.c's generic store, so every tier converts,
 * loads and barriers identically.
 *
 * Contract of the probes: 1 means the access is complete (the value is in
 * *out, or stored with its barrier); 0 means nothing happened and the
 * caller takes the generic path, which then raises, returns nil or stores
 * exactly as before. A probe never raises, allocates GC memory or calls
 * Bender code. Misses: non-record receivers, non-keyword keys, unknown
 * fields (get returns nil and put raises on the generic path), numeric
 * loads past +-2^53 and every rejected numeric store (no mutation: the
 * num_kind.h store checks before writing), and :value stores of a heap
 * value while a strict heap is live (the barrier may panic there, which
 * must happen at a committed PC on the generic path).
 *
 * Requires (in order): bender.h, gc_fast.h, state.h, tvec_layout.h,
 * num_kind.h, record.h. */
#ifndef BENDER_RECORD_FAST_H
#define BENDER_RECORD_FAST_H

#define BENDER_RECORD_HEADER(payload) ((void *)((char *)(payload) - sizeof(BenderGCObject)))

/* The write barrier for a :value store into an existing record, after the
 * store. A record on the malloc-large path has no slab page, where
 * bender_gc_barrier stops after its strict-export check; its owner-0
 * cross-fiber edge is recorded by gc_record.c. Test hook (mutant build,
 * test-record-gc-mutant): BENDER_TEST_RECORD_NO_BARRIER drops both. */
static inline void bender_record_barrier(const BenderRecordType *d, void *payload, Bender v) {
#ifdef BENDER_TEST_RECORD_NO_BARRIER
    (void) d; (void) payload; (void) v;
#else
    bender_gc_barrier_record_value(BENDER_RECORD_HEADER(payload), v);
    if (d->slab_class < 0) bender_record_barrier_large(BENDER_RECORD_HEADER(payload), v);
#endif
}

/* Field index of a keyword key, or -1 for a miss. Exact: the hash only
 * selects a candidate, the name bytes decide. A miss may be a real
 * unknown field or a type without a lookup; either way the generic path
 * (bender_record_field_index) gives the answer. */
static inline int32_t bender_record_fast_index(const BenderRecordType *d, Bender key) {
    if (!bender_checktype(key, BENDER_KEYWORD) || NULL == d->field_hashes) return -1;
    const uint8_t *k = bender_unwrap_keyword(key);
    uint32_t h = (uint32_t) bender_string_hash(k);
    int32_t i;
    if (NULL != d->lookup) {
        uint32_t e = d->lookup[(h >> d->lookup_shift) & d->lookup_mask];
        if (0 == e) return -1;
        i = (int32_t) e - 1;
        if (d->field_hashes[i] != h) return -1;
    } else {
        for (i = 0; i < d->nfields; i++) {
            if (d->field_hashes[i] == h) break;
        }
        if (i == d->nfields) return -1;
    }
    uint32_t len = (uint32_t) bender_string_length(k);
    if (d->field_lens[i] != len) return -1;
    const char *name = d->field_names[i];
    for (uint32_t j = 0; j < len; j++) {
        if ((uint8_t) name[j] != k[j]) return -1;
    }
    return i;
}

/* The descriptor of an abstract payload when it is a live record. */
static inline const BenderRecordType *bender_record_fast_desc(const void *p) {
    if (!bender_abstract_is_record(p)) return NULL;
    return bender_record_desc(p);
}

static inline int bender_record_fast_load(const void *p, Bender key, Bender *out) {
    const BenderRecordType *d = bender_record_fast_desc(p);
    if (NULL == d) return 0;
    int32_t i = bender_record_fast_index(d, key);
    if (i < 0) return 0;
    const char *slot = (const char *) p + d->offsets[i];
    int kind = d->kinds[i];
    if (kind == BENDER_RECORD_KIND_VALUE) {
        memcpy(out, slot, sizeof(Bender));
        return 1;
    }
    return num_kind_load(kind, slot, 0, out);
}

static inline int bender_record_fast_store(void *p, Bender key, Bender v) {
    const BenderRecordType *d = bender_record_fast_desc(p);
    if (NULL == d) return 0;
    int32_t i = bender_record_fast_index(d, key);
    if (i < 0) return 0;
    char *slot = (char *) p + d->offsets[i];
    int kind = d->kinds[i];
    if (kind == BENDER_RECORD_KIND_VALUE) {
        if (!bender_gc_value_immediate(v) && bender_vm.heap_strict_live) return 0;
        memcpy(slot, &v, sizeof(Bender));
        bender_record_barrier(d, p, v);
        return 1;
    }
    return num_kind_store(kind, slot, 0, v) == NUM_KIND_OK;
}

#endif
