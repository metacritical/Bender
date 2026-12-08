/* AI-authored independent logical-ID oracle and standalone fixture tests. */
#include "compact_record_arena.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef NDEBUG
#error "The standalone fixture requires active test assertions"
#endif

#define OWNER UINT32_C(77)
#define OK(expr) assert((expr) == CRA_OK)

typedef struct { CRARef ref; size_t child[2]; int alive; } Node;
typedef struct {
    Node *v;
    size_t *todo, *root, *weak, count, root_count;
    unsigned char *live;
} Model;

static void *must_alloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    assert(p);
    return p;
}

static Model model_open(size_t count, size_t roots) {
    return (Model){must_alloc(count + 1, sizeof(Node)), must_alloc(count, sizeof(size_t)),
                   must_alloc(roots, sizeof(size_t)), must_alloc(roots, sizeof(size_t)),
                   count, roots, must_alloc(count + 1, 1)};
}

static void model_close(Model m) {
    free(m.v);
    free(m.todo);
    free(m.root);
    free(m.weak);
    free(m.live);
}

static void birth(CRA *a, Model *m, size_t id, CRASchema schema, size_t root) {
    assert(!m->v[id].ref);
    OK(cra_new(a, OWNER, schema, root, &m->v[id].ref));
    m->v[id].alive = 1;
    m->root[root] = id;
}

static void root_to(CRA *a, Model *m, CRARoot kind, size_t root, size_t id) {
    OK(cra_set_root(a, OWNER, kind, root, m->v[id].ref));
    (kind == CRA_STRONG ? m->root : m->weak)[root] = id;
}

static void connect(CRA *a, Model *m, size_t parent, size_t edge, size_t child) {
    OK(cra_set_edge(a, OWNER, m->v[parent].ref, edge, m->v[child].ref));
    m->v[parent].child[edge] = child;
}

static void visit(Model *m, size_t *end, size_t id) {
    if (!id || m->live[id]) return;
    assert(id <= m->count && m->v[id].alive);
    m->live[id] = 1;
    m->todo[(*end)++] = id;
}

/* A logical-ID BFS, independent of the physical handle, descriptors and bitmaps. */
static void check(CRA *a, Model *m) {
    size_t end = 0;
    for (size_t i = 0; i <= m->count; ++i) m->live[i] = 0;
    for (size_t i = 0; i < m->root_count; ++i) visit(m, &end, m->root[i]);
    for (size_t q = 0; q < end; ++q) {
        const Node *n = m->v + m->todo[q];
        visit(m, &end, n->child[0]);
        visit(m, &end, n->child[1]);
    }
    OK(cra_collect(a, OWNER));
    for (size_t i = 1; i <= m->count; ++i) {
        assert(cra_live(a, OWNER, m->v[i].ref) == m->live[i]);
        m->v[i].alive = m->live[i];
    }
    for (size_t i = 0; i < m->root_count; ++i) {
        if (!m->live[m->weak[i]]) m->weak[i] = 0;
        assert(cra_get_root(a, OWNER, CRA_WEAK, i) == m->v[m->weak[i]].ref);
        assert(cra_get_root(a, OWNER, CRA_STRONG, i) == m->v[m->root[i]].ref);
    }
    assert(cra_stats(a).live == end);
}

static CRA *open_arena(size_t pages, size_t pending, uint32_t maxgen) {
    CRA *a = cra_open(OWNER, (CRALimits){pages, 256, pending, maxgen});
    assert(a);
    return a;
}

static void ledger(CRA *a, const char *label) {
    CRAStats s = cra_stats(a);
    assert(s.total == s.state + s.descriptors + s.shared_state + s.directory + s.roots +
                      s.weak + s.work + s.page_bytes);
    assert(s.page_bytes == s.page_metadata + s.slot_bytes + s.page_tail);
    assert(s.total_peak >= s.total && s.work_peak >= s.work);
    printf("%s live=%zu pages=%zu capacity=%zu page_requests=%zu metadata_in_page=%zu tail=%zu "
           "live_payload=%zu unavailable=%zu directory=%zu tombstones=%zu state=%zu desc=%zu "
           "shared=%zu roots=%zu weak=%zu work_retained=%zu work_peak=%zu current=%zu peak=%zu B/live=%.2f\n",
           label, s.live, s.pages, s.capacity, s.page_bytes, s.page_metadata, s.page_tail,
           s.live * 24, s.exhausted, s.directory, s.tombstones, s.state, s.descriptors,
           s.shared_state, s.roots, s.weak, s.work, s.work_peak, s.total, s.total_peak,
           s.live ? (double)s.total / (double)s.live : 0.0);
}

