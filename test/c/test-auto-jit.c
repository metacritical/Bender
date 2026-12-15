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

#ifdef BENDER_DIRECT_X86
/* glibc FE_ALL_EXCEPT excludes the denormal-operand sticky bit. Read
 * all six exception bits from each unit independently. */
static unsigned fp_status(void) {
    unsigned short x87;
    unsigned mxcsr;
    __asm__ volatile("fnstsw %0; stmxcsr %1" : "=m"(x87), "=m"(mxcsr));
    return ((x87 & 63u) << 8) | (mxcsr & 63u);
}

static void fp_clear(void) {
    unsigned mxcsr;
    __asm__ volatile("fnclex; stmxcsr %0" : "=m"(mxcsr));
    mxcsr &= ~63u;
    __asm__ volatile("ldmxcsr %0" : : "m"(mxcsr));
}

static void x86_seed_status(void) {
    unsigned mxcsr;
    __asm__ volatile("stmxcsr %0" : "=m"(mxcsr));
    mxcsr |= 2u;
    __asm__ volatile("ldmxcsr %0; fldz; fldz; fdivp; fstp %%st(0)"
                     : : "m"(mxcsr) : "st");
    assert(fp_status() == 0x102u);
}

static void x86_subnormal_refusals(void) {
    uint32_t words[AJ_MIN_OPS + 1];
    /* A minimum normal live-in times 0.5 is an exact subnormal, read
     * by the following add. The other case starts with a subnormal. */
    words[0] = JOP_MULTIPLY | (1u << 24);
    for (unsigned i = 1; i < AJ_MIN_OPS; ++i) words[i] = JOP_ADD_IMMEDIATE;
    words[AJ_MIN_OPS] = JOP_RETURN;
    BenderFuncDef def = {
        .bytecode = words, .bytecode_length = AJ_MIN_OPS + 1, .slotcount = 2,
        .arity = 2, .min_arity = 2, .max_arity = 2
    };
    Bender frame[2] = {bender_wrap_number(0x1p-8), bender_wrap_number(0.5)};
    for (unsigned i = 1; i < AJ_HOT; ++i) assert(!aj_enter(&def, frame));
    assert(aj_enter(&def, frame) == AJ_MIN_OPS);
    assert(frame[0].u64 == bender_wrap_number(0x1p-9).u64);

    const uint64_t bias = (uint64_t)BENDER_DOUBLE_OFFSET << 32;
    const uint64_t rejected[] = {UINT64_C(2), UINT64_C(0x0010000000000000)};
    for (unsigned i = 0; i < sizeof rejected / sizeof rejected[0]; ++i) {
        Bender before[2] = {{.u64 = bias + rejected[i]}, bender_wrap_number(0.5)};
        for (int seeded = 0; seeded < 2; ++seeded) {
            memcpy(frame, before, sizeof frame);
            fp_clear();
            assert(!fp_status());
            if (seeded) x86_seed_status();
            unsigned status = fp_status();
            assert(!aj_enter(&def, frame));
            assert(fp_status() == status);
            assert(!memcmp(frame, before, sizeof frame));
        }
    }
    fp_clear();
    puts("IA-32 warm leaf refused both subnormal cases with frame and sticky bits intact");
}
#else
static unsigned fp_status(void) { return (unsigned)fetestexcept(FE_ALL_EXCEPT); }
static void fp_clear(void) { feclearexcept(FE_ALL_EXCEPT); }
#endif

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
#ifdef BENDER_DIRECT_X86
        input[3] = bender_wrap_number(0x1p-8);
#else
        input[3] = bender_wrap_number(0x1p-1074);
#endif
        memcpy(ref, input, sizeof ref);
        fp_clear();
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
        unsigned flags = fp_status();
        unsigned inputs = 0;
        int count = aj_translate(words, n, 8, 8, &inputs, NULL, code);
        if (!count) continue;
        ++admitted;
        AJLeaf jit = aj_seal(code, count * sizeof(*code));
        assert(jit);
        fp_clear();
        assert(aj_guard(inputs, input, 0));
        jit(input);
        assert(fp_status() == flags);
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
#ifdef BENDER_DIRECT_X86
    x86_subnormal_refusals();
#endif
    printf("%u whole-frame comparisons passed\n", admitted);
    return 0;
}
#else
int main(void) { return 77; }
#endif
