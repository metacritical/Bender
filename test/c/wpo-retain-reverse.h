/* Compare the generated writer with scalar swaps before publication.
 * Include empty slices, unequal lengths and the exact poll threshold.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void check_reversals(void) {
    BenderArray src = {0}, dst = {0};
    int32_t decoded[128], banks[2][128], expected[128], original[128];
    BenderNativePollCache cache = BENDER_NATIVE_POLL_CACHE_INIT;
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    assert(!fesetenv(FE_DFL_ENV) && !feraiseexcept(FE_DIVBYZERO));
    uint64_t eligible = 0, checked = 0;
    for (int n = 1; n <= 18; n++) {
        dst.count = n;
        src.count = n + 1;
        for (int lo = -1; lo <= n + 1; lo++) {
            for (int hi = -1; hi <= n + 1; hi++) {
                for (int kind = 0; kind < 3; kind++) {
                    for (int i = 0; i < 128; ++i) decoded[i] = (i * 61 + 133) & 255;
                    decoded[0] = lo;
                    decoded[1] = hi;
                    decoded[2] = kind == 1 ? -1 : kind == 2 ? 256 : 255;
                    memcpy(original, decoded, sizeof original);
                    memcpy(expected, decoded, sizeof expected);
                    int left = lo, right = hi, ticks = 2 * n + 4;
                    int valid = lo >= hi || (lo >= 0 && hi < n);
                    while (valid && left < right) {
                        int32_t temp = expected[left];
                        expected[left++] = expected[right];
                        expected[right--] = temp;
                        ticks += 3;
                    }
#ifdef DEST_ENDPOINT
                    /* Reading dst[1] requires two copied cells. The source
                     * still has n+1. AI-authored by OpenAI GPT-6.3 Astra. */
                    if (n < 2) valid = 0;
#endif
                    for (int budget = 0; budget <= ticks + 1; budget++) {
                        int32_t spent = -1;
                        double result = -99;
                        bender_vm.quantum_remaining = budget;
                        int active = budget & 1;
                        int32_t *cells = banks[!active];
                        memcpy(banks[active], original, sizeof original);
                        memset(cells, 0xab, sizeof banks[0]);
                        int ok = REVERSE_WRITER(&dst, &src, cells, decoded, &cache, &spent, &result);
                        assert(ok == (valid && budget > ticks));
                        assert(!memcmp(banks[active], original, sizeof original));
                        assert(!memcmp(decoded, original, sizeof original));
                        assert(bender_vm.quantum_remaining == budget);
                        assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
                        if (ok) {
                            assert(spent == ticks && result == left + expected[0] - right);
                            assert(!memcmp(cells, expected, (size_t)n * sizeof(*cells)));
                            if (n <= 16 && !kind && lo >= 0 && hi >= 0) ++eligible;
                        } else {
                            assert(spent == -1 && result == -99);
                        }
                        ++checked;
                    }
                }
            }
        }
    }
    assert(checked == 344115);
#if defined(__aarch64__) && defined(__ARM_NEON) && defined(__clang__) && \
    !defined(__AARCH64EB__) && !defined(BENDER_RETAIN_SCALAR)
    assert(eligible > 0 && nx_retained_packed == eligible);
#else
    assert(!nx_retained_packed);
#endif
    printf("PASS retained reverse: %llu cases, %llu packed, exact exits and budgets\n",
           (unsigned long long)checked, (unsigned long long)nx_retained_packed);
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
}