static void deep_and_cyclic(void) {
    enum { N = 20000 };
    CRA *a = open_arena(256, 32, CRA_GENERATION_MAX);
    Model m = model_open(N + 3, 8);
    for (size_t i = 1; i <= N; ++i) {
        birth(a, &m, i, CRA_PAIR, 0);
        connect(a, &m, i, 0, i - 1);
    }
    connect(a, &m, 1, 0, N); /* whole chain becomes a cross-page cycle */
    connect(a, &m, N, 1, N);
    connect(a, &m, 10, 1, 1); /* sharing / revisit */
    root_to(a, &m, CRA_STRONG, 1, N);
    root_to(a, &m, CRA_WEAK, 0, 123);
    birth(a, &m, N + 1, CRA_MIX, 2);
    birth(a, &m, N + 2, CRA_MIX, 3);
    birth(a, &m, N + 3, CRA_MIX, 4);
    connect(a, &m, N + 1, 0, N + 2);
    connect(a, &m, N + 2, 0, N + 1);
    OK(cra_set_scalar(a, OWNER, m.v[N + 1].ref, 0, m.v[N + 3].ref));
    OK(cra_set_scalar(a, OWNER, m.v[N + 1].ref, 1, m.v[N + 3].ref));
    root_to(a, &m, CRA_WEAK, 1, N + 3);
    root_to(a, &m, CRA_STRONG, 3, 0);
    root_to(a, &m, CRA_STRONG, 4, 0);
    check(a, &m);
    assert(!m.v[N + 3].alive); /* scalar words equal a valid former handle */
    uint64_t bits;
    OK(cra_get_scalar(a, OWNER, m.v[N + 1].ref, 1, &bits));
    assert(bits == m.v[N + 3].ref);
    ledger(a, "deep-20k-cycles-two-schemas");
    root_to(a, &m, CRA_STRONG, 0, 0); /* duplicate still protects cycle */
    check(a, &m);
    root_to(a, &m, CRA_STRONG, 1, 0);
    root_to(a, &m, CRA_STRONG, 2, 0);
    check(a, &m);
    assert(cra_stats(a).pages == 0 && cra_stats(a).tombstones > 100);
    ledger(a, "deep-after-retirement");
    model_close(m);
    cra_close(a);
}

static void identity_and_limits(void) {
    CRA *a = open_arena(1, 8, 2), *foreign = open_arena(1, 8, 2);
    CRARef keeper, old, reused, last, other, field, out = 0;
    OK(cra_new(a, OWNER, CRA_PAIR, 0, &keeper));
    OK(cra_new(a, OWNER, CRA_PAIR, 1, &old));
    OK(cra_new(foreign, OWNER, CRA_MIX, 0, &other));
    assert(cra_set_edge(a, OWNER + 1, keeper, 0, old) == CRA_INVALID);
    assert(cra_set_edge(a, OWNER, keeper, 0, other) == CRA_INVALID);
    assert(cra_set_root(a, OWNER, CRA_WEAK, 255, other) == CRA_INVALID);
    assert(cra_set_root(a, OWNER, CRA_STRONG, 0, (keeper & ~UINT64_C(255)) | 255) == CRA_INVALID);
    OK(cra_get_edge(a, OWNER, keeper, 0, &field));
    assert(!field && cra_get_root(a, OWNER, CRA_STRONG, 0) == keeper);
    assert(cra_new(a, OWNER, CRA_MIX, 0, &out) == CRA_LIMIT && !out);
    OK(cra_set_root(a, OWNER, CRA_WEAK, 0, old));
    OK(cra_set_root(a, OWNER, CRA_STRONG, 1, 0));
    OK(cra_collect(a, OWNER));
    assert(!cra_get_root(a, OWNER, CRA_WEAK, 0) && !cra_live(a, OWNER, old));
    OK(cra_new(a, OWNER, CRA_PAIR, 1, &reused));
    assert(reused != old && (old & UINT64_C(0xffffff)) == (reused & UINT64_C(0xffffff)));
    assert(cra_set_edge(a, OWNER, keeper, 0, old) == CRA_INVALID);
    OK(cra_set_root(a, OWNER, CRA_STRONG, 1, 0));
    OK(cra_collect(a, OWNER));
    assert(cra_stats(a).exhausted == 1);
    OK(cra_new(a, OWNER, CRA_PAIR, 1, &last));
    assert((last & UINT64_C(0xffffff)) != (old & UINT64_C(0xffffff)));
    assert(cra_set_root(a, OWNER, CRA_STRONG, 0, reused) == CRA_INVALID);
    OK(cra_set_root(a, OWNER, CRA_STRONG, 0, 0));
    OK(cra_set_root(a, OWNER, CRA_STRONG, 1, 0));
    OK(cra_collect(a, OWNER));
    assert(cra_stats(a).pages == 0 && cra_stats(a).tombstones == 1);
    assert(cra_new(a, OWNER, CRA_PAIR, 0, &out) == CRA_LIMIT && !out);
    OK(cra_collect(foreign, OWNER));
    assert(cra_live(foreign, OWNER, other));
    cra_close(a);
    cra_close(foreign);
}

