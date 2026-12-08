/* AI-authored standalone arena experiment. No VM values, hooks or GC phases. */
#include "compact_record_arena.h"
#include <float.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if __has_feature(address_sanitizer) || defined(__SANITIZE_ADDRESS__)
#include <sanitizer/asan_interface.h>
#define POISON(p, n) ASAN_POISON_MEMORY_REGION((p), (n))
#define UNPOISON(p, n) ASAN_UNPOISON_MEMORY_REGION((p), (n))
#else
#define POISON(p, n) ((void)(p), (void)(n))
#define UNPOISON(p, n) ((void)(p), (void)(n))
#endif

enum { PAGE_BYTES = 4096, STRIDE = 24, SLOTS = 143, MAP_WORDS = 3,
       ARENAS = 4095, PAGES = 65536, GEN_SHIFT = 24, ARENA_SHIFT = 52 };
typedef struct { CRARef left, right; double number; } PairLayout;
typedef struct { double number; CRARef child; int64_t integer; } MixLayout;
_Static_assert(CHAR_BIT == 8 && sizeof(CRARef) == 8 && sizeof(double) == 8 &&
               sizeof(int64_t) == 8 && FLT_RADIX == 2 && DBL_MANT_DIG == 53 &&
               DBL_MAX_EXP == 1024 && DBL_MIN_EXP == -1021, "needs binary64 and 8-bit bytes");
_Static_assert(sizeof(PairLayout) == STRIDE && sizeof(MixLayout) == STRIDE &&
               _Alignof(PairLayout) <= 8 && _Alignof(MixLayout) <= 8 &&
               offsetof(PairLayout, right) == 8 && offsetof(PairLayout, number) == 16 &&
               offsetof(MixLayout, child) == 8 && offsetof(MixLayout, integer) == 16,
               "unsupported record layout");

typedef struct { uint8_t offset; CRASchema target; } Edge;
typedef struct {
    uint8_t stride, align, nedges, nscalars;
    Edge edges[2];
    uint8_t scalars[2];
} Desc;
static const Desc descriptors[] = {
    {STRIDE, 8, 2, 1, {{0, CRA_PAIR}, {8, CRA_PAIR}}, {16, 0}},
    {STRIDE, 8, 1, 2, {{8, CRA_MIX}, {0, CRA_MIX}}, {0, 16}}
};

typedef struct {
    uint32_t owner;
    uint16_t arena, live;
    CRASchema schema;
    uint64_t alloc[MAP_WORDS], mark[MAP_WORDS], quarantine[MAP_WORDS];
    uint32_t generation[SLOTS];
    _Alignas(8) unsigned char payload[SLOTS][STRIDE];
} Page;
_Static_assert(sizeof(Page) == PAGE_BYTES && offsetof(Page, payload) % 8 == 0,
               "needs one exact C backing allocation per logical page");
_Static_assert(SLOTS <= 256 && SLOTS <= 64 * MAP_WORDS, "slot bounds");

typedef struct { void *data; size_t cap; } Vec;
struct CRA {
    uint32_t owner;
    uint16_t id;
    CRALimits limit;
    Vec directory, strong, weak, work;
    size_t issued, fault, bytes, total_peak, work_peak, allocations;
};
/* Fixture is single-threaded; refuse after the last ID rather than wrap. */
static uint16_t last_arena;

typedef struct { Page *page; unsigned slot; } Resolved;

static const Desc *desc(CRASchema schema) {
    return (unsigned)schema < sizeof descriptors / sizeof *descriptors ? descriptors + schema : NULL;
}

static int desc_valid(const Desc *d) {
    if (d->stride != STRIDE || d->align != 8 || d->nedges > 2 || d->nscalars > 2) return 0;
    unsigned used = 0;
    for (unsigned i = 0; i < (unsigned)d->nedges + d->nscalars; ++i) {
        unsigned offset = i < d->nedges ? d->edges[i].offset : d->scalars[i - d->nedges];
        if (offset % d->align || offset > STRIDE - 8 || used & (1u << (offset / 8))) return 0;
        if (i < d->nedges && !desc(d->edges[i].target)) return 0;
        used |= 1u << (offset / 8);
    }
    return used == 7;
}

