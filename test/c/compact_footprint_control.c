/* AI-authored embedding backend. Internal headers are for read-only
 * root, slab, and heap-list assertions against the ordinary linked core. */
#include "bender-features.h"
#include <bender.h>
#include "gc_internal.h"
#include "compact_footprint_control.h"

#include <assert.h>
#include <string.h>
#ifdef __APPLE__
#include <malloc/malloc.h>
#endif

#define OWNER UINT32_C(1)
#define CRA_OKAY(x) assert((x) == CRA_OK)

_Static_assert(sizeof(uintptr_t) == sizeof(CFRef), "64-bit host required");
_Static_assert(sizeof(Bender) == 8 && sizeof(BenderArray) == 32 &&
               sizeof(BenderTupleHead) == 32, "qualified Bender layout required");

const char *cf_name(CFKind kind) {
    static const char *const names[] = {"cra", "tuple", "array"};
    assert(kind <= CF_ARRAY);
    return names[kind];
}

static CFRef identity(Bender value) {
    if (bender_checktype(value, BENDER_NIL)) return 0;
    assert(bender_checktypes(value, BENDER_TFLAG_ARRAY | BENDER_TFLAG_TUPLE |
                                    BENDER_TFLAG_TABLE | BENDER_TFLAG_ABSTRACT));
    return (uintptr_t)bender_unwrap_pointer(value);
}

static CFRef node_identity(CFKind kind, Bender value) {
    assert(kind != CF_CRA);
    const BenderType type = kind == CF_TUPLE ? BENDER_TUPLE : BENDER_ARRAY;
    assert(bender_checktype(value, BENDER_NIL) || bender_checktype(value, type));
    return identity(value);
}

static Bender wrap(CFKind kind, CFRef ref) {
    if (!ref) return bender_wrap_nil();
    assert(kind != CF_CRA);
    if (kind == CF_TUPLE) return bender_wrap_tuple((const Bender *)(uintptr_t)ref);
    return bender_wrap_array((BenderArray *)(uintptr_t)ref);
}

static BenderArray *weak_array(const CFBackend *b) {
    assert(b->weak_holder);
    return (BenderArray *)(uintptr_t)b->weak_holder;
}

static void slab_route(const void *object, size_t class_bytes) {
    const BenderSlabState *ss = bender_vm.slab_state;
    assert(ss && ss->arena_on && BENDER_SLAB_IN_ARENA(ss, object));
    const BenderSlabPage *page = (const void *)((uintptr_t)object & BENDER_SLAB_PAGE_MASK);
    assert(page->magic == BENDER_SLAB_MAGIC);
    assert(page->class_index >= 0 && page->class_index < BENDER_SLAB_NCLASSES);
    assert(bender_slab_classes[page->class_index] == class_bytes);
}

static void external_cells(const BenderArray *a, unsigned count) {
    assert(a->count == (int32_t)count && a->capacity == (int32_t)count);
    assert(a->data && (const void *)a->data != (const void *)(a + 1));
#ifdef __APPLE__
    /* Backend identity only; no malloc_size, footprint or RSS query. */
    assert(malloc_zone_from_ptr(a->data) != NULL);
#endif
    slab_route(a, 32);
}

static void assert_embedding_state(void) {
    const BenderSlabState *ss = bender_vm.slab_state;
    assert(ss && ss->arena_on && ss->arena.base && !ss->fibers_count);
    assert(!bender_vm.core_env && !bender_vm.fiber && !bender_vm.root_fiber);
    assert(!bender_vm.shadow_count && !bender_vm.gc_active && !bender_vm.gc_suspend);
    for (unsigned i = 0; i < 3; ++i) assert(!bender_vm.sweep_pending[i]);
}

static void root_witness(const CFBackend *b, int has_weak) {
    if (b->kind == CF_CRA) {
        for (unsigned i = 0; i < CF_SLOTS; ++i)
            assert(cra_get_root(b->arena, OWNER, CRA_STRONG, i) == b->roots[i]);
        return;
    }
    assert_embedding_state();
    uintptr_t expect[CF_SUPPORT + CF_SLOTS + 1];
    unsigned char found[CF_SUPPORT + CF_SLOTS + 1] = {0};
    size_t n = b->init_count;
    memcpy(expect, b->init_root, n * sizeof *expect);
    if (has_weak) expect[n++] = b->weak_holder;
    for (unsigned i = 0; i < CF_SLOTS; ++i)
        if (b->roots[i]) expect[n++] = b->roots[i];
    assert(bender_vm.root_count == n);
    for (size_t i = 0; i < bender_vm.root_count; ++i) {
        const uintptr_t actual = identity(bender_vm.roots[i]);
        size_t j = 0;
        while (j < n && (found[j] || actual != expect[j])) ++j;
        assert(j < n);
        found[j] = 1;
    }
}

