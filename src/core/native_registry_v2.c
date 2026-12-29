/* AI-authored immutable, admission-only v2 registry. No execution hooks. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "native_registry_internal.h"
#include "native_registry_v2.h"
#include "native_atomic_v2.h"
#include "compile.h"
#include "../include/bender-native-v2.h"
#endif
#include <stdlib.h>
#include <string.h>
#ifdef BENDER_NATIVE_EXECUTORS
#ifdef BENDER_NATIVE_V2_TEST
static BENDER_THREAD_LOCAL int nv2_binding_hot;
void bender_native_v2_test_hot(int hot) { nv2_binding_hot = hot; }
void bender_native_v2_test_effect(void) { if (nv2_binding_hot) abort(); }
#define NV2_LOCK_TRAP() do { if (nv2_binding_hot) abort(); } while (0)
#else
#define NV2_LOCK_TRAP() ((void)0)
#endif
#if defined(BENDER_WINDOWS)
#include <windows.h>
static SRWLOCK nv2_lock = SRWLOCK_INIT;
static void nv2_acquire(void) { NV2_LOCK_TRAP(); AcquireSRWLockExclusive(&nv2_lock); }
static void nv2_release(void) { ReleaseSRWLockExclusive(&nv2_lock); }
#elif defined(BENDER_POSIX) && !defined(BENDER_PLAN9)
#include <pthread.h>
static pthread_mutex_t nv2_lock = PTHREAD_MUTEX_INITIALIZER;
static void nv2_acquire(void) { NV2_LOCK_TRAP(); if (pthread_mutex_lock(&nv2_lock)) abort(); }
static void nv2_release(void) { if (pthread_mutex_unlock(&nv2_lock)) abort(); }
#else
#error "Native registry requires a supported POSIX or Windows synchronization backend"
#endif
typedef struct NativeV2Record {
    BenderNativeCodeV2 code;
    BenderNativeCode proof;
    uint64_t id;
    int lazy;
    struct NativeV2Record *next;
} NativeV2Record;
typedef struct NativeV2Private {
    uint64_t id, descriptor_id;
    BenderNativeExecutorV2 execute;
    struct NativeV2Private *next;
} NativeV2Private;
static NativeV2Record *nv2_records;
static NativeV2Private *nv2_privates;
static uint64_t nv2_next_id = 1;
/* Weak definition keys: the function's normal GC edge keeps its definition
 * alive, exactly as v1's def-owned native_code (native_registry.c:226-235).
 * Sweep removes this sidecar before address reuse; records remain process-long.
 * There are no environment pointers or captured values in the sidecar. */
typedef struct NativeV2Attachment {
    BenderFuncDef *definition;
    NativeV2Record *record;
    struct NativeV2Attachment *next;
} NativeV2Attachment;
static NativeV2Attachment *nv2_attachments;
/* Conservative process-wide relaxed gate, not a publication barrier. A zero
 * observation refuses admission. Visibility requires the registry lock, a
 * thread join, or same-thread registration; the gate establishes no ordering. */
