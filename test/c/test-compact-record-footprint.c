/* AI-authored stage 1: semantics only, not a memory measurement. */
#include "compact_footprint_control.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Static test storage is not scanned by either collector. Only integer IDs
 * enter the BFS; non-owning backend identities are checked after census. */
static struct {
    unsigned born, roots[CF_SLOTS], weak[CF_SLOTS];
    unsigned edges[CF_NODES + 1][2], queue[CF_NODES];
    unsigned char seen[CF_NODES + 1];
    CFRef refs[CF_NODES + 1];
} model;

enum { COHORTS = 6, WIDTH = 143, TEMP = CF_SLOTS - 1 };

static void root(CFBackend *b, unsigned slot, unsigned id) {
    assert(id <= model.born);
    model.roots[slot] = id;
    cf_root(b, slot, model.refs[id]);
}

static void weak(CFBackend *b, unsigned slot, unsigned id) {
    assert(id && id <= model.born);
    model.weak[slot] = id;
    cf_weak(b, slot, model.refs[id]);
}

static void birth(CFBackend *b, unsigned id, unsigned left, unsigned right, unsigned dest) {
    assert(id == model.born + 1 && id <= CF_NODES && left < id && right < id);
    assert(dest != TEMP && !model.roots[TEMP]);
    model.born = id;
    model.edges[id][0] = left;
    model.edges[id][1] = right;
    model.refs[id] = cf_birth(b, TEMP, model.refs[left], model.refs[right], id + 0.5);
    assert(model.refs[id]);
    root(b, dest, id);
    root(b, TEMP, 0);
}

static void edge(CFBackend *b, unsigned from, unsigned field, unsigned to) {
    assert(from && from <= model.born && field < 2 && to && to <= model.born);
    model.edges[from][field] = to;
    cf_edge(b, model.refs[from], field, model.refs[to]);
}

static void visit(unsigned id, size_t *tail) {
    if (!id || model.seen[id]) return;
    assert(id <= model.born && *tail < CF_NODES);
    model.seen[id] = 1;
    model.queue[(*tail)++] = id;
}

static void checkpoint(CFBackend *b, const char *label, unsigned known_live) {
    size_t tail = 0, nroot = 0, nweak = 0;
    memset(model.seen, 0, sizeof model.seen);
    for (unsigned r = 0; r < CF_SLOTS; ++r) {
        visit(model.roots[r], &tail);
        nroot += model.roots[r] != 0;
    }
    for (size_t head = 0; head < tail; ++head) {
        const unsigned id = model.queue[head];
        for (unsigned e = 0; e < 2; ++e) visit(model.edges[id][e], &tail);
    }
    assert(tail == known_live);
    cf_collect(b);
    /* Census first: no stale value gets unwrapped for field checks. */
    cf_census(b, model.born, model.refs, model.seen, tail);
    for (unsigned r = 0; r < CF_SLOTS; ++r)
        assert(cf_strong(b, r) == model.refs[model.roots[r]]);
    for (unsigned w = 0; w < b->weak_count; ++w) {
        if (!model.seen[model.weak[w]]) model.weak[w] = 0;
        assert(cf_getweak(b, w) == model.refs[model.weak[w]]);
        nweak += model.weak[w] != 0;
    }
    for (size_t i = 0; i < tail; ++i) {
        const unsigned id = model.queue[i];
        const CFRef ref = model.refs[id];
        for (unsigned e = 0; e < 2; ++e)
            assert(cf_child(b, ref, e) == model.refs[model.edges[id][e]]);
        assert(cf_scalar(b, ref) == id + 0.5);
    }
    printf("checkpoint=%s live=%zu strong=%zu weak=%zu collections=%u", label,
           tail, nroot, nweak, b->major_count);
    if (b->kind != CF_CRA) printf(" vm_cycle=%u", b->cycle);
    puts("");
    fflush(stdout);
}

static void dag(CFBackend *b, int empty) {
    static const unsigned weak_ids[] = {1, 35, 71, 143};
    static const unsigned keep[] = {143, 71, 35, 1, 0};
    static const char *const labels[] = {"dense", "half", "quarter", "one-per-cohort", "retired"};
    if (!empty) {
        for (unsigned p = 0; p < COHORTS; ++p) {
            for (unsigned k = 1; k <= WIDTH; ++k) {
                const unsigned id = p * WIDTH + k;
                birth(b, id, k > 1 ? id - 1 : 0, k > 2 ? id - 2 : 0, 2 * p);
                for (unsigned w = 0; w < sizeof weak_ids / sizeof *weak_ids; ++w)
                    if (id == weak_ids[w]) weak(b, 2 * w, id);
                if (id == 1) checkpoint(b, "tiny", 1);
            }
        }
    } else {
        checkpoint(b, "tiny", 0);
    }
    for (unsigned step = 0; step < sizeof keep / sizeof *keep; ++step) {
        if (!empty)
            for (unsigned p = 0; p < COHORTS; ++p)
                root(b, 2 * p, keep[step] ? p * WIDTH + keep[step] : 0);
        checkpoint(b, labels[step], empty ? 0 : COHORTS * keep[step]);
    }
}

static void deep(CFBackend *b, int empty) {
    if (!empty) {
        for (unsigned id = 1; id <= CF_DEEP; ++id) birth(b, id, id - 1, 0, 0);
        edge(b, 1, 0, CF_DEEP);
        edge(b, CF_DEEP, 1, CF_DEEP);
        edge(b, 10, 1, 1);
        root(b, 2, CF_DEEP);
        weak(b, 0, 123);
        birth(b, CF_DEEP + 1, 0, 0, 4);
        birth(b, CF_DEEP + 2, CF_DEEP + 1, 0, 6);
        edge(b, CF_DEEP + 1, 0, CF_DEEP + 2);
        weak(b, 2, CF_DEEP + 1);
        root(b, 4, 0);
        root(b, 6, 0);
    }
    checkpoint(b, "deep-duplicate", empty ? 0 : CF_DEEP);
    root(b, 2, 0);
    checkpoint(b, "deep-one-root", empty ? 0 : CF_DEEP);
    root(b, 0, 0);
    checkpoint(b, "deep-retired", 0);
}

int main(int argc, char **argv) {
    if (argc != 4) goto usage;
    CFKind kind;
    if (!strcmp(argv[1], "cra")) kind = CF_CRA;
    else if (!strcmp(argv[1], "tuple")) kind = CF_TUPLE;
    else if (!strcmp(argv[1], "array")) kind = CF_ARRAY;
    else goto usage;
    const int is_deep = !strcmp(argv[2], "deep");
    if ((!is_deep && strcmp(argv[2], "dag")) || (is_deep && kind == CF_TUPLE)) goto usage;
    const int empty = !strcmp(argv[3], "empty");
    if (!empty && strcmp(argv[3], "populated")) goto usage;
    CFBackend b;
    cf_open(&b, kind, empty ? 0 : is_deep ? 3 : 7);
    printf("backend=%s stream=%s population=%s stage=semantics-only\n", cf_name(kind), argv[2], argv[3]);
    if (is_deep) deep(&b, empty);
    else dag(&b, empty);
    cf_close(&b);
    return 0;

usage:
    fputs("usage: test-compact-record-footprint cra|tuple|array dag|deep populated|empty\n"
          "       tuple deep is not applicable\n", stderr);
    return 2;
}