static void get_lists(const BenderGCObject *out[3]) {
    out[0] = bender_vm.blocks;
    out[1] = bender_vm.string_blocks;
    out[2] = bender_vm.weak_blocks;
}

void cf_open(CFBackend *b, CFKind kind, unsigned weak_count) {
    *b = (CFBackend){.kind = kind, .weak_count = weak_count};
    if (kind == CF_CRA) {
        b->arena = cra_open(OWNER, (CRALimits){160, CF_SLOTS, 256, CRA_GENERATION_MAX});
        assert(b->arena);
        return;
    }
    assert(bender_init() == 0);
    assert_embedding_state();
    b->cycle = bender_vm.gc_visit_cycle;
    b->init_count = bender_vm.root_count;
    assert(b->init_count <= CF_SUPPORT);
    for (size_t i = 0; i < b->init_count; ++i)
        b->init_root[i] = identity(bender_vm.roots[i]);
    const BenderGCObject *lists[3];
    get_lists(lists);
    for (unsigned k = 0; k < 3; ++k) {
        for (const BenderGCObject *p = lists[k]; p; p = p->data.next) {
            assert(b->support_count < CF_SUPPORT);
            b->support[b->support_count++] = (uintptr_t)p;
        }
    }
    assert(b->support_count == bender_vm.block_count);
    if (weak_count) {
        BenderArray *a = bender_array_weak((int32_t)weak_count);
        b->weak_holder = (uintptr_t)a;
        bender_gcroot(bender_wrap_array(a));
        bender_array_setcount(a, (int32_t)weak_count);
        external_cells(a, weak_count);
    }
    root_witness(b, weak_count != 0);
}

void cf_close(CFBackend *b) {
    for (unsigned i = 0; i < CF_SLOTS; ++i) assert(!b->roots[i]);
    if (b->kind == CF_CRA) {
        cra_close(b->arena);
        return;
    }
    if (b->weak_holder) {
        assert(bender_gcunroot(bender_wrap_array(weak_array(b))));
        b->weak_holder = 0;
    }
    root_witness(b, 0);
    assert(bender_vm.gc_visit_cycle == b->cycle);
    bender_deinit();
}

void cf_root(CFBackend *b, unsigned slot, CFRef value) {
    assert(slot < CF_SLOTS);
    const CFRef old = b->roots[slot];
    if (old == value) return;
    if (b->kind == CF_CRA) {
        CRA_OKAY(cra_set_root(b->arena, OWNER, CRA_STRONG, slot, value));
    } else {
        if (value) bender_gcroot(wrap(b->kind, value));
        if (old) assert(bender_gcunroot(wrap(b->kind, old)));
    }
    b->roots[slot] = value;
}

CFRef cf_strong(const CFBackend *b, unsigned slot) {
    assert(slot < CF_SLOTS);
    if (b->kind == CF_CRA) return cra_get_root(b->arena, OWNER, CRA_STRONG, slot);
    /* root_witness establishes that this logical mirror exactly matches the
     * real VM root multiset (including duplicates and the native weak holder). */
    return b->roots[slot];
}

void cf_weak(CFBackend *b, unsigned slot, CFRef value) {
    assert(slot < b->weak_count);
    if (b->kind == CF_CRA) {
        CRA_OKAY(cra_set_root(b->arena, OWNER, CRA_WEAK, slot, value));
    } else {
        bender_putindex(bender_wrap_array(weak_array(b)), (int32_t)slot, wrap(b->kind, value));
    }
}

CFRef cf_getweak(const CFBackend *b, unsigned slot) {
    assert(slot < b->weak_count);
    if (b->kind == CF_CRA) return cra_get_root(b->arena, OWNER, CRA_WEAK, slot);
    return node_identity(b->kind, bender_getindex(bender_wrap_array(weak_array(b)), (int32_t)slot));
}

CFRef cf_birth(CFBackend *b, unsigned temp, CFRef left, CFRef right, double n) {
    assert(temp < CF_SLOTS && !b->roots[temp]);
    CFRef ref;
    if (b->kind == CF_CRA) {
        uint64_t bits;
        memcpy(&bits, &n, sizeof bits);
        CRA_OKAY(cra_new(b->arena, OWNER, CRA_PAIR, temp, &ref));
        b->roots[temp] = ref;
        CRA_OKAY(cra_set_edge(b->arena, OWNER, ref, 0, left));
        CRA_OKAY(cra_set_edge(b->arena, OWNER, ref, 1, right));
        CRA_OKAY(cra_set_scalar(b->arena, OWNER, ref, 0, bits));
    } else {
        const Bender cells[] = {wrap(b->kind, left), wrap(b->kind, right), bender_wrap_number(n)};
        if (b->kind == CF_TUPLE) {
            BenderTuple t = bender_tuple_n(cells, 3);
            ref = (uintptr_t)t;
            slab_route(bender_tuple_head(t), 64);
        } else {
            BenderArray *a = bender_array_n(cells, 3);
            ref = (uintptr_t)a;
            external_cells(a, 3);
        }
        cf_root(b, temp, ref);
    }
    return ref;
}