static uint64_t bit(unsigned i) { return UINT64_C(1) << (i % 64); }
static int has(const uint64_t *map, unsigned i) { return !!(map[i / 64] & bit(i)); }
static int authorized(const CRA *a, uint32_t owner) { return a && owner == a->owner; }
static Page **pages(const CRA *a) { return a->directory.data; }

static CRARef encode(const CRA *a, size_t page, unsigned slot) {
    return ((CRARef)a->id << ARENA_SHIFT) | ((CRARef)pages(a)[page]->generation[slot] << GEN_SHIFT) |
           ((CRARef)page << 8) | slot;
}

static Resolved resolve(const CRA *a, CRARef ref) {
    size_t index = (size_t)((ref >> 8) & UINT64_C(0xffff));
    unsigned slot = (unsigned)(ref & 255u);
    uint32_t generation = (uint32_t)((ref >> GEN_SHIFT) & CRA_GENERATION_MAX);
    if ((ref >> ARENA_SHIFT) != a->id || index >= a->issued || slot >= SLOTS || !generation)
        return (Resolved){0};
    Page *p = pages(a)[index];
    if (!p || p->arena != a->id || p->owner != a->owner || !desc(p->schema) ||
            !has(p->alloc, slot) || has(p->quarantine, slot) || p->generation[slot] != generation)
        return (Resolved){0};
    return (Resolved){p, slot};
}

static void *alloc(CRA *a, size_t n) {
    if (n > SIZE_MAX - a->bytes) return NULL;
    if (a->fault == 0) { a->fault = SIZE_MAX; return NULL; }
    void *p = calloc(1, n);
    if (p) {
        if (a->fault != SIZE_MAX) a->fault--;
        a->bytes += n;
        if (a->bytes > a->total_peak) a->total_peak = a->bytes;
        a->allocations++;
    }
    return p;
}

static void release(CRA *a, void *p, size_t n) {
    if (!p) return;
    free(p);
    a->bytes -= n;
}

/* Stage vector growth without changing the old vector; callers commit or unwind. */
static CRAResult reserve(CRA *a, Vec old, size_t want, size_t limit, size_t unit, Vec *next) {
    *next = old;
    if (want > limit || want > SIZE_MAX / unit) return CRA_LIMIT;
    if (want <= old.cap) return CRA_OK;
    size_t cap = old.cap ? old.cap : (limit < 8 ? limit : 8);
    while (cap < want) cap = cap <= limit / 2 ? cap * 2 : limit;
    if (cap > SIZE_MAX / unit) cap = want;
    void *data = alloc(a, cap * unit);
    if (!data) return CRA_OOM;
    if (old.cap) memcpy(data, old.data, old.cap * unit);
    *next = (Vec){data, cap};
    return CRA_OK;
}

static void commit(CRA *a, Vec *old, Vec next, size_t unit) {
    if (next.data != old->data) release(a, old->data, old->cap * unit);
    *old = next;
}

static void unwind(CRA *a, Vec old, Vec next, size_t unit) {
    if (next.data != old.data) release(a, next.data, next.cap * unit);
}

CRA *cra_open(uint32_t owner, CRALimits limits) {
    if (!owner || !limits.pages || limits.pages > PAGES || !limits.roots || !limits.pending ||
            !limits.generation || limits.generation > CRA_GENERATION_MAX || last_arena == ARENAS ||
            !desc_valid(desc(CRA_PAIR)) || !desc_valid(desc(CRA_MIX))) return NULL;
    CRA *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->owner = owner;
    a->id = ++last_arena;
    a->limit = limits;
    a->fault = SIZE_MAX;
    a->bytes = a->total_peak = sizeof *a;
    a->allocations = 1;
    return a;
}

