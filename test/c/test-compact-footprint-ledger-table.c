/* AI-authored synthetic allocation outcomes; no process hooks. */
#include "compact_footprint_ledger_table.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "The synthetic checks require active assertions"
#endif

static struct {
    uint64_t before[4];
    CLT t;
    uint64_t after[4];
} guarded;
#define T guarded.t
static unsigned char saved[sizeof T];
static const uint64_t sentinel[] = {1, UINT64_MAX, UINT64_C(0xa550f331c92e670d), 3};

static void reset(void) {
    memset(&T, 0, sizeof T);
    memcpy(guarded.before, sentinel, sizeof sentinel);
    memcpy(guarded.after, sentinel, sizeof sentinel);
}

static void canaries(void) {
    assert(!memcmp(guarded.before, sentinel, sizeof sentinel));
    assert(!memcmp(guarded.after, sentinel, sizeof sentinel));
}

static void frozen(CLTFault fault) {
    const size_t at = offsetof(CLT, fault), end = at + sizeof T.fault;
    const unsigned char *p = (const unsigned char *)&T;
    assert(T.fault == fault && !memcmp(p, saved, at));
    assert(!memcmp(p + end, saved + end, sizeof T - end));
    canaries();
}

#define REFUSES(op, why) do { \
    memcpy(saved, &T, sizeof T); \
    assert(!(op)); \
    frozen(why); \
} while (0)

static void size_at(uintptr_t key, size_t expected) {
    size_t n = SIZE_MAX;
    assert(clt_lookup(&T, key, &n) && n == expected);
}

static void outcomes(void) {
    reset();
    assert(clt_alloc(&T, 0, SIZE_MAX) && clt_free(&T, 0));
    assert(clt_realloc(&T, 0, 0, SIZE_MAX) && !clt_lookup(&T, 0, NULL));
    assert(clt_calloc(&T, 1, SIZE_MAX, 0));
    assert(clt_realloc(&T, 0, 2, 10) && clt_calloc(&T, 3, 2, 10));
    assert(T.live == 3 && T.current == 30 && T.peak == 30 && T.allocations == 3);
    assert(clt_free(&T, 2) && clt_next_phase(&T));
    memcpy(saved, &T, sizeof T);
    assert(clt_realloc(&T, 3, 0, 0) && clt_realloc(&T, 3, 0, SIZE_MAX));
    frozen(CLT_VALID);
    size_at(3, 20);
    assert(clt_realloc(&T, 3, 4, 25)); /* Not 20 + 25. */
    assert(T.peak == 30 && T.phase_peak[0] == 30 && T.phase_peak[1] == 25);
    assert(!clt_lookup(&T, 3, NULL) && clt_realloc(&T, 4, 4, 0));
    assert(clt_realloc(&T, 4, 5, 0));
    size_at(1, 0);
    size_at(5, 0);
    assert(T.live == 2 && !T.current && T.allocations == 3 && T.retires == 1 && T.resizes == 3);
    assert(clt_free(&T, 1) && clt_free(&T, 5));
    assert(!T.live && T.retires == 3);
    canaries();
}

