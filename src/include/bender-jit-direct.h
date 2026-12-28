/* AI-authored private encoders for the validated arithmetic subset.
 * Emit into the caller's bounded staging buffer, never executable memory.
 * The VM sees all written slots and still executes the original RETURN. */
#ifndef BENDER_JIT_DIRECT_H
#define BENDER_JIT_DIRECT_H

enum { AJ_ADD, AJ_SUB, AJ_MUL };

static uint64_t aj_now(void) {
#ifdef __APPLE__
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + ts.tv_nsec;
#else
    /* Strict C99 launchers may not expose the POSIX clock. */
    return (uint64_t)((double)clock() * (1e9 / CLOCKS_PER_SEC));
#endif
}

#ifdef BENDER_DIRECT_ARM64
/* Two sources, up to three arithmetic words, spill, reload and publish. */
enum { AJ_CODE_WORDS = 3 + 8 * AJ_OPS };
typedef uint32_t *AJEmitter;
static AJEmitter aj_begin(uint32_t *out) { return out; }
#ifdef AJ_USE_C
static void aj_slot(AJEmitter *p, unsigned s, int store) {
    *(*p)++ = (store ? UINT32_C(0xfd000000) : UINT32_C(0xfd400000)) | (s << 10) | s;
}
#endif
static void aj_math(AJEmitter *p, unsigned op, unsigned a, unsigned b, unsigned c, int immediate) {
    static const uint32_t ops[] = {0x1e602800, 0x1e603800, 0x1e600800};
    if (immediate) {
        /* FMOV D16,#imm for directly representable small integers.
         * Else MOVZ/MOVN W9,#imm16; SCVTF D16,W9. Both are exact. */
        unsigned magnitude = c < 128 ? c : 256u - c;
        if (magnitude && magnitude <= 31) {
            unsigned power = 31u - (unsigned)__builtin_clz(magnitude);
            unsigned fpimm = (c >= 128 ? 128u : 0u) | (((power + 7u) & 7u) << 4)
                           | ((magnitude << (4u - power)) & 15u);
            *(*p)++ = 0x1e601010u | (fpimm << 13);
        } else {
            *(*p)++ = c < 128 ? 0x52800009u | (c << 5) : 0x12800009u | ((255u - c) << 5);
            *(*p)++ = 0x1e620130u;
        }
        c = 16;
    }
    *(*p)++ = ops[op] | (c << 16) | (b << 5) | a;
}
static int aj_finish(AJEmitter *p, uint32_t *out) {
    *(*p)++ = 0xd65f03c0u;
    return (int)(*p - out);
}
static int aj_fp_default(void) {
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return !fpcr;
}
#else
/* SysV x86-64: RDI is the frame. XMM0..7 hold operands, XMM8
 * preserves an aliased right operand. i386 cdecl: EAX is the frame,
 * XMM0/1 are temporaries. No calls, stack writes or callee saves. */
#ifdef BENDER_DIRECT_X86
#if BENDER_DOUBLE_OFFSET != 0xffff
#error IA-32 direct encoder requires the NANBOX_32 high-word offset
#endif
/* 22 entry bytes, at most 31 per op, RET and alignment padding. */
enum { AJ_CODE_WORDS = (22 + 31 * AJ_OPS + 4) / 4 };
static inline int aj_x87_default(unsigned short control) {
    /* Masked exceptions, extended precision, nearest, affine infinity
     * control off. Ignore reserved bits, including bit 6. */
    return (control & 0x1f3fu) == 0x033fu;
}
static inline int aj_x86_input_ok(uint64_t box, uint64_t limit) {
    const uint64_t bias = (uint64_t)BENDER_DOUBLE_OFFSET << 32;
    /* Reject tags first. Unbias with integer arithmetic: examining a
     * rejected slot must not change the floating-point status flags. */
    if (box < bias) return 0;
    uint64_t magnitude = (box - bias) & UINT64_C(0x7fffffffffffffff);
    if (!magnitude) return 1;
    /* An out-of-line i386 unwrap loads into ST(0), where even masked
     * subnormal operands set the x87 denormal sticky bit. Keep both
     * live-ins and intermediates normal or zero without touching FP state.
     *
     * Require multiples of 2^-8. In aj_encode, count one input unit
     * per live-in and zero for an integer immediate. Addition/subtraction
     * take the maximum unit count; multiplication sums it. The exact
     * result is then a multiple of 2^(-8 * units), and binary64 rounding
     * preserves that grid. The existing magnitude exponent starts at
     * 8 or 32 and is at least 8 * units for every operation, so its
     * 1023 cap admits at most 127 units (minimum quantum 2^-1016). */
    if (magnitude > limit || magnitude < UINT64_C(0x3f70000000000000)) return 0;
    unsigned exponent = (unsigned)(magnitude >> 52);
    unsigned fraction_bits = 52 + (1023 - 8) - exponent;
    return !(magnitude & ((UINT64_C(1) << fraction_bits) - 1));
}
#else
/* ENDBR, two stack adjustments, RET and padding; per op at most five
 * 10-byte transfers and 20 bytes of scalar math including immediates. */