static void page_release(CRA *a, size_t index) {
    Page *p = pages(a)[index];
    pages(a)[index] = NULL; /* Tombstones cannot route an old ID to new backing. */
    UNPOISON(p->payload, sizeof p->payload);
    release(a, p, sizeof *p);
}

void cra_close(CRA *a) {
    if (!a) return;
    release(a, a->strong.data, a->strong.cap * sizeof(CRARef));
    release(a, a->weak.data, a->weak.cap * sizeof(CRARef));
    release(a, a->work.data, a->work.cap * sizeof(Resolved));
    for (size_t i = 0; i < a->issued; ++i) if (pages(a)[i]) page_release(a, i);
    release(a, a->directory.data, a->directory.cap * sizeof(Page *));
    free(a);
}

static size_t find_slot(const CRA *a, CRASchema schema, unsigned *slot) {
    for (size_t i = 0; i < a->issued; ++i) {
        Page *p = pages(a)[i];
        if (!p || p->schema != schema || p->live == SLOTS) continue;
        for (unsigned j = 0; j < SLOTS; ++j) {
            if (!has(p->alloc, j) && !has(p->quarantine, j) && p->generation[j] < a->limit.generation) {
                *slot = j;
                return i;
            }
        }
    }
    *slot = 0;
    return a->issued;
}

CRAResult cra_new(CRA *a, uint32_t owner, CRASchema schema, size_t root, CRARef *out) {
    if (!authorized(a, owner) || !out || !desc(schema)) return CRA_INVALID;
    if (root >= a->limit.roots) return CRA_LIMIT;
    unsigned slot;
    size_t index = find_slot(a, schema, &slot), new_page = index == a->issued;
    if (new_page && index == a->limit.pages) return CRA_LIMIT;
    Vec roots, dir = a->directory;
    CRAResult r = reserve(a, a->strong, root + 1, a->limit.roots, sizeof(CRARef), &roots);
    if (r != CRA_OK) return r;
    if (new_page) r = reserve(a, a->directory, index + 1, a->limit.pages, sizeof(Page *), &dir);
    Page *p = r != CRA_OK ? NULL : new_page ? alloc(a, sizeof *p) : pages(a)[index];
    if (!p) {
        unwind(a, a->strong, roots, sizeof(CRARef));
        unwind(a, a->directory, dir, sizeof(Page *));
        return r == CRA_OK ? CRA_OOM : r;
    }
    if (new_page) {
        p->schema = schema;
        p->owner = owner;
        p->arena = a->id;
        POISON(p->payload, sizeof p->payload);
        commit(a, &a->directory, dir, sizeof(Page *));
        pages(a)[a->issued++] = p;
    }
    UNPOISON(p->payload[slot], STRIDE);
    memset(p->payload[slot], 0, STRIDE); /* Private nil is integer 0. */
    p->generation[slot]++;
    p->alloc[slot / 64] |= bit(slot);
    p->live++;
    commit(a, &a->strong, roots, sizeof(CRARef));
    *out = ((CRARef *)a->strong.data)[root] = encode(a, index, slot);
    return CRA_OK;
}

static int root_kind(CRARoot kind) { return kind == CRA_STRONG || kind == CRA_WEAK; }

CRAResult cra_set_root(CRA *a, uint32_t owner, CRARoot kind, size_t root, CRARef ref) {
    if (!authorized(a, owner) || !root_kind(kind) || (ref && !resolve(a, ref).page)) return CRA_INVALID;
    if (root >= a->limit.roots) return CRA_LIMIT;
    Vec *v = kind == CRA_STRONG ? &a->strong : &a->weak, next;
    if (!ref && root >= v->cap) return CRA_OK;
    CRAResult r = reserve(a, *v, root + 1, a->limit.roots, sizeof(CRARef), &next);
    if (r != CRA_OK) return r;
    commit(a, v, next, sizeof(CRARef));
    ((CRARef *)v->data)[root] = ref;
    return CRA_OK;
}