static void failure_is_atomic(void) {
    CRA *a = open_arena(4, 32, CRA_GENERATION_MAX);
    CRARef out = UINT64_MAX;
    size_t base = cra_stats(a).total;
    for (size_t i = 0; i < 3; ++i) {
        cra_fault_after(a, i); /* strong root resize, directory resize, page backing */
        assert(cra_new(a, OWNER, CRA_PAIR, 0, &out) == CRA_OOM && out == UINT64_MAX);
        CRAStats s = cra_stats(a);
        assert(!s.live && !s.pages && !s.tombstones && s.total == base);
        assert(!cra_get_root(a, OWNER, CRA_STRONG, 0));
    }
    Model m = model_open(20, 32);
    for (size_t i = 1; i <= 19; ++i) birth(a, &m, i, CRA_PAIR, i);
    birth(a, &m, 20, CRA_MIX, 20);
    assert(cra_set_edge(a, OWNER, m.v[1].ref, 0, m.v[20].ref) == CRA_INVALID);
    assert(cra_set_edge(a, OWNER, m.v[20].ref, 0, m.v[1].ref) == CRA_INVALID);
    connect(a, &m, 1, 0, 18);
    root_to(a, &m, CRA_WEAK, 0, 20);
    root_to(a, &m, CRA_STRONG, 20, 0);
    cra_fault_after(a, 1); /* first 8 marks succeed; next worklist growth fails */
    assert(cra_collect(a, OWNER) == CRA_OOM);
    assert(cra_stats(a).live == 20 && cra_get_root(a, OWNER, CRA_WEAK, 0) == m.v[20].ref);
    OK(cra_get_edge(a, OWNER, m.v[1].ref, 0, &out));
    assert(out == m.v[18].ref);
    for (size_t i = 1; i <= 20; ++i) assert(cra_live(a, OWNER, m.v[i].ref));
    root_to(a, &m, CRA_STRONG, 2, 0); /* expose stale marks after rollback */
    check(a, &m);
    assert(!m.v[2].alive && !m.v[20].alive);
    ledger(a, "broad-frontier-after-fault-retry");
    model_close(m);
    cra_close(a);

    a = open_arena(1, 1, CRA_GENERATION_MAX);
    CRARef x, y;
    OK(cra_new(a, OWNER, CRA_PAIR, 0, &x));
    OK(cra_new(a, OWNER, CRA_PAIR, 1, &y));
    assert(cra_collect(a, OWNER) == CRA_LIMIT && cra_stats(a).live == 2);
    OK(cra_set_root(a, OWNER, CRA_STRONG, 1, 0));
    OK(cra_collect(a, OWNER));
    assert(cra_live(a, OWNER, x) && !cra_live(a, OWNER, y));
    cra_close(a);
}

