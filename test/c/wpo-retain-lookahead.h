/* Replay the two independent chains against separate calls to the old
 * packed writer. Include non-terminating inputs and exhausted budgets.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#define JOIN_IMPL(left, right) left##right
#define JOIN(left, right) JOIN_IMPL(left, right)
static void check_lookahead(void) {
    unsigned accepted = 0, rejected = 0, second_over = 0;
    uint32_t state = 351;
    const uint8_t boundary[3][16] = {
        {12,3,0,2,14,5,10,6,1,13,8,4,11,7,9,15},
        {14,15,9,0,11,6,13,5,8,4,3,2,12,7,1,10},
        {3,4,0,13,12,15,7,6,14,2,9,8,1,11,5,10}
    };
    for (int n = 1; n <= 16; ++n) {
        BenderArray a = {0}, b = {0};
        a.count = b.count = n;
        for (int trial = 0; trial < 4096; ++trial) {
            uint8_t data[2][16] = {{0}};
            for (int side = 0; side < 2; ++side) {
                for (int i = 0; i < n; ++i) {
                    state = state * 1664525u + 1013904223u;
                    int k = (state >> 8) % (i + 1);
                    data[side][i] = data[side][k];
                    data[side][k] = (uint8_t)i;
                }
                if ((trial & 15) == side && n > 1) data[side][0] = data[side][1] = 1;
                if (n == 16 && trial < 9) memcpy(data[side], boundary[side ? trial / 3 : trial % 3], 16);
            }
            uint8x16_t x = vld1q_u8(data[0]), y = vld1q_u8(data[1]);
            JOIN(TRACE_REGION, _future) next = {0};
            int32_t ticks = -1, expected;
            double result = -1, want;
            uint8x16_t last = vdupq_n_u8(255), reference;
            if (!JOIN(TRACE_REGION, _pair)(n, x, y, &next, &ticks, &result, &last)) {
                assert(ticks == -1 && result == -1 && !next.valid && vminvq_u8(last) == 255);
                ++rejected;
                continue;
            }
            ++accepted;
            assert(JOIN(REVERSE_WRITER, _packed)(&a, &b, &expected, &want, x, &reference));
            assert(expected == ticks && result == want && !vmaxvq_u8(veorq_u8(last, reference)));
            assert(JOIN(REVERSE_WRITER, _packed)(&a, &b, &expected, &want, y, &reference) == next.valid);
            if (next.valid) {
                assert(expected == next.cost && want == next.value && !vmaxvq_u8(veorq_u8(next.last, reference)));
            } else {
                ++second_over;
            }
        }
    }
    assert(accepted > 40000 && rejected > 1000 && second_over);
    printf("PASS packed lookahead: %u accepted, %u rejected, %u second over cap\n",
           accepted, rejected, second_over);
}
#undef JOIN
#undef JOIN_IMPL