static void collision_chain(void) {
    uintptr_t keys[CLT_PROBES + 2];
    unsigned found = 0;
    for (uintptr_t key = 1; key <= 32u * CLT_BUCKETS * 4u && found < CLT_PROBES + 2u; ++key)
        if (clt_bucket(key) == 0) keys[found++] = key;
    assert(found == CLT_PROBES + 2u);
    reset();
    for (unsigned i = 0; i < CLT_PROBES; ++i) assert(clt_alloc(&T, keys[i], i));
    const unsigned head = CLT_PROBES - 1u, mid = CLT_PROBES / 2u;
    size_at(keys[0], 0); /* Probe 64 still finds the last member. */
    assert(clt_free(&T, keys[head]) && clt_free(&T, keys[mid]) && clt_free(&T, keys[0]));
    const uint32_t used = T.used;
    assert(clt_alloc(&T, keys[head], head) && clt_alloc(&T, keys[mid], mid));
    assert(clt_alloc(&T, keys[0], 0) && T.used == used && !T.free_head);
    assert(clt_realloc(&T, keys[1], keys[CLT_PROBES], 7)); /* Move tail in a full bucket. */
    assert(clt_realloc(&T, keys[CLT_PROBES], keys[1], 1)); /* Move head. */
    assert(clt_realloc(&T, keys[2], keys[CLT_PROBES], 8));
    assert(!clt_lookup(&T, keys[2], NULL));
    for (unsigned i = 0; i < CLT_PROBES; ++i) if (i != 2) size_at(keys[i], i);
    size_at(keys[CLT_PROBES], 8);
    REFUSES(clt_alloc(&T, keys[CLT_PROBES + 1], 0), CLT_PROBE_CAP);
    memcpy(&T, saved, sizeof T); /* Restore valid pre-fault state; only the test does this. */
    uintptr_t other = 1;
    if (clt_bucket(other) == 0) other = 2;
    assert(clt_bucket(other) != 0 && clt_alloc(&T, other, 3));
    REFUSES(clt_realloc(&T, other, keys[CLT_PROBES + 1], 1), CLT_PROBE_CAP);
    size_at(other, 3);
}

static void full_table(void) {
    reset();
    for (uintptr_t key = 1; key <= CLT_SLOTS; ++key) assert(clt_alloc(&T, key, 1));
    assert(T.live == CLT_SLOTS && T.used == CLT_SLOTS && !T.free_head);
    assert(clt_realloc(&T, 1, CLT_SLOTS + 1u, 2));
    assert(!clt_lookup(&T, 1, NULL));
    size_at(CLT_SLOTS + 1u, 2);
    assert(T.live == CLT_SLOTS && T.current == CLT_SLOTS + 1u && !T.free_head);
    assert(clt_free(&T, 2) && clt_alloc(&T, 1, 1) && !T.free_head);
    REFUSES(clt_alloc(&T, 2, 0), CLT_SLOT_CAP);
}

static void faults(void) {
    reset();
    assert(clt_alloc(&T, 1, 1) && clt_alloc(&T, 2, 2));
    REFUSES(clt_realloc(&T, 1, 2, 0), CLT_DUPLICATE);
    assert(!clt_alloc(&T, 0, 0) && !clt_calloc(&T, 1, SIZE_MAX, 2));
    assert(!clt_free(&T, 1) && !clt_realloc(&T, 1, 3, 5) && !clt_next_phase(&T));
    frozen(CLT_DUPLICATE);
    memcpy(&T, saved, sizeof T);
    REFUSES(clt_alloc(&T, 1, 1), CLT_DUPLICATE);
    memcpy(&T, saved, sizeof T);
    REFUSES(clt_free(&T, 3), CLT_MISSING);
    memcpy(&T, saved, sizeof T);
    REFUSES(clt_realloc(&T, 3, 0, 0), CLT_MISSING); /* Even on allocator failure. */
    memcpy(&T, saved, sizeof T);
    REFUSES(clt_calloc(&T, 0, SIZE_MAX, 2), CLT_BYTES);
    memcpy(&T, saved, sizeof T);
    REFUSES(clt_alloc(&T, 3, SIZE_MAX), CLT_BYTES);
    memcpy(&T, saved, sizeof T);
    REFUSES(clt_realloc(&T, 1, 3, SIZE_MAX), CLT_BYTES);
    memcpy(&T, saved, sizeof T);
    T.current = 0; /* Seed impossible accounting solely to test defensive underflow. */
    REFUSES(clt_free(&T, 1), CLT_BYTES);
    memcpy(&T, saved, sizeof T);
    REFUSES(clt_realloc(&T, 1, 3, 1), CLT_BYTES);
    reset();
    assert(clt_alloc(&T, 1, SIZE_MAX));
    assert(clt_realloc(&T, 1, 2, SIZE_MAX) && T.current == SIZE_MAX);
    T.allocations = SIZE_MAX;
    REFUSES(clt_alloc(&T, 3, 0), CLT_COUNTER);
    memcpy(&T, saved, sizeof T);
    T.retires = SIZE_MAX;
    REFUSES(clt_free(&T, 2), CLT_COUNTER);
    memcpy(&T, saved, sizeof T);
    T.resizes = SIZE_MAX;
    REFUSES(clt_realloc(&T, 2, 3, 0), CLT_COUNTER);
    memcpy(&T, saved, sizeof T);
    for (unsigned i = 1; i < CLT_PHASES; ++i) {
        assert(clt_next_phase(&T) && T.phase == i && T.phase_peak[i] == SIZE_MAX);
    }
    REFUSES(clt_next_phase(&T), CLT_PHASE_CAP);
}

