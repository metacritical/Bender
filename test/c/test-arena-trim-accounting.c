/* AI-authored standalone fault injection for arena trim accounting. */
#include "../../src/core/arena.c"
#include <assert.h>

/* Synthetic mapped storage: no platform reservation or trim call is needed.
 * In particular, this fixture does not model a failed syscall's VM effects. */
typedef struct {
    size_t start, units;
    int accept;
} TrimCall;

static const TrimCall *calls;
static size_t length, next, accepted, previous_trims, previous_units;

static int fake_trim(BenderLaneArena *a, char *p, size_t bytes) {
    assert(next < length);
    TrimCall call = calls[next++];
    assert(p == a->base + call.start * a->unit);
    assert(bytes == call.units * a->unit);
    assert(a->trims == previous_trims + accepted);
    assert(a->trimmed_units == previous_units + accepted);
    for (size_t i = 0; i < bytes; i += BENDER_ARENA_PAGE) {
        assert(bender_arena_page_is_free(a, p + i));
        assert(!bender_arena_page_is_trimmed(a, p + i));
    }
    if (call.accept) accepted += call.units;
    return call.accept;
}

static void check_trim(BenderLaneArena *a, size_t hot, const TrimCall *expected, size_t count) {
    size_t free_pages = a->free_pages, hint = a->free_hint, hw = a->hw, committed = a->committed;
    size_t words = a->free_words, bytes = words * sizeof(*a->free_bits);
    void *bits = malloc(bytes);
    assert(bits);
    memcpy(bits, a->free_bits, bytes);
    calls = expected;
    length = count;
    next = accepted = 0;
    previous_trims = a->trims;
    previous_units = a->trimmed_units;
    size_t result = bender_arena_trim_with(a, hot, fake_trim);
    assert(next == count && result == accepted);
    assert(a->trims == previous_trims + result && a->trimmed_units == previous_units + result);
    assert(a->free_pages == free_pages && a->free_hint == hint && a->hw == hw && a->committed == committed);
    assert(a->free_words == words && !memcmp(bits, a->free_bits, bytes));
    free(bits);
}

static BenderLaneArena fixture(size_t pages, size_t ppu) {
    BenderLaneArena a = {0};
    a.hw = a.committed = a.reserve = pages * BENDER_ARENA_PAGE;
    a.unit = ppu * BENDER_ARENA_PAGE;
    a.base = calloc(1, a.reserve);
    assert(a.base);
    return a;
}

static void mark_free(BenderLaneArena *a, size_t lo, size_t hi) {
    for (size_t i = lo; i < hi; ++i)
        assert(bender_arena_page_put(a, a->base + i * BENDER_ARENA_PAGE));
}

static void clear_fixture(BenderLaneArena *a) {
    free(a->base);
    free(a->free_bits);
    free(a->trim_bits);
}

static void disjoint_runs(size_t ppu) {
    BenderLaneArena a = fixture(6 * ppu, ppu);
    mark_free(&a, 0, 3 * ppu);
    mark_free(&a, 4 * ppu, 6 * ppu);
    check_trim(&a, 2 * ppu, (TrimCall[]){{4, 2, 0}, {0, 3, 0}}, 2);
    check_trim(&a, 2 * ppu, (TrimCall[]){{4, 2, 0}, {0, 3, 1}}, 2);
    for (size_t i = 0; i < 6; ++i)
        assert(bender_arena_page_is_trimmed(&a, a.base + i * a.unit) == (i < 3));
    check_trim(&a, SIZE_MAX, NULL, 0);
    check_trim(&a, ppu, (TrimCall[]){{5, 1, 1}}, 1);
    check_trim(&a, 0, (TrimCall[]){{4, 1, 0}}, 1);
    clear_fixture(&a);
}

static void contiguous_runs(size_t ppu) {
    BenderLaneArena a = fixture(5 * ppu, ppu);
    mark_free(&a, 0, 5 * ppu);
    /* After the run at the budget boundary fails, scan lower in the same run. */
    check_trim(&a, 3 * ppu, (TrimCall[]){{3, 2, 0}, {1, 2, 1}}, 2);
    check_trim(&a, 0, (TrimCall[]){{3, 2, 0}, {0, 1, 1}}, 2);
    clear_fixture(&a);
}

static void partial_unit(void) {
    const size_t ppu = 4;
    BenderLaneArena a = fixture(18 * ppu - 1, ppu);
    mark_free(&a, 15 * ppu, 18 * ppu - 1);
    /* Cross a free bitmap word boundary but never trim the partial tail. */
    check_trim(&a, 0, (TrimCall[]){{15, 2, 1}}, 1);
    assert(!bender_arena_page_is_trimmed(&a, a.base + 17 * a.unit));
    clear_fixture(&a);
}

static void refused_reuse(void) {
    BenderLaneArena a = fixture(4, 4);
    mark_free(&a, 0, 4);
    a.base[0] = 42;
    check_trim(&a, 0, (TrimCall[]){{0, 1, 0}}, 1);
    assert(bender_arena_page(&a) == a.base && a.base[0] == 42 && a.untrims == 0);
    clear_fixture(&a);
}

int main(void) {
    for (int bit = 0; bit < 64; ++bit)
        assert(bender_arena_ctz64(UINT64_C(1) << bit) == bit);
    for (size_t ppu = 1; ppu <= 16; ppu *= 4) {
        disjoint_runs(ppu);
        contiguous_runs(ppu);
    }
    partial_unit();
    refused_reuse();
    puts("arena trim accounting: PASS");
    return 0;
}