CRARef cra_get_root(const CRA *a, uint32_t owner, CRARoot kind, size_t root) {
    if (!authorized(a, owner) || !root_kind(kind)) return 0;
    Vec v = kind == CRA_STRONG ? a->strong : a->weak;
    return root < v.cap ? ((const CRARef *)v.data)[root] : 0;
}

static unsigned char *field(Resolved h, size_t field_index, const Edge **edge) {
    if (!h.page) return NULL;
    const Desc *d = desc(h.page->schema);
    if (edge) {
        if (field_index >= d->nedges) return NULL;
        *edge = &d->edges[field_index];
        return h.page->payload[h.slot] + (*edge)->offset;
    }
    return field_index < d->nscalars ? h.page->payload[h.slot] + d->scalars[field_index] : NULL;
}

CRAResult cra_set_edge(CRA *a, uint32_t owner, CRARef holder, size_t index, CRARef ref) {
    if (!authorized(a, owner)) return CRA_INVALID;
    const Edge *edge;
    unsigned char *dst = field(resolve(a, holder), index, &edge);
    if (!dst) return CRA_INVALID;
    if (ref) {
        Resolved child = resolve(a, ref);
        if (!child.page || child.page->schema != edge->target) return CRA_INVALID;
    }
    memcpy(dst, &ref, sizeof ref);
    return CRA_OK;
}

CRAResult cra_get_edge(const CRA *a, uint32_t owner, CRARef holder, size_t index, CRARef *out) {
    if (!authorized(a, owner) || !out) return CRA_INVALID;
    const Edge *unused;
    const unsigned char *src = field(resolve(a, holder), index, &unused);
    if (!src) return CRA_INVALID;
    memcpy(out, src, sizeof *out);
    return CRA_OK;
}

CRAResult cra_set_scalar(CRA *a, uint32_t owner, CRARef holder, size_t index, uint64_t bits) {
    if (!authorized(a, owner)) return CRA_INVALID;
    unsigned char *dst = field(resolve(a, holder), index, NULL);
    if (!dst) return CRA_INVALID;
    memcpy(dst, &bits, sizeof bits);
    return CRA_OK;
}

CRAResult cra_get_scalar(const CRA *a, uint32_t owner, CRARef holder, size_t index, uint64_t *out) {
    if (!authorized(a, owner) || !out) return CRA_INVALID;
    const unsigned char *src = field(resolve(a, holder), index, NULL);
    if (!src) return CRA_INVALID;
    memcpy(out, src, sizeof *out);
    return CRA_OK;
}

int cra_live(const CRA *a, uint32_t owner, CRARef ref) {
    return authorized(a, owner) && resolve(a, ref).page != NULL;
}

static CRAResult enqueue(CRA *a, CRARef ref, const Edge *edge, size_t *n) {
    if (!ref) return CRA_OK;
    Resolved h = resolve(a, ref);
    if (!h.page || (edge && h.page->schema != edge->target)) return CRA_INVALID;
    if (has(h.page->mark, h.slot)) return CRA_OK;
    Vec next;
    CRAResult r = reserve(a, a->work, *n + 1, a->limit.pending, sizeof(Resolved), &next);
    if (r != CRA_OK) return r;
    size_t overlap = next.cap + (next.data != a->work.data ? a->work.cap : 0);
    if (overlap * sizeof(Resolved) > a->work_peak) a->work_peak = overlap * sizeof(Resolved);
    commit(a, &a->work, next, sizeof(Resolved));
    h.page->mark[h.slot / 64] |= bit(h.slot);
    ((Resolved *)a->work.data)[(*n)++] = h;
    return CRA_OK;
}

