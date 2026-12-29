/* AI-authored: GC support for records (docs/internals/records-design.md
 * section 7): marking through the descriptor's pointer map, edge
 * enumeration for the young-edge verifier and the nursery oracle, and the
 * write-barrier tail for records on the malloc-large path.
 * Records have no finalizer and no external storage, so the sweep needs
 * nothing (gc_sweep.c), and a minor may release them at once like arrays.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "gc_internal.h"
#include "state.h"
#include "record.h"
#include "gc_nursery.h"
#endif

#include <string.h>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

/* Index of the lowest set bit of a nonzero word. */
static BENDER_HDR_INLINE int bender_record_ctz64(uint64_t x) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_ctzll(x);
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    unsigned long i;
    _BitScanForward64(&i, x);
    return (int) i;
#elif defined(_MSC_VER)
    unsigned long i;
    if ((uint32_t) x) {
        _BitScanForward(&i, (uint32_t) x);
        return (int) i;
    }
    _BitScanForward(&i, (uint32_t)(x >> 32));
    return (int) i + 32;
#else
    int i = 0;
    while (!(x & 1)) {
        x >>= 1;
        i++;
    }
    return i;
#endif
}

static BENDER_HDR_INLINE Bender bender_record_slot(const void *payload, size_t off) {
    Bender v;
    memcpy(&v, (const char *) payload + off, sizeof(Bender));
    return v;
}

/* bender_mark's depth budget bounds the recursion: every child goes
 * through bender_mark, which defers to bender_gcroot when it runs out. */
void bender_mark_record(void *payload) {
    BenderGCObject *h = (BenderGCObject *)((char *) payload - sizeof(BenderGCObject));
    if (bender_gc_reachable(h)) return;
    BENDER_GEN_OLD_STOP(h); /* AI-authored (G1 Step 5.4, design 4.1) */
    bender_gc_mark(h);
    const BenderRecordType *d = bender_record_desc(payload);
    if (NULL == d || 0 == d->nrefs) return;
    /* The nursery oracle attributes these edges to this record (as for
     * abstract gcmark hooks); no-ops unless BENDER_NURSERY_COUNT. */
    BN_PUSH(payload, 0);
    if (d->size <= BENDER_RECORD_REFMAP_BYTES) {
        uint64_t map = d->refmap;
        while (map) {
            int bit = bender_record_ctz64(map);
            map &= map - 1;
            bender_mark(bender_record_slot(payload, (size_t) bit * 8));
        }
    } else {
        for (int32_t i = 0; i < d->nrefs; i++)
            bender_mark(bender_record_slot(payload, d->ref_offsets[i]));
    }
    BN_POP();
}

void bender_record_each_ref(const void *payload, BenderRecordRefFn fn, void *ctx) {
    const BenderRecordType *d = bender_record_desc(payload);
    if (NULL == d) return;
    for (int32_t i = 0; i < d->nrefs; i++)
        fn(ctx, bender_record_slot(payload, d->ref_offsets[i]));
}

/* Called by record.c after bender_gc_barrier for a record larger than the
 * biggest slab class: it lives on the malloc-large path, has no slab page,
 * and the barrier stops there. Large
 * objects count as old and shared (owner 0): their own edges are traced
 * from the full root set, but a young value owned by one fiber can still
 * be freed by that fiber's scoped minor while another holder keeps the
 * record. Record that edge under the value's owner, exactly as the
 * owner-0 case of bender_gc_barrier does for shared slab containers. */
void bender_record_barrier_large(void *obj, Bender value) {
    void *vptr;
    switch (bender_type(value)) {
        case BENDER_STRING:
        case BENDER_SYMBOL:
        case BENDER_KEYWORD:
            vptr = (void *) bender_unwrap_string(value);
            break;
        case BENDER_ARRAY:
        case BENDER_TUPLE:
        case BENDER_TABLE:
        case BENDER_STRUCT:
        case BENDER_BUFFER:
        case BENDER_FUNCTION:
        case BENDER_ABSTRACT:
        case BENDER_FIBER:
            vptr = bender_unwrap_pointer(value);
            break;
        default:
            return;
    }
    BenderSlabPage *pv = bender_slab_page_for(vptr);
    if (NULL == pv || pv->age >= BENDER_SLAB_OLD_AGE) return;
    uint32_t own_v = pv->mixed ? 0 : pv->owner;
    if (0 == own_v) return;
    bender_xfb_bucket_append_once(bender_slab_state(),
                                  own_v, bender_wrap_abstract((char *) obj + sizeof(BenderGCObject)));
}
