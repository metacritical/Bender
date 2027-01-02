/* Compare the actual private helpers, including the scalar suffix and
 * pre-existing status flags. AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <arm_neon.h>
#define NXLS_STRICT_FP
#include "array-helpers.h"

typedef double Bank[7][7];
static uint64_t seed = 1;

static double sample(void) {
    seed = seed * UINT64_C(6364136223846793005) + 1;
    return ((double)(int32_t)(seed >> 32)) * 0x1p-28;
}

static uint64_t status(void) {
    uint64_t value;
    __asm__ volatile("mrs %0, fpsr" : "=r"(value) :: "memory");
    return value;
}

static void reset(uint64_t flags) {
    __asm__ volatile("msr fpsr, %0" :: "r"(flags) : "memory");
}

#define APPLY(fn, bank, debt) fn(dt, bank[0], bank[1], bank[2], bank[3], \
                                 bank[4], bank[5], bank[6], &debt)

static void __attribute__((noinline)) scalar(double dt, Bank values, int32_t *debt) {
    APPLY(original, values, *debt);
}
static void __attribute__((noinline)) paired(double dt, Bank values, int32_t *debt) {
    APPLY(candidate, values, *debt);
}

int main(void) {
    const uint64_t special[] = {0, UINT64_C(0x8000000000000000), 1,
        UINT64_C(0x0010000000000000), UINT64_C(0x7fefffffffffffff),
        UINT64_C(0x7ff0000000000000), UINT64_C(0xfff0000000000000),
        UINT64_C(0x7ff8000000000055), UINT64_C(0x7ff00000000000aa)};
    unsigned raised = 0;
    for (int trial = 0; trial < 16384; ++trial) {
        Bank a, b;
        double dt = sample();
        for (int i = 0; i < 7; ++i)
            for (int j = 0; j < 7; ++j) a[i][j] = sample();
        if (trial % 4 == 1) {
            const uint64_t *p = special + (trial / 4) % 9;
            memcpy(&a[(trial / 36) % 7][(trial / 252) % 5], p, sizeof(*p));
        }
        if (trial % 4 == 2) {
            for (int i = 0; i < 3; ++i) a[i][2] = a[i][0];
            if (trial % 8 == 2) dt = 0.0;
        }
        if (trial % 4 == 3) {
            memcpy(&dt, special + (trial / 4) % 9, sizeof(dt));
            for (int i = 0; i < 3; ++i) a[i][1] = 0x1p+1022;
        }
        memcpy(b, a, sizeof b);
        int32_t before = -1, after = -1;
        reset(trial & 1 ? 2 : 0);
        scalar(dt, a, &before);
        uint64_t expected = status();
        reset(trial & 1 ? 2 : 0);
        paired(dt, b, &after);
        uint64_t got = status();
        assert(before == 241 && before == after);
        if (expected != got || memcmp(a, b, sizeof a)) {
            fprintf(stderr, "trial %d: FPSR %" PRIx64 " vs %" PRIx64 "\n", trial, expected, got);
            return 1;
        }
        raised |= (unsigned)got;
    }
    assert((raised & 31) == 31);
    printf("PASS 16384 array comparisons, 241 polls each, FPSR union 0x%x\n", raised);
}
