/* AI-authored Stage 2B.1 CRA-only request and semantic checks. */
#include "compact-footprint-alloc-ledger.h"
#include "compact_record_arena.h"
#include <mach-o/ldsyms.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OWNER UINT32_C(1)
enum { STATE = 152, DESCRIPTORS = 48, SHARED = 2, PAGE = 4096, SLOTS = 143,
       WIDTH = 143, COHORTS = 6, NODES = WIDTH * COHORTS, ROOTS = 32, TEMP = 15,
       D4 = 32, V8 = 64, W8 = 128 };
_Static_assert(sizeof(void *) == 8 && sizeof(CRARef) == 8, "qualified arm64 layout required");

typedef struct {
    size_t objects, pages, tombs, dir, roots, weak, work, work_peak, allocs, retires;
    size_t transient; /* exact phase heap high-water, excluding CRA fixed bytes */
} Expect;

typedef struct {
    unsigned born, roots[ROOTS], weak[ROOTS];
    unsigned edges[NODES + 1][2], queue[NODES];
    unsigned char seen[NODES + 1];
    CRARef refs[NODES + 1];
} Oracle;

typedef struct {
    const char *label;
    Expect want;
    CFASnapshot heap;
    size_t slots, page_metadata, page_tail;
} Row;

static struct {
    Row rows[12];
    CFASnapshot closed;
    size_t n, fixed, high, prior, success;
    unsigned phase;
    int active;
} receipt;
static Oracle oracle;

/* On failure, no diagnostics until the epoch has stopped. The stop API
 * returns fault bits and deliberately does not write a partial snapshot. */
static _Noreturn void fail(unsigned line, unsigned result) {
    unsigned stop = receipt.active ? cfa_sample(&receipt.closed, 1) : 0;
    if (stop == CFA_CONTROL) _Exit(5);
    fprintf(stderr, "cra-ledger: refused line=%u result=%u faults=%u\n", line, result, stop);
    exit(4);
}

#define REQUIRE(x) do { if (!(x)) fail(__LINE__, 0); } while (0)
#define OK(x) REQUIRE((x) == CRA_OK)
#define CONTROL(x) do { unsigned result_ = (x); if (result_) fail(__LINE__, result_); } while (0)

static size_t requested(Expect e) {
    return STATE + e.dir + e.roots + e.weak + e.work + e.pages * PAGE;
}

static size_t max(size_t a, size_t b) { return a > b ? a : b; }

static int same(CFASnapshot a, CFASnapshot b) {
    return a.current == b.current && a.peak == b.peak && a.phase_peak == b.phase_peak &&
           a.live == b.live && a.successes == b.successes && a.retires == b.retires &&
           a.null_frees == b.null_frees && a.table_bss == b.table_bss &&
           a.other_observer_bss == b.other_observer_bss && a.phase == b.phase;
}

static void root_to(CRA *a, CRARoot kind, unsigned slot, unsigned id) {
    REQUIRE(slot < ROOTS && id <= oracle.born);
    OK(cra_set_root(a, OWNER, kind, slot, oracle.refs[id]));
    (kind == CRA_STRONG ? oracle.roots : oracle.weak)[slot] = id;
}

static void birth(CRA *a, CRASchema schema, unsigned id, unsigned slot) {
    REQUIRE(id == oracle.born + 1 && id <= NODES && slot < ROOTS);
    OK(cra_new(a, OWNER, schema, slot, &oracle.refs[id]));
    ++oracle.born;
    oracle.roots[slot] = id;
}

static void edge(CRA *a, unsigned from, unsigned field, unsigned to) {
    REQUIRE(from && from <= oracle.born && field < 2 && to <= oracle.born);
    OK(cra_set_edge(a, OWNER, oracle.refs[from], field, oracle.refs[to]));
    oracle.edges[from][field] = to;
}

