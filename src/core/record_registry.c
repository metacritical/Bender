/* AI-authored: the process-global record type registry
 * (docs/internals/records-design.md section 5). Interning is structural on
 * (module, name, field names, kinds): re-evaluating an identical defrecord
 * (REPL reload, AOT image load, another lane, unmarshal) yields the same
 * descriptor; any change yields a new one, and old instances keep theirs.
 * Descriptors are immortal. Lookups by id are lock-free (record.h); the
 * intern path takes one process-wide lock (the abstract.c pattern).
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "gc_internal.h"
#include "record.h"
#include "record_layout.h"
#endif

#include <stdlib.h>
#include <string.h>

#if defined(BENDER_SINGLE_THREADED)
static void record_registry_take(void) {}
static void record_registry_drop(void) {}
#elif defined(BENDER_WINDOWS)
#include <windows.h>
static SRWLOCK record_registry_lock = SRWLOCK_INIT;
static void record_registry_take(void) { AcquireSRWLockExclusive(&record_registry_lock); }
static void record_registry_drop(void) { ReleaseSRWLockExclusive(&record_registry_lock); }
#else
#include <pthread.h>
static pthread_mutex_t record_registry_lock = PTHREAD_MUTEX_INITIALIZER;
static void record_registry_take(void) { pthread_mutex_lock(&record_registry_lock); }
static void record_registry_drop(void) { pthread_mutex_unlock(&record_registry_lock); }
#endif

BenderRecordType **bender_record_chunks[256];

#define RECORD_BUCKETS 1024
static BenderRecordType *record_buckets[RECORD_BUCKETS];
static uint32_t record_next_id = 1;

static const char *const record_kind_names[BENDER_RECORD_NKINDS] = {
    "u8", "s8", "u16", "s16", "u32", "s32", "u64", "s64", "f32", "f64", "value"
};

const char *bender_record_kind_name(int kind) {
    return (kind >= 0 && kind < BENDER_RECORD_NKINDS) ? record_kind_names[kind] : NULL;
}

int bender_record_kind_from_name(const uint8_t *s, int32_t len) {
    for (int k = 0; k < BENDER_RECORD_NKINDS; k++) {
        size_t n = strlen(record_kind_names[k]);
        if ((size_t) len == n && !memcmp(s, record_kind_names[k], n)) return k;
    }
    return -1;
}

/* Storage size of a kind. :value fields hold one Bender and are always
 * 8-byte aligned (a superset of every target's natural alignment), so the
 * refmap can count 8-byte words on every configuration. Numeric fields
 * align to their size. */
static size_t record_kind_size(int kind) {
    static const uint8_t sizes[10] = {1, 1, 2, 2, 4, 4, 8, 8, 4, 8};
    return kind == BENDER_RECORD_KIND_VALUE ? sizeof(Bender) : sizes[kind];
}
static size_t record_kind_align(int kind) {
    return kind == BENDER_RECORD_KIND_VALUE ? 8 : record_kind_size(kind);
}

static uint32_t record_hash_bytes(uint32_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

static uint32_t record_key_hash(const char *module, size_t mlen, const char *name, size_t nlen,
                                int32_t n, const char *const *fnames, const size_t *flens,
                                const uint8_t *kinds) {
    uint32_t h = 2166136261u;
    uint8_t sep = 0;
    h = record_hash_bytes(h, module, mlen);
    h = record_hash_bytes(h, &sep, 1);
    h = record_hash_bytes(h, name, nlen);
    h = record_hash_bytes(h, &sep, 1);
    for (int32_t i = 0; i < n; i++) {
        h = record_hash_bytes(h, fnames[i], flens[i]);
        h = record_hash_bytes(h, &sep, 1);
        h = record_hash_bytes(h, &kinds[i], 1);
    }
    return h;
}

static int record_key_equal(const BenderRecordType *d, const char *module, size_t mlen,
                            const char *name, size_t nlen, int32_t n,
                            const char *const *fnames, const size_t *flens,
                            const uint8_t *kinds) {
    if (d->nfields != n) return 0;
    if (strlen(d->module) != mlen || memcmp(d->module, module, mlen)) return 0;
    if (strlen(d->name) != nlen || memcmp(d->name, name, nlen)) return 0;
    for (int32_t i = 0; i < n; i++) {
        if (d->kinds[i] != kinds[i] || d->field_lens[i] != flens[i] ||
                memcmp(d->field_names[i], fnames[i], flens[i])) return 0;
    }
    return 1;
}

/* A name byte is acceptable if it can appear in a symbol or keyword. No
 * NULs (descriptor strings are C strings), no whitespace or delimiters. */
static int record_name_ok(const char *s, size_t n, size_t max) {
    if (n == 0 || n > max) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char) s[i];
        if (c <= ' ' || c == 0x7F || c == '(' || c == ')' || c == '[' || c == ']' ||
                c == '{' || c == '}' || c == '"' || c == '\'' || c == '`' ||
                c == ',' || c == ';' || c == '@' || c == '~') return 0;
    }
    return 1;
}

