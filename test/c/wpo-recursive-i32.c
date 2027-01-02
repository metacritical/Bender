/* Exercise the emitted helper with exact poll budgets, depth caps and
 * deterministic asynchronous refusals. AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <bender.h>

static int polls, interrupt_at;
static int sample(volatile BenderAtomicInt *flag) {
    ++polls;
    return polls == interrupt_at || __atomic_load_n(flag, __ATOMIC_RELAXED);
}
#include "integer-children.h"

static int needed, peak;
static int choose(int depth, int x, int y, int z) {
    if (depth > peak) peak = depth;
    while (y < x) {
        needed += 4;
        int a = choose(depth + 1, x - 1, y, z);
        int b = choose(depth + 1, y - 1, z, x);
        int c = choose(depth + 1, z - 1, x, y);
        x = a; y = b; z = c;
    }
    return z;
}

static uint64_t status(void) {
    uint64_t bits;
    __asm__ volatile("mrs %0, fpsr" : "=r"(bits) :: "memory");
    return bits;
}

int main(void) {
    const uint64_t bits[] = {0, 0x8000000000000000ULL, 1, 0x7ff0000000000000ULL,
        0xfff0000000000000ULL, 0x7ff8000000000001ULL, 0x7ff0000000000001ULL,
        0x3ff0000000000001ULL, 0x3ff0000000000000ULL, 0xbff0000000000000ULL,
        0x41dfffffffc00000ULL, 0x41e0000000000000ULL};
    for (unsigned i = 0; i < sizeof bits / sizeof *bits; ++i) {
        double x;
        memcpy(&x, bits + i, sizeof x);
        uint64_t before = status();
        assert(choose_iexact(x) == (i == 0 || (i >= 8 && i <= 10)));
        assert(before == status());
    }
    volatile BenderAtomicInt flag = 0;
    unsigned tests = 0, faults = 0;
    for (int x = -2; x <= 12; ++x)
        for (int y = -2; y <= 8; ++y)
            for (int z = -2; z <= 6; ++z) {
                peak = needed = 0;
                int want = choose(0, x, y, z);
                interrupt_at = polls = 0;
                choose_iresult r = choose_ichild(&flag, peak, needed + 1, x, y, z);
                assert(r.left == 1 && r.value == want && polls == needed);
                ++tests;
                if (!needed) continue;
                assert(choose_ichild(&flag, peak - 1, needed + 1, x, y, z).left < 0);
                for (int i = 1; i <= needed; i += 1 + needed / 31) {
                    assert(choose_ichild(&flag, peak, i, x, y, z).left < 0);
                    interrupt_at = i;
                    polls = 0;
                    assert(choose_ichild(&flag, peak, needed + 1, x, y, z).left < 0);
                    assert(polls == i);
                    interrupt_at = 0;
                    ++faults;
                }
                assert(choose_ichild(&flag, peak, needed, x, y, z).left < 0);
            }
    assert(choose_ichild(&flag, 63, 100, INT32_MIN + 1, INT32_MIN, 0).left < 0);
    assert(repeated_ichild(&flag, 63, 100, 2, INT32_MAX).left < 0);
    assert(repeated_ichild(&flag, 63, 100, 1, INT32_MIN).left < 0);
    repeated_iresult edge = repeated_ichild(&flag, 63, 100, 1, -1073741824);
    assert(edge.value == INT32_MIN && edge.left == 98);
    branch_iresult large = branch_ichild(&flag, 63, 1 << 22, 30);
    assert(large.value == 832040 && large.left == (1 << 22) - 2692536);
    flag = 1;
    assert(branch_ichild(&flag, 63, 100, 2).left < 0);
    assert(branch_ichild(&flag, 0, 1, 1).left == 1);
    assert(tests == 1485 && faults > 1000);
    printf("PASS %u integer trees and %u injected poll refusals\n", tests, faults);
}