static void visit(unsigned id, size_t *tail) {
    if (!id || oracle.seen[id]) return;
    REQUIRE(id <= oracle.born && *tail < NODES);
    oracle.seen[id] = 1;
    oracle.queue[(*tail)++] = id;
}

static void collect(CRA *a, size_t expected) {
    size_t tail = 0;
    memset(oracle.seen, 0, sizeof oracle.seen);
    for (unsigned i = 0; i < ROOTS; ++i) visit(oracle.roots[i], &tail);
    for (size_t head = 0; head < tail; ++head) {
        unsigned id = oracle.queue[head];
        for (unsigned f = 0; f < 2; ++f) visit(oracle.edges[id][f], &tail);
    }
    REQUIRE(tail == expected);
    OK(cra_collect(a, OWNER));
    for (unsigned id = 1; id <= oracle.born; ++id)
        REQUIRE(cra_live(a, OWNER, oracle.refs[id]) == oracle.seen[id]);
    for (unsigned i = 0; i < ROOTS; ++i)
        if (!oracle.seen[oracle.weak[i]]) oracle.weak[i] = 0;
}

static void check_roots(const CRA *a) {
    for (unsigned i = 0; i < ROOTS; ++i) {
        REQUIRE(cra_get_root(a, OWNER, CRA_STRONG, i) == oracle.refs[oracle.roots[i]]);
        REQUIRE(cra_get_root(a, OWNER, CRA_WEAK, i) == oracle.refs[oracle.weak[i]]);
    }
}

static void record(CRA *a, const char *label, Expect e) {
    REQUIRE(receipt.n < sizeof receipt.rows / sizeof *receipt.rows);
    Row *r = &receipt.rows[receipt.n++];
    CFASnapshot *h = &r->heap, after;
    CONTROL(cfa_sample(h, 0));
    CRAStats s = cra_stats(a);
    check_roots(a);
    CONTROL(cfa_sample(&after, 0));
    REQUIRE(same(*h, after));
    size_t current = requested(e);
    size_t phase_peak = max(max(receipt.prior, current), e.transient);
    receipt.high = max(receipt.high, phase_peak);
    size_t live = 1 + e.pages + (size_t)!!e.dir + (size_t)!!e.roots + (size_t)!!e.weak +
                  (size_t)!!e.work;
    REQUIRE(h->phase == receipt.phase && h->phase_peak == phase_peak && h->peak == receipt.high);
    REQUIRE(h->current == current && h->live == live && h->successes == e.allocs &&
            h->retires == e.retires && h->successes == h->live + h->retires && !h->null_frees);
    REQUIRE(s.descriptors == DESCRIPTORS && s.shared_state == SHARED);
    size_t fixed = s.descriptors + s.shared_state;
    REQUIRE(h->current + fixed == s.total && h->peak + fixed == s.total_peak);
    REQUIRE(h->successes == s.allocations);
    REQUIRE(s.state + s.directory + s.roots + s.weak + s.work + s.page_bytes == h->current);
    REQUIRE(s.state == STATE && s.directory == e.dir && s.roots == e.roots && s.weak == e.weak &&
            s.work == e.work && s.work_peak == e.work_peak);
    REQUIRE(s.pages == e.pages && s.page_bytes == e.pages * PAGE && s.tombstones == e.tombs &&
            s.live == e.objects && s.capacity == e.pages * SLOTS && !s.exhausted);
    REQUIRE(s.slot_bytes == s.capacity * 24 && s.page_metadata == e.pages * 664 &&
            !s.page_tail && s.page_bytes == s.slot_bytes + s.page_metadata + s.page_tail);
    r->label = label;
    r->want = e;
    r->slots = s.capacity;
    r->page_metadata = s.page_metadata;
    r->page_tail = s.page_tail;
    receipt.fixed = fixed;
    receipt.success = h->successes;
    receipt.prior = current;
    CONTROL(cfa_phase());
    ++receipt.phase;
}

static Expect opened(void) { return (Expect){.allocs = 1}; }

static void empty(CRA *a) {
    collect(a, 0);
    record(a, "empty-collected", opened());
}

