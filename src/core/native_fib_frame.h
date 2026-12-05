/* AI-authored private static-image contract. No public ABI or wire changes. */
#ifndef BENDER_NATIVE_FIB_FRAME_H
#define BENDER_NATIVE_FIB_FRAME_H

/* The initial experiment certifies only Apple arm64 Clang, NaN-boxed,
 * computed-goto, preemptive builds without debug/observer instrumentation. */
#if defined(BENDER_NATIVE_EXECUTORS) && defined(__APPLE__) && \
    defined(__aarch64__) && defined(__clang__) && defined(BENDER_NANBOX_64) && \
    !defined(BENDER_NO_COMPUTED_GOTOS) && !defined(BENDER_NO_INTERPRETER_INTERRUPT) && \
    !defined(BENDER_NO_EV) && !defined(BENDER_GC_PRESSURE_ORACLE) && \
    !defined(BENDER_DEBUG) && !defined(BENDER_NATIVE_V2_TEST) && \
    !defined(BENDER_CALLPROF) && !defined(BENDER_OPCODE_HISTOGRAM) && \
    !defined(__FAST_MATH__) && \
    (!defined(__FINITE_MATH_ONLY__) || !__FINITE_MATH_ONLY__)
/* finite-math-only would fold the NaN stop test (r != r) in native_fib_rec.c. */
#define BENDER_NATIVE_FIB_FRAME_SUPPORTED 1
BenderNativeStep bender_native_fib_frame_execute(BenderFiber *, BenderFuncDef *, uint32_t **);

/* Executor selection (AI-authored). The default is Candidate B, native C
 * recursion with frames materialized only at exits (native_fib_rec.c).
 * BENDER_NATIVE_FIB_FRAME_A selects Candidate A with lazy slot fill and
 * BENDER_NATIVE_FIB_FRAME_LEGACY the original eager Candidate A; both stay
 * as same-image controls in native_fib_frame.c. */
#if !defined(BENDER_NATIVE_FIB_FRAME_A) && !defined(BENDER_NATIVE_FIB_FRAME_LEGACY)
#define BENDER_NATIVE_FIB_REC 1
#endif

/* Inspect the representation without touching FP, including sNaNs, -0 and
 * tagged values. The interval bounds the exponent to 0..4 before shifting. */
static inline int nff_natural(Bender value) {
    uint64_t x = bender_u64(value);
    if (x == 0) return 1;
    if (x < UINT64_C(0x3ff0000000000000) || x > UINT64_C(0x4034000000000000)) return 0;
    unsigned fractional_bits = 1075 - (unsigned)(x >> 52);
    return !(x & ((UINT64_C(1) << fractional_bits) - 1));
}

/* Per-thread mode check, not the general strict-FP capability. Every
 * accepted arithmetic operation is exact and bounded by 6765. */
static inline int nff_fp_ok(void) {
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return fpcr == 0;
}
#endif

/* A hidden data symbol instead of a public registration API. Unsupported
 * runtimes define a zero descriptor so a flagged image can refuse loudly. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
extern const BenderNativeCode bender_native_fib_frame_code;

#endif