static uint32_t rng = UINT32_C(0x53d1b4c7);
static uint32_t draw(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

/* No hashing, links, or incremental byte arithmetic in the oracle. */
static void reference(void) {
    enum { N = 127, EVENTS = 100000 };
    bool live[N + 1] = {0};
    size_t bytes[N + 1] = {0}, peak = 0, phase_peak[CLT_PHASES] = {0};
    size_t allocations = 0, retires = 0, resizes = 0;
    unsigned phase = 0;
    reset();
    for (unsigned event = 0; event < EVENTS; ++event) {
        const unsigned a = draw() % N + 1u, b = draw() % N + 1u;
        const size_t n = draw() % 129u;
        const uint32_t op = draw() % 5u;
        if (!live[a] && op < 2) {
            assert(op ? clt_realloc(&T, 0, a, n) : clt_alloc(&T, a, n));
            live[a] = true;
            bytes[a] = n;
            ++allocations;
        } else if (live[a] && op == 2) {
            assert(clt_free(&T, a));
            live[a] = false;
            ++retires;
        } else if (live[a] && op == 3) {
            unsigned dst = live[b] ? a : b;
            assert(clt_realloc(&T, a, dst, n));
            live[a] = false;
            live[dst] = true;
            bytes[dst] = n;
            ++resizes;
        } else if (live[a]) {
            assert(clt_realloc(&T, a, 0, n));
        } else {
            assert(clt_calloc(&T, 0, n, 7));
        }
        size_t sum = 0, count = 0;
        for (unsigned k = 1; k <= N; ++k) {
            if (live[k]) { sum += bytes[k]; ++count; }
            if (!(event % 97u) || k == a || k == b) {
                size_t got = SIZE_MAX;
                assert(clt_lookup(&T, k, &got) == live[k]);
                assert(got == (live[k] ? bytes[k] : SIZE_MAX));
            }
        }
        if (sum > peak) peak = sum;
        if (sum > phase_peak[phase]) phase_peak[phase] = sum;
        if (!(event % 10000u)) {
            phase_peak[++phase] = sum;
            assert(clt_next_phase(&T));
        }
        assert(!T.fault && T.live == count && T.current == sum && T.peak == peak && T.phase == phase);
        assert(!memcmp(T.phase_peak, phase_peak, sizeof phase_peak));
        assert(T.allocations == allocations && T.retires == retires && T.resizes == resizes);
        canaries();
    }
    for (unsigned k = 1; k <= N; ++k) if (live[k]) assert(clt_free(&T, k));
    assert(!T.live && !T.current && T.allocations == T.retires);
    printf("ledger-table: %u synthetic events, %zu allocations, %zu resizes PASS\n",
           (unsigned) EVENTS, allocations, resizes);
}

int main(void) {
    outcomes();
    collision_chain();
    full_table();
    faults();
    reference();
    puts("ledger-table: directed transitions, bounds, atomic refusal and canaries PASS");
    return 0;
}