static void small(CRA *a) {
    birth(a, CRA_PAIR, 1, 0);
    Expect e = {.objects = 1, .pages = 1, .dir = D4, .roots = V8, .allocs = 4};
    record(a, "small-new", e);
    collect(a, 1);
    e.work = e.work_peak = W8;
    ++e.allocs;
    record(a, "small-kept", e);
    root_to(a, CRA_STRONG, 0, 0);
    collect(a, 0);
    e.objects = e.pages = 0;
    e.tombs = e.retires = 1;
    record(a, "small-retired", e);
}

static void dag_check(CRA *a, const char *name, Expect e) {
    collect(a, e.objects);
    CFASnapshot before, after;
    CONTROL(cfa_sample(&before, 0));
    for (unsigned id = 1; id <= oracle.born; ++id) {
        if (!oracle.seen[id]) continue;
        CRARef ref;
        uint64_t bits, expected;
        const double value = id + 0.5;
        memcpy(&expected, &value, sizeof expected);
        OK(cra_get_scalar(a, OWNER, oracle.refs[id], 0, &bits));
        REQUIRE(bits == expected);
        for (unsigned f = 0; f < 2; ++f) {
            OK(cra_get_edge(a, OWNER, oracle.refs[id], f, &ref));
            REQUIRE(ref == oracle.refs[oracle.edges[id][f]]);
        }
    }
    CONTROL(cfa_sample(&after, 0));
    REQUIRE(same(before, after));
    record(a, name, e);
}

static void dag(CRA *a) {
    static const unsigned weak_ids[] = {1, 35, 71, 143};
    static const unsigned keep[] = {143, 71, 35, 1, 0};
    static const char *const names[] = {"dense", "half", "quarter", "one-per-cohort", "retired"};
    Expect e = {.objects = 1, .pages = 1, .dir = V8, .roots = 2 * V8, .weak = V8,
                .work = W8, .work_peak = W8, .allocs = 6};
    for (unsigned p = 0; p < COHORTS; ++p) {
        for (unsigned k = 1; k <= WIDTH; ++k) {
            unsigned id = p * WIDTH + k;
            birth(a, CRA_PAIR, id, TEMP);
            edge(a, id, 0, k > 1 ? id - 1 : 0);
            edge(a, id, 1, k > 2 ? id - 2 : 0);
            const double value = id + 0.5;
            uint64_t bits;
            memcpy(&bits, &value, sizeof bits);
            OK(cra_set_scalar(a, OWNER, oracle.refs[id], 0, bits));
            root_to(a, CRA_STRONG, 2 * p, id);
            root_to(a, CRA_STRONG, TEMP, 0);
            for (unsigned w = 0; w < sizeof weak_ids / sizeof *weak_ids; ++w)
                if (id == weak_ids[w]) root_to(a, CRA_WEAK, 2 * w, id);
            if (id == 1) dag_check(a, "tiny", e);
        }
    }
    for (unsigned step = 0; step < sizeof keep / sizeof *keep; ++step) {
        for (unsigned p = 0; p < COHORTS; ++p)
            root_to(a, CRA_STRONG, 2 * p, keep[step] ? p * WIDTH + keep[step] : 0);
        e.objects = COHORTS * keep[step];
        e.pages = keep[step] ? COHORTS : 0;
        e.tombs = COHORTS - e.pages;
        /* Six roots, then the two-back DAG leaves at most 77 pending. The
         * largest growth holds W64 and W128 simultaneously. */
        e.work = 16 * W8;
        e.work_peak = 24 * W8;
        e.allocs = 15;
        e.retires = 4 + e.tombs;
        e.transient = step == 0 ? requested(e) + 8 * W8 : 0;
        dag_check(a, names[step], e);
    }
}

