/* Compare exact charges and the private bank against an element-wise
 * reference, including nonterminating and out-of-range inputs.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <fenv.h>
#include <string.h>
#include "state.h"
static unsigned grouped;
#include "run-probe.c"

static unsigned cases, rejected, accepted, capped;
static int simulate(int n, int32_t *a, int *ticks, int *answer) {
    int latches = n;
    *ticks = 2 * n + 2;
    *answer = SEED;
    if (LANE >= n) return 0;
    while (a[LANE] != LOW) {
        int hi = a[LANE];
        if (hi >= n) return 0;
        for (int lo = LOW; lo < hi; ++lo, --hi) {
            if (++latches > 128) return 0;
            int v = a[lo];
            a[lo] = a[hi];
            a[hi] = v;
            *ticks += 3;
        }
        if (++latches > 128) return 0;
        *ticks += 2;
        *answer += STRIDE;
    }
    capped += latches == 128;
    return 1;
}

static void check(int n, const int32_t *input, int exhaustive) {
    BenderArray src = {0}, dst = {0};
    BenderNativePollCache cache = BENDER_NATIVE_POLL_CACHE_INIT;
    int32_t decoded[128], expected[128], actual[128];
    src.count = dst.count = n;
    memcpy(decoded, input, sizeof decoded);
    memcpy(expected, input, sizeof expected);
    int price, answer;
    int valid = simulate(n, expected, &price, &answer);
    if (!valid) price = 500;
    int first = exhaustive ? 1 : price;
    for (int budget = first; budget <= price + 1; ++budget) {
        memset(actual, 0x7f, sizeof actual);
        int32_t paid = -1;
        double result = -1.5;
        bender_vm.quantum_remaining = budget;
        int ok = WRITER(&dst, &src, actual, decoded, &cache, &paid, &result);
        assert(ok == (valid && budget > price));
        assert(bender_vm.quantum_remaining == budget);
        assert(!memcmp(decoded, input, sizeof decoded));
        if (ok) {
            assert(paid == price && result == answer);
            assert(!memcmp(actual, expected, n * sizeof *actual));
            ++accepted;
        } else {
            assert(paid == -1 && result == -1.5);
            for (int i = 0; i < 128; ++i) assert(actual[i] == 0x7f7f7f7f);
            ++rejected;
        }
        ++cases;
    }
}

static void permutations(int n, int k, int32_t *a) {
    if (k == n) {
        check(n, a, n <= 5);
    } else {
        for (int j = k; j < n; ++j) {
            int t = a[k]; a[k] = a[j]; a[j] = t;
            permutations(n, k + 1, a);
            t = a[k]; a[k] = a[j]; a[j] = t;
        }
    }
}

/* Each row terminates after 127, 128 or 129 backedges respectively,
 * including the 16-cell copy. Check both sides of the latch limit. */
static void boundaries(void) {
    static const int32_t inputs[3][128] = {
#if LOW == 0
        {12,3,0,2,14,5,10,6,1,13,8,4,11,7,9,15},
        {14,15,9,0,11,6,13,5,8,4,3,2,12,7,1,10},
        {3,4,0,13,12,15,7,6,14,2,9,8,1,11,5,10}
#else
        {1,9,10,4,8,13,14,3,2,15,11,6,1,12,7,5},
        {1,9,1,11,13,10,5,14,8,12,4,3,6,2,7,15},
        {1,5,9,14,13,6,8,15,2,3,12,11,1,7,4,10}
#endif
    };
    check(16, inputs[0], 1);
    assert(accepted == 1 && !capped);
    check(16, inputs[1], 1);
    assert(accepted == 2 && capped == 1);
    check(16, inputs[2], 1);
    assert(accepted == 2 && capped == 1);
}

int main(void) {
    assert(!bender_init());
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    boundaries();
    uint32_t state = 17;
    for (int n = 1; n <= 16; ++n) {
        int32_t a[128] = {0};
        for (int i = 0; i < 16; ++i) a[i] = LOW;
        for (int i = LOW; i < n; ++i) a[i] = i;
        if (n <= 9 && n > LOW) permutations(n, LOW, a);
        for (int trial = 0; trial < 4096; ++trial) {
            for (int i = 0; i < n; ++i) {
                state = state * 1664525u + 1013904223u;
                a[i] = (state >> 8) % n;
                if (a[i] < LOW && n > LOW) a[i] = LOW;
            }
            if (!(trial % 11)) a[n - 1] = 255;
            if (!(trial % 13)) a[LANE] = n;
            if (!(trial % 17)) a[LANE] = 0;
            check(n, a, 0);
        }
    }
    assert(accepted && rejected && (!!grouped == (BENDER_RETAIN_RUN_WIDTH > 0)));
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    printf("PASS reversal runs: width %d, low %d, %u cases, %u accepted, %u rejected, %u grouped, %u at cap\n",
           BENDER_RETAIN_RUN_WIDTH, LOW, cases, accepted, rejected, grouped, capped);
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    bender_deinit();
    return 0;
}
