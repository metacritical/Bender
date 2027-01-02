/* Compare actual generated functions at every possible first expiry.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>
#include "state.h"
#include <bender-native-inline.h>

static unsigned fills, misses, cases, interrupts;
#include "stride-probe.c"

static uint64_t status(void) {
    uint64_t flags;
    __asm__ volatile("mrs %0, fpsr" : "=r"(flags) :: "memory");
    return flags;
}

enum { WIDTH = 529, SLOTS = 10 };
static void compare(BenderBuffer *buf, int mode, int n, int pattern, int budget,
                    double start, double step, double bound, int pending) {
    Bender in[SLOTS], slots[SLOTS], expected[SLOTS];
    uint8_t initial[WIDTH], result[WIDTH];
    BenderFiber fiber = {0};
    BenderFuncDef def = {0};
    fiber.maxstack = 256;
    buf->count = n;
    memset(initial, 11, WIDTH);
    if (pattern == -1) memset(initial, 37, n);
    else if (pattern >= 0 && pattern < n) initial[pattern] = mode >= 2 ? 93 : 37;
    for (int j = 0; j < SLOTS; ++j) in[j] = bender_wrap_integer(-100 - j);
    in[0] = bender_wrap_buffer(buf);
    in[1] = bender_wrap_number(mode == 1 ? bound : start);
    in[2] = bender_wrap_number(mode == 0 ? step : mode == 1 ? 0 : bound);
    in[3] = bender_wrap_number(mode == 0 ? bound : mode == 1 ? 2 : 0);
    if (mode != 1) in[4] = bender_wrap_number(start);
    int pc = 0, debt = 0;
    uint64_t flags = 0;
    unsigned before = fills + misses;
    for (int trial = 0; trial < 2; ++trial) {
        BenderNativePollCache cache = BENDER_NATIVE_POLL_CACHE_INIT;
        uint64_t counts[3] = {0};
        memcpy(buf->data, initial, WIDTH);
        memcpy(slots, in, sizeof in);
        bender_vm.quantum_remaining = budget;
        bender_vm.auto_suspend = pending;
        assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
        int got;
        if (mode == 0)
            got = (trial ? FILL : REF_FILL)(slots, &def, counts, &cache);
        else if (mode == 1)
            got = (trial ? NEST : REF_NEST)(slots, &def, counts, &fiber, &cache);
        else if (mode == 2)
            got = (trial ? SCAN : REF_SCAN)(slots, &def, counts, &fiber, &cache);
        else
            got = (trial ? LOOKUP : REF_LOOKUP)(slots, &def, counts, &cache);
        uint64_t actual = status();
        assert(bender_vm.auto_suspend == pending && buf->count == n);
        bender_vm.auto_suspend = 0;
        if (!trial) {
            pc = got;
            flags = actual;
            debt = budget - bender_vm.quantum_remaining;
            memcpy(expected, slots, sizeof slots);
            memcpy(result, buf->data, WIDTH);
        } else {
            assert(got == pc && debt == budget - bender_vm.quantum_remaining);
            assert(actual == flags && !memcmp(slots, expected, sizeof slots));
            assert(!memcmp(result, buf->data, WIDTH));
            if (pending || (buf->gc.flags & BENDER_BUFFER_FLAG_NO_REALLOC))
                assert(before == fills + misses);
            if (pc <= -2 && before < fills + misses) ++interrupts;
        }
    }
    ++cases;
}

int main(void) {
    assert(!bender_init());
    BenderBuffer *buf = bender_buffer(WIDTH);
    bender_gcroot(bender_wrap_buffer(buf));
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    const int lengths[] = {16, 17, 18, 31, 33, 127, 128, 129, 257, WIDTH};
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; ++i) {
        int n = lengths[i];
        for (int budget = 1; budget <= 6 * n + 4; ++budget) {
            compare(buf, 0, n, -2, budget, -0.0, 1, n, 0);
            compare(buf, 0, n, -2, budget, 2, 3, n, 0);
            compare(buf, 1, n, -1, budget, 0, 0, n, 0);
            compare(buf, 1, n, 2 + budget % 48, budget, 0, 0, n, 0);
            compare(buf, 2, n, budget % 48, budget, -0.0, 0, n, 0);
            compare(buf, 3, n, budget % 48, budget, -0.0, 0, n, 0);
        }
    }
    const double special[] = {-1, -0.0, 0.5, 0x1p-1074, 0x1p31, INFINITY, NAN};
    for (unsigned i = 0; i < sizeof special / sizeof *special; ++i) {
        double v = special[i];
        compare(buf, 0, 129, -2, 258, v, 3, 129, 0);
        compare(buf, 0, 129, -2, 258, 0, v, 129, 0);
        compare(buf, 1, 129, -1, 258, 0, 0, v, 0);
        compare(buf, 2, 129, -2, 258, v, 0, 129, 0);
        compare(buf, 3, 129, -2, 258, v, 0, 129, 0);
    }
    for (int mode = 0; mode < 4; ++mode) {
        compare(buf, mode, 129, -1, 1024, 0, 1, 130, 0);
        compare(buf, mode, 129, -1, 1024, 0, 1, 129, 1);
        buf->gc.flags |= BENDER_BUFFER_FLAG_NO_REALLOC;
        compare(buf, mode, 129, -1, 1024, 0, 1, 129, 0);
        buf->gc.flags &= ~BENDER_BUFFER_FLAG_NO_REALLOC;
    }
    assert(fills && misses && interrupts);
    printf("PASS %u comparisons, %u batched stores, %u misses, %u interrupted exits\n",
           cases, fills, misses, interrupts);
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    bender_gcunroot(bender_wrap_buffer(buf));
    bender_deinit();
    return 0;
}