static CRAResult trace(CRA *a) {
    size_t n = 0;
    for (size_t i = 0; i < a->strong.cap; ++i) {
        CRAResult r = enqueue(a, ((CRARef *)a->strong.data)[i], NULL, &n);
        if (r != CRA_OK) return r;
    }
    while (n) {
        Resolved h = ((Resolved *)a->work.data)[--n];
        const Desc *d = desc(h.page->schema);
        for (unsigned i = 0; i < d->nedges; ++i) {
            const Edge *edge = d->edges + i;
            CRARef target;
            memcpy(&target, h.page->payload[h.slot] + edge->offset, sizeof target);
            CRAResult r = enqueue(a, target, edge, &n);
            if (r != CRA_OK) return r;
        }
    }
    return CRA_OK;
}

static void sweep(CRA *a) {
    for (size_t i = 0; i < a->issued; ++i) {
        Page *p = pages(a)[i];
        if (p) for (size_t w = 0; w < MAP_WORDS; ++w) p->quarantine[w] = p->alloc[w] & ~p->mark[w];
    }
    /* Quarantined refs no longer resolve. Clear every weak observation before freeing. */
    for (size_t i = 0; i < a->weak.cap; ++i) {
        CRARef *ref = (CRARef *)a->weak.data + i;
        if (*ref && !resolve(a, *ref).page) *ref = 0;
    }
    for (size_t i = 0; i < a->issued; ++i) {
        Page *p = pages(a)[i];
        if (!p) continue;
        for (unsigned j = 0; j < SLOTS; ++j) {
            if (!has(p->quarantine, j)) continue;
            POISON(p->payload[j], STRIDE);
            p->alloc[j / 64] &= ~bit(j);
            p->live--;
        }
        memset(p->quarantine, 0, sizeof p->quarantine);
        if (!p->live) page_release(a, i);
    }
}

CRAResult cra_collect(CRA *a, uint32_t owner) {
    if (!authorized(a, owner)) return CRA_INVALID;
    CRAResult r = trace(a);
    /* Entries contain internal page addresses: never retain them through retirement. */
    if (a->work.cap) memset(a->work.data, 0, a->work.cap * sizeof(Resolved));
    if (r == CRA_OK) sweep(a);
    for (size_t i = 0; i < a->issued; ++i) {
        Page *p = pages(a)[i];
        if (p) memset(p->mark, 0, sizeof p->mark);
    }
    return r;
}

CRAStats cra_stats(const CRA *a) {
    CRAStats s = {0};
    if (!a) return s;
    s.state = sizeof *a;
    s.descriptors = sizeof descriptors;
    s.shared_state = sizeof last_arena;
    s.directory = a->directory.cap * sizeof(Page *);
    s.roots = a->strong.cap * sizeof(CRARef);
    s.weak = a->weak.cap * sizeof(CRARef);
    s.work = a->work.cap * sizeof(Resolved);
    s.work_peak = a->work_peak;
    s.total = a->bytes + s.descriptors + s.shared_state;
    s.total_peak = a->total_peak + s.descriptors + s.shared_state;
    s.allocations = a->allocations;
    for (size_t i = 0; i < a->issued; ++i) {
        Page *p = pages(a)[i];
        if (!p) { s.tombstones++; continue; }
        s.pages++;
        s.live += p->live;
        for (unsigned j = 0; j < SLOTS; ++j)
            s.exhausted += !has(p->alloc, j) && p->generation[j] == a->limit.generation;
    }
    s.capacity = s.pages * SLOTS;
    s.page_bytes = s.pages * sizeof(Page);
    s.slot_bytes = s.capacity * STRIDE;
    s.page_metadata = s.pages * offsetof(Page, payload);
    s.page_tail = s.page_bytes - s.slot_bytes - s.page_metadata;
    return s;
}

void cra_fault_after(CRA *a, size_t n) { a->fault = n; }

#ifdef CRA_TESTING
CRAResult cra_test_corrupt_edge(CRA *a, uint32_t owner, CRARef holder, size_t index, CRARef bits) {
    if (!authorized(a, owner)) return CRA_INVALID;
    const Edge *unused;
    unsigned char *dst = field(resolve(a, holder), index, &unused);
    if (!dst) return CRA_INVALID;
    memcpy(dst, &bits, sizeof bits);
    return CRA_OK;
}
#endif