static char *record_strdup(const char *s, size_t n) {
    char *d = malloc(n + 1);
    if (!d) return NULL;
    if (n) memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static int record_slab_class(size_t obj_size) {
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        if (obj_size <= bender_slab_classes[i]) return i;
    }
    return -1;
}

/* Validate the key; compute the layout. Returns NULL and sets *err. */
static BenderRecordType *record_build(const char *module, size_t mlen, const char *name,
                                      size_t nlen, int32_t n, const char *const *fnames,
                                      const size_t *flens, const uint8_t *kinds,
                                      uint32_t hash, const char **err) {
    BenderLayoutField *lf = NULL;
    size_t *offs = NULL;
    size_t size = 0, align = 1;
    BenderRecordType *d = NULL;
    char **names = NULL;
    uint32_t *lens = NULL;
    uint8_t *ks = NULL;
    uint32_t *offsets = NULL;
    uint16_t *refs = NULL;
    int32_t nrefs = 0;
    lf = malloc(sizeof(*lf) * (size_t)(n ? n : 1));
    offs = malloc(sizeof(*offs) * (size_t)(n ? n : 1));
    if (!lf || !offs) { *err = "record: out of memory"; goto fail; }
    for (int32_t i = 0; i < n; i++) {
        lf[i].size = record_kind_size(kinds[i]);
        lf[i].align = record_kind_align(kinds[i]);
        if (kinds[i] == BENDER_RECORD_KIND_VALUE) nrefs++;
    }
    if (bender_layout_compute(lf, n, offs, &size, &align) || size > BENDER_RECORD_MAX_PAYLOAD) {
        *err = "record: layout too large";
        goto fail;
    }
    d = calloc(1, sizeof(*d));
    names = calloc((size_t)(n ? n : 1), sizeof(char *));
    lens = malloc(sizeof(uint32_t) * (size_t)(n ? n : 1));
    ks = malloc((size_t)(n ? n : 1));
    offsets = malloc(sizeof(uint32_t) * (size_t)(n ? n : 1));
    refs = malloc(sizeof(uint16_t) * (size_t)(nrefs ? nrefs : 1));
    if (!d || !names || !lens || !ks || !offsets || !refs) { *err = "record: out of memory"; goto fail; }
    d->module = record_strdup(module, mlen);
    d->name = record_strdup(name, nlen);
    if (!d->module || !d->name) { *err = "record: out of memory"; goto fail; }
    nrefs = 0;
    for (int32_t i = 0; i < n; i++) {
        names[i] = record_strdup(fnames[i], flens[i]);
        if (!names[i]) { *err = "record: out of memory"; goto fail; }
        lens[i] = (uint32_t) flens[i];
        ks[i] = kinds[i];
        offsets[i] = (uint32_t) offs[i];
        if (kinds[i] == BENDER_RECORD_KIND_VALUE) {
            refs[nrefs++] = (uint16_t) offs[i];
            if (size <= BENDER_RECORD_REFMAP_BYTES) d->refmap |= (uint64_t) 1 << (offs[i] / 8);
        }
    }
    d->nfields = n;
    d->size = (uint32_t) size;
    d->align = (uint32_t) align;
    d->obj_size = (uint32_t)(sizeof(BenderGCObject) + size);
    d->slab_class = record_slab_class(d->obj_size);
    d->field_names = (const char *const *) names;
    d->field_lens = lens;
    d->kinds = ks;
    d->offsets = offsets;
    d->nrefs = nrefs;
    d->ref_offsets = refs;
    d->hash = hash;
    bender_record_build_lookup(d);
    free(lf);
    free(offs);
    return d;
fail:
    if (names) for (int32_t i = 0; i < n; i++) free(names[i]);
    if (d) { free((void *) d->module); free((void *) d->name); }
    free(names); free(lens); free(ks); free(offsets); free(refs); free(d);
    free(lf); free(offs);
    return NULL;
}

/* Instance hooks live in record.c. */
void bender_record_init_atype(BenderRecordType *d);

/* Type names that would impersonate a built-in type to `type`, and so to
 * code that dispatches on it (deep=, printing): the core value types and
 * the reserved core/ namespace of built-in abstract types. */
static int record_name_reserved(const char *name, size_t n) {
    static const char *const builtin[] = {
        "number", "nil", "boolean", "fiber", "string", "symbol", "keyword", "array",
        "tuple", "table", "struct", "buffer", "function", "cfunction", "abstract", "pointer"
    };
    if (n >= 5 && !memcmp(name, "core/", 5)) return 1;
    for (size_t i = 0; i < sizeof(builtin) / sizeof(*builtin); i++) {
        if (strlen(builtin[i]) == n && !memcmp(builtin[i], name, n)) return 1;
    }
    return 0;
}

