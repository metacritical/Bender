/* AI-authored direct encoder oracle: compare every live frame slot,
 * including aliases, against ordered scalar arithmetic, not just the return. */
#include <bender-auto-jit.h>
#include <assert.h>
#include <math.h>
#include <fenv.h>
#if defined(BENDER_DIRECT_JIT)
#define aj_translate(w,n,a,s,i,d,c) aj_encode(w,n,a,s,i,d,c,0)
#pragma STDC FENV_ACCESS ON
static uint32_t seed = 1776;
static uint32_t draw(void) { return seed = seed * 1664525u + 1013904223u; }
int main(void) {
    unsigned admitted = 0;
    for (unsigned trial = 0; trial < 512; ++trial) {
        uint32_t words[AJ_OPS + 1], code[AJ_CODE_WORDS];
        Bender input[8], ref[8];
        unsigned n = AJ_MIN_OPS + draw() % (AJ_OPS - AJ_MIN_OPS + 1);
        for (unsigned i = 0; i < 8; ++i) {
            input[i] = bender_wrap_number(((int)(draw() % 65) - 32) * 0.125);
        }
        input[2] = bender_wrap_number(-0.0);
        input[3] = bender_wrap_number(0x1p-1074);
        memcpy(ref, input, sizeof ref);
        feclearexcept(FE_ALL_EXCEPT);
        for (unsigned k = 0; k < n; ++k) {
            unsigned op = draw() % 3, d = draw() >> 29, a = draw() >> 29, b = draw() >> 29;
            words[k] = (d << 8) | (a << 16) | (b << 24) |
                       ((uint32_t[]){JOP_ADD, JOP_SUBTRACT, JOP_MULTIPLY})[op];
            double x = bender_unwrap_number(ref[a]), y = bender_unwrap_number(ref[b]);
            if (trial >= 256 && (k % 2 || trial == 256)) {
                unsigned imm = (trial + k) & 255u;
                words[k] = (d << 8) | (a << 16) | (imm << 24) |
                           ((uint32_t[]){JOP_ADD_IMMEDIATE, JOP_SUBTRACT_IMMEDIATE,
                                         JOP_MULTIPLY_IMMEDIATE})[op];
                y = imm < 128 ? (int)imm : (int)imm - 256;
            }
            ref[d] = bender_wrap_number(op == 0 ? x + y : op == 1 ? x - y : x * y);
        }
        words[n] = JOP_RETURN | (words[n-1] & 0xff00u);
        int flags = fetestexcept(FE_ALL_EXCEPT);
        unsigned inputs = 0;
        int count = aj_translate(words, n, 8, 8, &inputs, NULL, code);
        if (!count) continue;
        ++admitted;
        AJLeaf jit = aj_seal(code, count * sizeof(*code));
        assert(jit);
        feclearexcept(FE_ALL_EXCEPT);
        jit(input);
        assert(fetestexcept(FE_ALL_EXCEPT) == flags);
        assert(!memcmp(ref, input, sizeof ref));
        munmap((void *)jit, (size_t)sysconf(_SC_PAGESIZE));
        words[n/2] |= 0x80;
        assert(!aj_translate(words, n, 8, 8, &inputs, NULL, code));
        words[n/2] = JOP_MULTIPLY | (8u << 16);
        assert(!aj_translate(words, n, 8, 8, &inputs, NULL, code));
    }
    assert(admitted >= 400);
    uint32_t code[AJ_CODE_WORDS], words[AJ_OPS + 1];
    unsigned inputs;
    for (unsigned i = 0; i < AJ_OPS; ++i)
        words[i] = JOP_ADD_IMMEDIATE | (1u << 8) | (128u << 24);
    words[AJ_OPS] = JOP_RETURN | (1u << 8);
    int count = aj_translate(words, AJ_OPS, 1, 2, &inputs, NULL, code);
    assert(count > 0 && count <= AJ_CODE_WORDS && inputs == 1);
    assert(!aj_translate(words, AJ_OPS + 1, 1, 2, &inputs, NULL, code));
    assert(!aj_translate(words, AJ_OPS, 1, 9, &inputs, NULL, code));
    assert(!aj_translate(words, AJ_OPS, 0, 2, &inputs, NULL, code));
    assert(aj_fp_default());
    assert(!fesetround(FE_DOWNWARD));
    assert(!aj_fp_default());
    assert(!fesetround(FE_TONEAREST));
    printf("%u whole-frame comparisons passed\n", admitted);
    return 0;
}
#else
int main(void) { return 77; }
#endif
