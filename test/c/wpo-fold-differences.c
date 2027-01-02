/* Execute the original and specialized prefixes with identical live-ins.
 * Compiled by test/wpo-fold-differences.py. AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <bender.h>

#pragma STDC FENV_ACCESS ON
#pragma STDC FP_CONTRACT OFF
#define NXLS_OPAQUE(x) ({ double v_ = (x); __asm__("" : "+w"(v_)); v_; })
#include "helpers.h"

static Bender nxls_e1_[32769];
static int hits;

struct result {
    int64_t index;
    int32_t polls, flags;
    double key, total;
};

static __attribute__((noinline)) struct result prefix(
    int kind, int64_t nxls_d0_l, int64_t nxls_d5_l, int64_t nxls_d7_l,
    int32_t nxls_cap_, int32_t nxls_last_, int32_t nxls_done_, int negative) {
    double nxls_d5_ = negative == 1 ? -0.0 : (double)nxls_d5_l;
    double nxls_d7_ = negative == 2 ? -0.0 : (double)nxls_d7_l;
    double nxls_d6_ = -0.0;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    switch (kind) {
        case 0: {
#include "base0.h"
            break;
        }
        case 1: {
#include "batch0.h"
            break;
        }
        case 2: {
#include "base1.h"
            break;
        }
        case 3: {
#include "batch1.h"
            break;
        }
        default: assert(0);
    }
    return (struct result){nxls_d7_l, nxls_done_, fetestexcept(FE_ALL_EXCEPT), nxls_d7_, nxls_d6_};
}

static int cases;
static void check(int n, int row, int first, int room, int last, int negative) {
    for (int kind = 0; kind <= 2; kind += 2) {
        int done = 11;
        int cap = done + room + last;
        int before = hits;
        struct result a = prefix(kind, n, row, first, cap, last, done, negative);
        struct result b = prefix(kind + 1, n, row, first, cap, last, done, negative);
        assert(a.index == b.index && a.polls == b.polls && a.flags == b.flags);
        assert(!memcmp(&a.total, &b.total, sizeof(double)));
        assert(!memcmp(&a.key, &b.key, sizeof(double)));
        assert(a.polls == done + 3 * (a.index - first) && a.polls <= cap - last);
        assert(hits - before == (row >= 0 && row < 32768 && first >= 0 && !negative &&
                                 n <= 32768 && n - first > 4 && room >= 14));
        ++cases;
    }
}

int main(void) {
    const double samples[] = {1.25, -0.0, 0x1p-1074, -0x1p-1022, -1.75, 0x1.1p+1023, -0x1.2p+1023};
    for (int i = 0; i <= 32768; ++i)
        nxls_e1_[i] = bender_wrap_number(samples[i % 7]);
    for (int last = 0; last <= 1; ++last) {
        for (int room = 0; room <= 384; ++room) {
            check(257, 99, 3, room, last, 0);
            check(32768, 32767, 32638, room, last, 0);
            check(32769, 9, 32755, room, last, 0);
            check(13, 32768, 1, room, last, 0);
            check(12, -1, 2, room, last, 0);
            check(11, 0, 0, room, last, 1);
            check(10, 5, 0, room, last, 2);
            check(10, 5, -1, room, last, 0);
            for (int n = 0; n < 18; ++n) check(n, 0, 0, room, last, 0);
        }
    }
    for (int j = 0; j < 32768; ++j) check(32768, 32767 - j, j, 14, 0, 0);
    /* All exception flags must match even if adjacent operands generate
     * infinities of opposite signs, subnormals or a quiet NaN. */
    const double special[] = {INFINITY, -INFINITY, NAN, 0x1p-1074, -0.0, 0x1.fffffffffffffp+1023};
    for (int i = 0; i < 256; ++i) nxls_e1_[i] = bender_wrap_number(special[i % 6]);
    for (int first = 0; first < 6; ++first)
        for (int room = 14; room <= 384; ++room) check(256, 1, first, room, 0, 0);
    printf("%d exact prefix comparisons, %d accepted batches\n", cases, hits);
    return 0;
}