/* Types first interned from marshal data (untrusted) are bounded so that
 * hostile input cannot exhaust the process's id space: at most
 * BENDER_RECORD_MAX_WIRE_TYPES of them, and never the last
 * BENDER_RECORD_RESERVED_TYPES ids, which stay for record/define. */
static uint32_t record_wire_count;

static const BenderRecordType *record_intern_impl(const char *module, size_t mlen,
        const char *name, size_t nlen, int32_t n,
        const char *const *fnames, const size_t *flens,
        const uint8_t *kinds, int wire, const char **err) {
    *err = NULL;
    if (mlen > BENDER_RECORD_MAX_MODULE || (mlen && memchr(module, 0, mlen))) {
        *err = "record: invalid module name";
        return NULL;
    }
    if (!record_name_ok(name, nlen, BENDER_RECORD_MAX_NAME)) {
        *err = "record: invalid type name";
        return NULL;
    }
    if (record_name_reserved(name, nlen)) {
        *err = "record: type name is reserved for a built-in type";
        return NULL;
    }
    if (n < 0 || n > BENDER_RECORD_MAX_FIELDS) {
        *err = "record: too many fields";
        return NULL;
    }
    for (int32_t i = 0; i < n; i++) {
        if (!record_name_ok(fnames[i], flens[i], BENDER_RECORD_MAX_NAME)) {
            *err = "record: invalid field name";
            return NULL;
        }
        if (kinds[i] >= BENDER_RECORD_NKINDS) {
            *err = "record: invalid field kind";
            return NULL;
        }
        for (int32_t j = 0; j < i; j++) {
            if (flens[j] == flens[i] && !memcmp(fnames[j], fnames[i], flens[i])) {
                *err = "record: duplicate field name";
                return NULL;
            }
        }
    }
    uint32_t hash = record_key_hash(module, mlen, name, nlen, n, fnames, flens, kinds);
    const BenderRecordType *found = NULL;
    record_registry_take();
    for (BenderRecordType *d = record_buckets[hash % RECORD_BUCKETS]; d; d = d->bucket_next) {
        if (d->hash == hash && record_key_equal(d, module, mlen, name, nlen, n, fnames, flens, kinds)) {
            found = d;
            break;
        }
    }
    if (!found) {
        if (record_next_id > BENDER_RECORD_MAX_TYPES) {
            *err = "record: too many record types in this process";
        } else if (wire && (record_wire_count >= BENDER_RECORD_MAX_WIRE_TYPES ||
                            record_next_id > BENDER_RECORD_MAX_TYPES - BENDER_RECORD_RESERVED_TYPES)) {
            *err = "record: too many record types created from marshal data";
        } else {
            uint32_t id = record_next_id;
            BenderRecordType **chunk = bender_record_chunks[id >> 8];
            if (!chunk) {
                chunk = calloc(256, sizeof(BenderRecordType *));
                if (chunk) bender_record_chunks[id >> 8] = chunk;
            }
            BenderRecordType *d = chunk
                ? record_build(module, mlen, name, nlen, n, fnames, flens, kinds, hash, err)
                : NULL;
            if (!chunk) *err = "record: out of memory";
            if (d) {
                d->id = id;
                bender_record_init_atype(d);
                d->bucket_next = record_buckets[hash % RECORD_BUCKETS];
                record_buckets[hash % RECORD_BUCKETS] = d;
                /* Published last, under the lock. Readers do not lock
                 * (record.h): an id reaches another thread only through
                 * marshal, which re-interns under this lock, so the lock
                 * orders the publication before any use there. Any future
                 * path that shares raw ids or descriptor pointers between
                 * threads must publish with release and read with acquire. */
                chunk[id & 0xFF] = d;
                record_next_id++;
                if (wire) record_wire_count++;
                found = d;
            }
        }
    }
    record_registry_drop();
    return found;
}

const BenderRecordType *bender_record_intern(const char *module, size_t mlen,
        const char *name, size_t nlen, int32_t n,
        const char *const *fnames, const size_t *flens,
        const uint8_t *kinds, const char **err) {
    return record_intern_impl(module, mlen, name, nlen, n, fnames, flens, kinds, 0, err);
}

const BenderRecordType *bender_record_intern_wire(const char *module, size_t mlen,
        const char *name, size_t nlen, int32_t n,
        const char *const *fnames, const size_t *flens,
        const uint8_t *kinds, const char **err) {
    return record_intern_impl(module, mlen, name, nlen, n, fnames, flens, kinds, 1, err);
}