void cf_edge(CFBackend *b, CFRef from, unsigned edge, CFRef to) {
    assert(edge < 2 && b->kind != CF_TUPLE);
    if (b->kind == CF_CRA) {
        CRA_OKAY(cra_set_edge(b->arena, OWNER, from, edge, to));
    } else {
        bender_putindex(wrap(b->kind, from), (int32_t)edge, wrap(b->kind, to));
    }
}

CFRef cf_child(const CFBackend *b, CFRef value, unsigned edge) {
    assert(edge < 2 && value);
    if (b->kind == CF_CRA) {
        CRARef child;
        CRA_OKAY(cra_get_edge(b->arena, OWNER, value, edge, &child));
        return child;
    }
    return node_identity(b->kind, bender_getindex(wrap(b->kind, value), (int32_t)edge));
}

double cf_scalar(const CFBackend *b, CFRef value) {
    if (b->kind == CF_CRA) {
        uint64_t bits;
        double n;
        CRA_OKAY(cra_get_scalar(b->arena, OWNER, value, 0, &bits));
        memcpy(&n, &bits, sizeof n);
        return n;
    }
    Bender n = bender_getindex(wrap(b->kind, value), 2);
    assert(bender_checktype(n, BENDER_NUMBER));
    return bender_unwrap_number(n);
}

void cf_collect(CFBackend *b) {
    root_witness(b, !!b->weak_holder);
    if (b->kind == CF_CRA) {
        CRA_OKAY(cra_collect(b->arena, OWNER));
    } else {
        assert(bender_vm.gc_visit_cycle == b->cycle); /* no unscheduled collection */
        bender_collect();
        assert(bender_vm.gc_visit_cycle == b->cycle + UINT32_C(1));
        assert(bender_vm.gc_major_live_blocks == bender_vm.block_count);
        ++b->cycle;
    }
    ++b->major_count;
    root_witness(b, !!b->weak_holder);
}

static unsigned live_id(const CFBackend *b, const BenderGCObject *p, unsigned born,
                        const CFRef *refs) {
    CFRef ref;
    if (b->kind == CF_ARRAY) {
        assert(bender_gc_type(p) == BENDER_MEMORY_ARRAY);
        external_cells((const BenderArray *)p, 3);
        ref = (uintptr_t)p;
    } else {
        assert(bender_gc_type(p) == BENDER_MEMORY_TUPLE);
        const BenderTupleHead *t = (const BenderTupleHead *)p;
        assert(t->length == 3);
        slab_route(t, 64);
        ref = (uintptr_t)t->data;
    }
    const double num = cf_scalar(b, ref);
    assert(num >= 1.5 && num <= born + 0.5);
    const unsigned id = (unsigned)num;
    assert(num == id + 0.5 && refs[id] == ref);
    return id;
}

void cf_census(const CFBackend *b, unsigned born, const CFRef *refs,
               const unsigned char *expected, size_t live) {
    if (b->kind == CF_CRA) {
        for (unsigned id = 1; id <= born; ++id)
            assert(cra_live(b->arena, OWNER, refs[id]) == !!expected[id]);
        assert(cra_stats(b->arena).live == live);
        return;
    }
    const BenderGCObject *lists[3];
    unsigned char found[CF_NODES + 1] = {0}, support_found[CF_SUPPORT] = {0};
    size_t count = 0, visited = 0;
    unsigned weak = 0;
    get_lists(lists);
    for (unsigned k = 0; k < 3; ++k) {
        for (const BenderGCObject *p = lists[k]; p; p = p->data.next) {
            assert(++visited <= bender_vm.block_count);
            size_t s = 0;
            while (s < b->support_count && (uintptr_t)p != b->support[s]) ++s;
            if (s < b->support_count) {
                assert(!support_found[s]);
                support_found[s] = 1;
            } else if ((uintptr_t)p == b->weak_holder) {
                assert(!weak && bender_gc_type(p) == BENDER_MEMORY_ARRAY_WEAK);
                external_cells((const BenderArray *)p, b->weak_count);
                weak = 1;
            } else {
                const unsigned id = live_id(b, p, born, refs);
                assert(expected[id] && !found[id]);
                found[id] = 1;
                ++count;
            }
        }
    }
    assert(weak == !!b->weak_holder && count == live && visited == bender_vm.block_count);
    for (unsigned id = 1; id <= born; ++id) assert(found[id] == expected[id]);
    for (size_t s = 0; s < b->support_count; ++s) assert(support_found[s]);
}