static void densities(void) {
    enum { NP = 6 };
    CRA *a = open_arena(NP, 16, CRA_GENERATION_MAX);
    CRARef ref;
    OK(cra_new(a, OWNER, CRA_PAIR, 0, &ref));
    size_t slots = cra_stats(a).capacity;
    assert(slots > 100 && slots <= 256);
    ledger(a, "tiny-one-live");
    Model m = model_open(slots * NP + 1, NP + 2);
    m.v[1] = (Node){ref, {0, 0}, 1};
    m.root[0] = 1;
    for (size_t p = 0; p < NP; ++p) {
        size_t first = p * slots + 1;
        for (size_t k = p == 0 ? 1 : 0; k < slots; ++k) {
            size_t id = first + k;
            birth(a, &m, id, CRA_PAIR, p);
            if (k) connect(a, &m, id, 0, id - 1);
        }
    }
    const size_t keep[] = {slots, slots / 2, slots / 4, 1};
    const char *names[] = {"dense", "half", "quarter", "one-per-page"};
    for (size_t k = 0; k < sizeof keep / sizeof *keep; ++k) {
        for (size_t p = 0; p < NP; ++p) root_to(a, &m, CRA_STRONG, p, p * slots + keep[k]);
        check(a, &m);
        assert(cra_stats(a).pages == NP && cra_stats(a).live == NP * keep[k]);
        ledger(a, names[k]);
    }
    model_close(m);
    cra_close(a);
}

#ifdef CRA_TESTING
static void invalid_trace_is_atomic(void) {
    CRA *a = open_arena(4, 32, CRA_GENERATION_MAX);
    CRARef root, weak, wrong, observed;
    OK(cra_new(a, OWNER, CRA_PAIR, 0, &root));
    OK(cra_new(a, OWNER, CRA_PAIR, 1, &weak));
    OK(cra_new(a, OWNER, CRA_MIX, 2, &wrong));
    OK(cra_set_root(a, OWNER, CRA_WEAK, 0, weak));
    OK(cra_set_root(a, OWNER, CRA_STRONG, 1, 0));
    OK(cra_set_root(a, OWNER, CRA_STRONG, 2, 0));
    CRARef bad[] = {wrong, UINT64_MAX};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        OK(cra_test_corrupt_edge(a, OWNER, root, 0, bad[i]));
        assert(cra_collect(a, OWNER) == CRA_INVALID);
        assert(cra_get_root(a, OWNER, CRA_STRONG, 0) == root);
        assert(cra_get_root(a, OWNER, CRA_WEAK, 0) == weak);
        OK(cra_get_edge(a, OWNER, root, 0, &observed));
        assert(observed == bad[i] && cra_stats(a).live == 3 && cra_stats(a).pages == 2);
    }
    OK(cra_set_edge(a, OWNER, root, 0, 0));
    OK(cra_collect(a, OWNER));
    assert(cra_live(a, OWNER, root) && !cra_live(a, OWNER, weak) && !cra_live(a, OWNER, wrong));
    assert(!cra_get_root(a, OWNER, CRA_WEAK, 0));
    cra_close(a);
}
#endif

static void arena_identity_exhaustion(void) {
    const CRALimits limits = {1, 1, 1, 1};
    CRA *a;
    CRARef first = 0;
    size_t issued = 0;
    while ((a = cra_open(OWNER, limits)) != NULL) {
        if (!issued) OK(cra_new(a, OWNER, CRA_PAIR, 0, &first));
        else if (issued == 1) {
            CRARef second;
            OK(cra_new(a, OWNER, CRA_PAIR, 0, &second));
            assert(first != second && !cra_live(a, OWNER, first));
        }
        assert(++issued < 4096);
        cra_close(a);
    }
    assert(issued > 4000 && !cra_open(OWNER, limits));
}

int main(void) {
    puts("Standalone compact arena: requested storage only (not allocator usable bytes, OS commitment or RSS).");
    deep_and_cyclic();
    identity_and_limits();
    failure_is_atomic();
    densities();
#ifdef CRA_TESTING
    invalid_trace_is_atomic();
#endif
    arena_identity_exhaustion();
    puts("compact_record_arena: OK");
    return 0;
}