static void new_oom(CRA *a, size_t staged) {
    CRARef out = UINT64_MAX;
    cra_fault_after(a, staged);
    REQUIRE(cra_new(a, OWNER, CRA_PAIR, 0, &out) == CRA_OOM && out == UINT64_MAX);
    const size_t staged_bytes[] = {0, V8, V8 + D4};
    REQUIRE(staged < sizeof staged_bytes / sizeof *staged_bytes);
    Expect e = {.allocs = 1 + staged, .retires = staged, .transient = STATE + staged_bytes[staged]};
    record(a, "new-injected-oom", e);
    birth(a, CRA_PAIR, 1, 0);
    e = (Expect){.objects = 1, .pages = 1, .dir = D4, .roots = V8,
                 .allocs = 4 + staged, .retires = staged};
    REQUIRE(cra_live(a, OWNER, oracle.refs[1]));
    record(a, "new-retry", e);
}

static void mark_oom(CRA *a) {
    for (unsigned i = 1; i <= 19; ++i) birth(a, CRA_PAIR, i, i);
    birth(a, CRA_MIX, 20, 20);
    edge(a, 1, 0, 18);
    root_to(a, CRA_WEAK, 0, 20);
    root_to(a, CRA_STRONG, 20, 0);
    Expect e = {.objects = 20, .pages = 2, .dir = D4, .roots = 4 * V8, .weak = V8,
                .allocs = 8, .retires = 2};
    record(a, "mark-seeded", e);
    cra_fault_after(a, 1);
    REQUIRE(cra_collect(a, OWNER) == CRA_OOM);
    CRARef child;
    OK(cra_get_edge(a, OWNER, oracle.refs[1], 0, &child));
    REQUIRE(child == oracle.refs[18]);
    for (unsigned i = 1; i <= 20; ++i) REQUIRE(cra_live(a, OWNER, oracle.refs[i]));
    e.work = e.work_peak = W8;
    ++e.allocs;
    record(a, "mark-injected-oom", e);
    root_to(a, CRA_STRONG, 2, 0); /* Detect stale marks surviving failure. */
    collect(a, 18);
    REQUIRE(!cra_live(a, OWNER, oracle.refs[2]) && !cra_live(a, OWNER, oracle.refs[20]));
    OK(cra_get_edge(a, OWNER, oracle.refs[1], 0, &child));
    REQUIRE(child == oracle.refs[18]);
    e.objects = 18;
    e.pages = e.tombs = 1;
    e.work = 4 * W8;
    e.work_peak = 6 * W8;
    e.allocs += 2;
    e.retires += 3;
    e.transient = requested(e) + PAGE + 2 * W8;
    record(a, "mark-retry", e);
}

static void vector_overlap(CRA *a) {
    birth(a, CRA_PAIR, 1, 0);
    root_to(a, CRA_WEAK, 0, 1);
    Expect e = {.objects = 1, .pages = 1, .dir = D4, .roots = V8, .weak = V8, .allocs = 5};
    record(a, "overlap-seeded", e);
    CRARef out = UINT64_MAX;
    cra_fault_after(a, 1);
    REQUIRE(cra_new(a, OWNER, CRA_MIX, 8, &out) == CRA_OOM && out == UINT64_MAX);
    REQUIRE(cra_live(a, OWNER, oracle.refs[1]));
    ++e.allocs;
    ++e.retires;
    e.transient = requested(e) + 2 * V8;
    record(a, "strong-growth-injected-oom", e);
    root_to(a, CRA_WEAK, 8, 1);
    e.weak = 2 * V8;
    ++e.allocs;
    ++e.retires;
    e.transient = requested(e) + V8;
    record(a, "weak-growth", e);
    birth(a, CRA_MIX, 2, 8);
    e.objects = e.pages = 2;
    e.roots = 2 * V8;
    e.allocs += 2;
    ++e.retires;
    e.transient = requested(e) + V8;
    record(a, "strong-growth-retry", e);
}

