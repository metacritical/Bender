/* AI-authored Darwin/arm64 encoder oracle: compare every live frame slot,
 * including aliases, against ordered scalar arithmetic, not just the return. */
#include <bender-auto-jit.h>
#include <assert.h>
#include <math.h>
#if defined(BENDER_AUTO_JIT_MAC)
static uint32_t seed = 1776;
static uint32_t draw(void) { return seed = seed * 1664525u + 1013904223u; }
int main(void) {
    unsigned admitted = 0;
    for (unsigned trial = 0; trial < 256; ++trial) {
        uint32_t words[AJ_OPS + 1], code[8 + AJ_OPS + 8 + 1];
        Bender input[8], ref[8];
        unsigned n = AJ_MIN_OPS + draw() % (AJ_OPS - AJ_MIN_OPS + 1);
        for (unsigned i = 0; i < 8; ++i) {
            input[i].number = ((int)(draw() % 65) - 32) * 0.125;
        }
        input[2].number = -0.0;
        input[3].number = 0x1p-1074;
        memcpy(ref, input, sizeof ref);
        for (unsigned k = 0; k < n; ++k) {
            unsigned op = draw() % 3, d = draw() >> 29, a = draw() >> 29, b = draw() >> 29;
            words[k] = (d << 8) | (a << 16) | (b << 24) |
                       ((uint32_t[]){JOP_ADD, JOP_SUBTRACT, JOP_MULTIPLY})[op];
            double x = ref[a].number, y = ref[b].number;
            ref[d].number = op == 0 ? x + y : op == 1 ? x - y : x * y;
        }
        words[n] = JOP_RETURN | (words[n-1] & 0xff00u);
        unsigned inputs = 0;
        int count = aj_translate(words, n, 8, 8, &inputs, NULL, code);
        if (!count) continue;
        ++admitted;
        AJLeaf jit = aj_seal(code, count * sizeof(*code));
        assert(jit);
        jit(input);
        assert(!memcmp(ref, input, sizeof ref));
        munmap((void *)jit, (size_t)sysconf(_SC_PAGESIZE));
        words[n/2] |= 0x80;
        assert(!aj_translate(words, n, 8, 8, &inputs, NULL, code));
        words[n/2] = JOP_MULTIPLY | (8u << 16);
        assert(!aj_translate(words, n, 8, 8, &inputs, NULL, code));
    }
    assert(admitted >= 200);
    printf("%u whole-frame comparisons passed\n", admitted);
    return 0;
}
#else
int main(void) { return 77; }
#endif