enum { AJ_CODE_WORDS = (24 + 72 * AJ_OPS) / 4 };
#endif
typedef unsigned char *AJEmitter;
static AJEmitter aj_begin(uint32_t *out) {
    AJEmitter p = (unsigned char *)out;
#ifdef BENDER_DIRECT_X64
    memcpy(p, "\xf3\x0f\x1e\xfa", 4); /* ENDBR64 */
    return p + 4;
#else
    memcpy(p, "\xf3\x0f\x1e\xfb\x8b\x44\x24\x04", 8); /* ENDBR32; mov eax,[esp+4] */
    /* XMM2 = BENDER_DOUBLE_OFFSET << 32. The VM frame always contains
     * boxed words, including results used by the next operation. */
    memcpy(p + 8, "\xb9\xff\xff\x00\x00\x66\x0f\x6e\xd1\x66\x0f\x73\xf2\x20", 14);
    return p + 22;
#endif
}
#ifdef BENDER_DIRECT_X86
static void aj_slot(AJEmitter *p, unsigned s, int store) {
    (void)p; (void)s; (void)store;
}
#else
static AJEmitter aj_sse(AJEmitter q, unsigned op, unsigned dst, unsigned src) {
    *q++ = 0xf2;
    if ((dst | src) & 8)
        *q++ = (unsigned char)(0x40 | ((dst & 8) >> 1) | (src >> 3));
    *q++ = 0x0f; *q++ = (unsigned char)op;
    *q++ = (unsigned char)(0xc0 | ((dst & 7) << 3) | (src & 7));
    return q;
}
#endif
static void aj_math(AJEmitter *p, unsigned op, unsigned a, unsigned b, unsigned c, int immediate) {
    static const unsigned char ops[] = {0x58, 0x5c, 0x59};
    AJEmitter q = *p;
#ifdef BENDER_DIRECT_X64
    /* SSE2 is destructive. Save RHS before copying LHS for a = b - a. */
    if (immediate) {
        *q++ = 0xb8; /* mov eax, signed imm32 */
        memset(q, c >= 128 ? 0xff : 0, 4); *q = (unsigned char)c; q += 4;
        memcpy(q, "\xf2\x44\x0f\x2a\xc0", 5); q += 5; /* cvtsi2sd xmm8,eax */
        c = 8;
    } else if (a == c && a != b) {
        q = aj_sse(q, 0x10, 8, c);
        c = 8;
    }
    if (a != b) q = aj_sse(q, 0x10, a, b);
    q = aj_sse(q, ops[op], a, c);
#else
    /* Both operands are read before writing the destination. */
    memcpy(q, "\xf2\x0f\x10\x40", 4); q += 4; *q++ = (unsigned char)(8 * b);
    memcpy(q, "\x66\x0f\xfb\xc2", 4); q += 4; /* psubq xmm0,xmm2 */
    if (immediate) {
        /* push imm8; pop ecx would write the stack. Instead sign extend
         * via mov ecx,imm32 and convert directly into XMM1. */
        *q++ = 0xb9;
        memset(q, c >= 128 ? 0xff : 0, 4); *q = (unsigned char)c; q += 4;
        memcpy(q, "\xf2\x0f\x2a\xc9", 4); q += 4;
    } else {
        memcpy(q, "\xf2\x0f\x10\x48", 4); q += 4; *q++ = (unsigned char)(8 * c);
        memcpy(q, "\x66\x0f\xfb\xca", 4); q += 4; /* psubq xmm1,xmm2 */
    }
    *q++ = 0xf2; *q++ = 0x0f; *q++ = ops[op]; *q++ = 0xc1;
    memcpy(q, "\x66\x0f\xd4\xc2", 4); q += 4; /* paddq xmm0,xmm2 */
    memcpy(q, "\xf2\x0f\x11\x40", 4); q += 4; *q++ = (unsigned char)(8 * a);
#endif
    *p = q;
}
static int aj_finish(AJEmitter *p, uint32_t *out) {
    *(*p)++ = 0xc3;
    while ((uintptr_t)*p & 3u) *(*p)++ = 0x90;
    return (int)((*p - (unsigned char *)out) / 4);
}
static int aj_fp_default(void) {
    unsigned mxcsr;
#ifdef BENDER_DIRECT_X86
    /* A modular i386 VM can return doubles in ST(0) even with SSE2
     * evaluation. Do not skip x87 traps at that ABI boundary. */
    unsigned short control;
    __asm__ volatile("fnstcw %0" : "=m"(control));
    if (!aj_x87_default(control)) return 0;
#endif
    __asm__ volatile("stmxcsr %0" : "=m"(mxcsr));
    /* Ignore sticky status only. Require nearest, masked traps, no DAZ/FTZ. */
    return (mxcsr & ~63u) == 0x1f80u;
}
#endif
#endif