static void emit(const char *name) {
    printf("scope=CRA allocator=requested-libc-boundaries case=%s table_bss=%zu "
           "other_observer_bss=%zu oracle_bss=%zu receipt_bss=%zu fixed_desc=%u fixed_shared=%u\n",
           name, receipt.closed.table_bss, receipt.closed.other_observer_bss,
           sizeof oracle, sizeof receipt, DESCRIPTORS, SHARED);
    for (size_t i = 0; i < receipt.n; ++i) {
        const Row *r = &receipt.rows[i];
        const Expect *e = &r->want;
        const CFASnapshot *h = &r->heap;
        printf("row=%s phase=%u objects=%zu pages=%zu tombstones=%zu state=%u directory=%zu "
               "roots=%zu weak=%zu work=%zu work_peak=%zu page_bytes=%zu slots=%zu "
               "page_metadata=%zu page_tail=%zu current=%zu peak=%zu phase_peak=%zu "
               "total=%zu total_peak=%zu blocks=%zu calloc=%zu free=%zu free_null=%zu\n",
               r->label, h->phase, e->objects, e->pages, e->tombs, STATE, e->dir,
               e->roots, e->weak, e->work, e->work_peak, e->pages * PAGE, r->slots,
               r->page_metadata, r->page_tail, h->current, h->peak, h->phase_peak,
               h->current + receipt.fixed, h->peak + receipt.fixed, h->live,
               h->successes, h->retires, h->null_frees);
    }
    const CFASnapshot *h = &receipt.closed;
    printf("row=closed phase=%u current=%zu peak=%zu phase_peak=%zu total=%zu total_peak=%zu "
           "blocks=%zu calloc=%zu free=%zu free_null=%zu faults=0\n",
           h->phase, h->current, h->peak, h->phase_peak, h->current + receipt.fixed,
           h->peak + receipt.fixed, h->live, h->successes, h->retires, h->null_frees);
}

int main(int argc, char **argv) {
    static const char *const names[] = {"empty", "small", "dag", "new-oom0", "new-oom1",
                                        "new-oom2", "mark-oom", "vector-overlap"};
    size_t which = 0;
    if (argc == 2)
        while (which < sizeof names / sizeof *names && strcmp(argv[1], names[which])) ++which;
    if (argc != 2 || which == sizeof names / sizeof *names) {
        fputs("usage: cra-ledger empty|small|dag|new-oom0|new-oom1|new-oom2|mark-oom|vector-overlap\n", stderr);
        return 2;
    }
    if (!cfa_arm_v2 || !cfa_sample || !cfa_phase) {
        fputs("cra-ledger: missing inserted observer controls\n", stderr);
        return 3;
    }
    const CRALimits limits = which == 2 ? (CRALimits){160, 16, 256, CRA_GENERATION_MAX}
                                        : (CRALimits){4, ROOTS, 32, CRA_GENERATION_MAX};
    /* Apple arm64 uses an integer-representable plain code address here. */
    REQUIRE(cfa_arm_v2(&_mh_execute_header, (uintptr_t)&main));
    receipt.active = 1;
    CRA *a = cra_open(OWNER, limits);
    REQUIRE(a);
    record(a, "open", opened());
    switch (which) {
        case 0: empty(a); break;
        case 1: small(a); break;
        case 2: dag(a); break;
        case 6: mark_oom(a); break;
        case 7: vector_overlap(a); break;
        default: new_oom(a, which - 3); break;
    }
    cra_close(a);
    unsigned bad = cfa_sample(&receipt.closed, 1);
    receipt.active = 0;
    if (bad == CFA_CONTROL) _Exit(5);
    if (bad) fail(__LINE__, bad);
    const CFASnapshot *h = &receipt.closed;
    REQUIRE(!h->current && !h->live && !h->null_frees && h->peak == receipt.high);
    REQUIRE(h->phase == receipt.phase && h->phase_peak == receipt.prior);
    REQUIRE(h->successes == receipt.success && h->successes == h->retires);
    REQUIRE(receipt.fixed == DESCRIPTORS + SHARED);
    emit(names[which]);
    return 0;
}