size_t nv2_attachment_total;
size_t bender_native_v2_attachment_fast_count(void) {
    return nv2_count_load(&nv2_attachment_total);
}
/* Never called: supplies only the non-null v1 structural-verifier field. */
static BenderNativeStep nv2_proof_executor(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    (void)f; (void)d; (void)pc; abort();
}
static int nv2_site(uint32_t w, uint32_t kind) {
    uint32_t op = w & 255;
    if (kind == BENDER_NATIVE_V2_EXPLICIT) return 1;
    if (kind == BENDER_NATIVE_V2_CALL)
        return op == JOP_CALL || op == JOP_TAILCALL || op == JOP_CALL_K ||
               op == JOP_CALL_I || op == JOP_CALL_1;
    if (kind != BENDER_NATIVE_V2_BACKEDGE) return 0;
    if (op == JOP_JUMP) return ((int32_t)w >> 8) <= 0;
    return (op == JOP_JUMP_IF || op == JOP_JUMP_IF_NOT ||
            op == JOP_JUMP_IF_NIL || op == JOP_JUMP_IF_NOT_NIL) &&
           ((int32_t)w >> 16) <= 0;
}
static int nv2_header(const BenderNativeCodeV2 *n) {
    if (!n || n->abi != 2 || n->size != sizeof(*n) || n->environments_length > 256 ||
            !(n->capabilities & 1) || (n->capabilities & ~15u)) return 0;
    if (!n->execute || !n->words || n->length < 1 || n->length > 1048576 ||
            n->slotcount < 1 || n->slotcount > 65535 ||
            n->arity < 0 || n->arity > 65535 || n->min_arity < 0 ||
            n->min_arity > n->arity || n->max_arity < n->min_arity ||
            n->max_arity > 65535 || n->constants_length < 0 ||
            n->constants_length > 1048576 || (uint32_t)n->flags > 0x7fffffffu ||
            n->shift_boundary_contract > 2 ||
            n->region_mask_words != (n->length + 63) / 64 ||
            !n->region_mask || !n->known_capture_mask ||
            (n->constants_length && !n->constants) ||
            n->poll_sites_length > 3u * (uint32_t)n->length ||
            (n->poll_sites_length && !n->poll_sites)) return 0;
    return 1;
}
static int nv2_metadata(const BenderNativeCodeV2 *n) {
    uint32_t tail = (uint32_t)n->length & 63;
    if (tail && ((n->region_mask[n->region_mask_words - 1] |
                  n->known_capture_mask[n->region_mask_words - 1]) >> tail)) return 0;
    for (int32_t i = 0; i < n->constants_length; i++) {
        const BenderNativeConstant *c = n->constants + i;
        if (c->type == BENDER_NUMBER) continue;
        if (c->type == BENDER_BOOLEAN && (c->number == 0 || c->number == 1)) continue;
        if ((c->type == BENDER_NIL || c->type == BENDER_NATIVE_OPAQUE) && c->number == 0) continue;
        return 0;
    }
    for (uint32_t i = 0; i < n->poll_sites_length; i++) {
        const BenderNativePollSiteV2 *p = n->poll_sites + i;
        if (p->reserved || p->pc >= (uint32_t)n->length ||
                !nv2_site(n->words[p->pc], p->kind)) return 0;
        if (i && (p[-1].pc > p->pc ||
                  (p[-1].pc == p->pc && p[-1].kind >= p->kind))) return 0;
    }
    return 1;
}
static int nv2_matches(BenderFuncDef *d, NativeV2Record *r) {
    return d && d->environments_length >= 0 &&
           (uint32_t)d->environments_length == r->code.environments_length && !d->defs_length &&
           bender_native_matches(d, &r->proof);
}
/* Cold entry drops the lock before structural proof: records never die. */
const BenderNativeBindingV2 *bender_native_v2_bind(BenderFuncDef *d) {
    NativeV2Record *r = NULL;
    if (!d) return NULL;
    nv2_acquire();
    for (NativeV2Attachment *a = nv2_attachments; a; a = a->next)
        if (a->definition == d) { r = a->record; break; }
    nv2_release();
    return r && !d->native_code && nv2_matches(d, r) ? r : NULL;
}
#ifndef BENDER_AMALG
#include "native_binding_v2.inc"
#endif
static void nv2_free(NativeV2Record *r) {
    if (!r) return;
    free((void *)r->code.words); free((void *)r->code.constants);
    free((void *)r->code.region_mask); free((void *)r->code.known_capture_mask);
    free((void *)r->code.poll_sites); free(r);
}
static void *nv2_copy(const void *p, size_t size) {
    if (!size) return NULL;
    void *q = malloc(size);
    if (q) memcpy(q, p, size);
    return q;
}
static NativeV2Record *nv2_create(const BenderNativeCodeV2 *input) {
    if (!nv2_header(input)) return NULL;
    /* Snapshot scalar fields before sizing. Concurrent caller mutation is a
     * C data race, not supported; post-return mutation is fully supported. */
    BenderNativeCodeV2 n = *input;
    size_t ws = (size_t)n.length * sizeof(uint32_t);
    size_t cs = (size_t)n.constants_length * sizeof(BenderNativeConstant);
    size_t ms = (size_t)n.region_mask_words * sizeof(uint64_t);
    size_t ps = (size_t)n.poll_sites_length * sizeof(BenderNativePollSiteV2);
    /* Bounds above make every multiplication and this sum fit size_t on
     * supported 64-bit targets, before any metadata reads or allocation. */
    if (sizeof(NativeV2Record) + ws + cs + 2 * ms + ps > 64u * 1024u * 1024u) return NULL;
    NativeV2Record *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->code = n;
    r->code.words = nv2_copy(n.words, ws);
    r->code.constants = nv2_copy(n.constants, cs);
    r->code.region_mask = nv2_copy(n.region_mask, ms);
    r->code.known_capture_mask = nv2_copy(n.known_capture_mask, ms);
    r->code.poll_sites = nv2_copy(n.poll_sites, ps);
    if (!r->code.words || (cs && !r->code.constants) || !r->code.region_mask ||
            !r->code.known_capture_mask || (ps && !r->code.poll_sites) ||
            !nv2_metadata(&r->code)) { nv2_free(r); return NULL; }
    BenderNativeCode *v = &r->proof;
    v->execute = nv2_proof_executor;
    v->words = r->code.words; v->constants = r->code.constants;
    v->region_mask = r->code.region_mask; v->known_capture_mask = r->code.known_capture_mask;
    v->length = n.length; v->slotcount = n.slotcount; v->arity = n.arity;
    v->min_arity = n.min_arity; v->max_arity = n.max_arity; v->flags = n.flags;
    v->constants_length = n.constants_length; v->region_mask_words = n.region_mask_words;
    v->shift_boundary_contract = n.shift_boundary_contract;
    /* Verify a synthetic definition containing only copied metadata. Opaque
     * constants use nil solely for verifier bounds, not matching authority. */
    Bender *constants = cs ? malloc((size_t)n.constants_length * sizeof(Bender)) : NULL;
    if (cs && !constants) { nv2_free(r); return NULL; }
    for (int32_t i = 0; i < n.constants_length; i++) {
        const BenderNativeConstant *c = r->code.constants + i;
        constants[i] = c->type == BENDER_NUMBER ? bender_wrap_number(c->number) :
            c->type == BENDER_BOOLEAN ? bender_wrap_boolean(c->number != 0) : bender_wrap_nil();
    }
    BenderFuncDef d;
    memset(&d, 0, sizeof(d));
    d.bytecode = (uint32_t *)r->code.words; d.bytecode_length = n.length;
    d.slotcount = n.slotcount; d.arity = n.arity; d.min_arity = n.min_arity;
    d.max_arity = n.max_arity; d.flags = n.flags;
    d.constants = constants; d.constants_length = n.constants_length;
    d.environments_length = (int32_t)n.environments_length;
    int valid = nv2_matches(&d, r);
    free(constants);
    if (!valid) { nv2_free(r); return NULL; }
    return r;
}
static uint32_t nv2_add(BenderFunction *f, const BenderNativeCodeV2 *n, uint64_t *out, int lazy) {
    if (out) *out = 0;
    if (f && f->def->native_code) return BENDER_NATIVE_V2_CONFLICT;
    NativeV2Record *r = nv2_create(n);
    if (!r) return 2;
    if (f && !nv2_matches(f->def, r)) { nv2_free(r); return 2; }
    NativeV2Attachment *a = f ? malloc(sizeof(*a)) : NULL;
    if (f && !a) { nv2_free(r); return 2; }
    nv2_acquire();
    if (nv2_next_id == UINT64_MAX) { nv2_release(); free(a); nv2_free(r); return 3; }
    r->id = nv2_next_id++; r->lazy = lazy;
    r->next = nv2_records; nv2_records = r;
    if (a) {
        NativeV2Attachment **link = &nv2_attachments;
        while (*link && (*link)->definition != f->def) link = &(*link)->next;
        if (*link) { NativeV2Attachment *old = *link; *link = old->next; free(old); }
        else nv2_count_add(&nv2_attachment_total);
        a->definition = f->def; a->record = r;
        a->next = nv2_attachments; nv2_attachments = a;
    }
    nv2_release();
    if (out) *out = r->id;
    return 0;
}
#endif
uint32_t bender_native_v2_registration_abi(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    return 2;
#else
    return 0;
#endif
}
uint32_t bender_native_registry_add_v2(const BenderNativeCodeV2 *n, uint64_t *out) {
#ifdef BENDER_NATIVE_EXECUTORS
    return nv2_add(NULL, n, out, 1);
#else
    (void)n; if (out) *out = 0; return 3;
#endif
}
uint32_t bender_native_register_v2(BenderFunction *f, const BenderNativeCodeV2 *n, uint64_t *out) {
    if (out) *out = 0;
#ifdef BENDER_NATIVE_EXECUTORS
    if (!f) return 2;
    return nv2_add(f, n, out, 0);
#else
    (void)f; (void)n; return 3;
#endif
}
uint32_t bender_native_private_register_v2(const BenderNativePrivateSpecV2 *s, uint64_t *out) {
    if (out) *out = 0;
#ifdef BENDER_NATIVE_EXECUTORS
    if (!s || s->abi != 2 || s->size != sizeof(*s) || s->capabilities != 8 || s->reserved || !s->execute) return 2;
    NativeV2Private *p = malloc(sizeof(*p));
    if (!p) return 2;
    nv2_acquire();
    NativeV2Record *r;
    for (r = nv2_records; r && r->id != s->descriptor_id; r = r->next) {}
    if (!r || !(r->code.capabilities & 8)) { nv2_release(); free(p); return 2; }
    if (nv2_next_id == UINT64_MAX) { nv2_release(); free(p); return 3; }
    p->id = nv2_next_id++; p->descriptor_id = r->id; p->execute = s->execute;
    p->next = nv2_privates; nv2_privates = p;
    nv2_release();
    if (out) *out = p->id;
    return 0;
#else
    (void)s; return 3;
#endif
}
/* Re-prove every observation. No execution or cached environment authority. */
uint64_t bender_native_v2_attached(BenderFuncDef *d) {
#ifdef BENDER_NATIVE_EXECUTORS
    uint64_t id = 0;
    nv2_acquire();
    NativeV2Attachment **link = &nv2_attachments;
    while (*link && (*link)->definition != d) link = &(*link)->next;
    if (*link) {
        NativeV2Attachment *a = *link;
        if (!d->native_code && nv2_matches(d, a->record)) id = a->record->id;
        else { *link = a->next; nv2_count_sub(&nv2_attachment_total); free(a); }
    }
    nv2_release();
    return id;
#else
    (void)d; return 0;
#endif
}
/* Internal diagnostic seam: inspect sidecar nodes without dereferencing keys. */
size_t bender_native_v2_attachment_count(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    size_t count = 0;
    nv2_acquire();
    for (NativeV2Attachment *a = nv2_attachments; a; a = a->next) count++;
    nv2_release();
    return count;
#else
    return 0;
#endif
}
/* GC destruction hook. */
void bender_native_v2_def_freed(BenderFuncDef *d) {
#ifdef BENDER_NATIVE_EXECUTORS
    nv2_acquire();
    NativeV2Attachment **link = &nv2_attachments;
    while (*link && (*link)->definition != d) link = &(*link)->next;
    if (*link) { NativeV2Attachment *a = *link; *link = a->next; nv2_count_sub(&nv2_attachment_total); free(a); }
    nv2_release();
#else
    (void)d;
#endif
}
int bender_native_v2_admitted(BenderFuncDef *d, uint64_t id) {
#ifdef BENDER_NATIVE_EXECUTORS
    int result = 0;
    nv2_acquire();
    for (NativeV2Record *r = nv2_records; r; r = r->next)
        if (r->id == id) { result = nv2_matches(d, r); break; }
    nv2_release();
    return result;
#else
    (void)d; (void)id; return 0;
#endif
}
/* Prospective proof only; no attachment can execute until a later increment.
 * Consult v1's locked snapshot first to preserve cross-family ambiguity. */
uint64_t bender_native_v2_candidate(BenderFuncDef *d) {
#ifdef BENDER_NATIVE_EXECUTORS
    BenderNativeRegistrySnapshot v1 = bender_native_registry_snapshot(d);
    if (v1.poisoned || v1.ambiguous || v1.unique || d->native_code) return 0;
    uint64_t id = 0;
    nv2_acquire();
    for (NativeV2Record *r = nv2_records; r; r = r->next) {
        if (!r->lazy || !nv2_matches(d, r)) continue;
        if (id) { id = 0; break; }
        id = r->id;
    }
    nv2_release();
    return id;
#else
    (void)d; return 0;
#endif
}
