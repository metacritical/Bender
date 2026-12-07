/*
 * AI-authored (Phase 3g): operand-order pin for commutative double ops.
 *
 * IEEE 754 leaves the result of an operation on two NaNs to the hardware.
 * Both targets Bender ships on return the FIRST source operand's NaN for
 * `x1 + x2` and `x1 * x2` when both are quiet NaNs: x86 SSE/AVX ADDSD/MULSD
 * (Intel SDM vol. 1, table 4-7: "first source operand") and AArch64
 * FADD/FMUL with FPCR.DN clear (FPProcessNaNs returns Rn). C, however,
 * treats + and * on doubles as commutative, and GCC swaps the operands
 * freely during register allocation, so a GCC-built VM returned the second
 * operand's payload where clang-built VMs and the native executors return
 * the first (q1 = 0x7ff8000000000011, q2 = 0xfff8000000000022:
 * (+ q1 q2) was 0xfff8000000000022 under gcc-16 on arm64).
 *
 * BENDER_FP_ADD / BENDER_FP_MUL emit the instruction themselves under GCC on
 * AArch64 and x86-64, so x1 is always the first source operand. Clang keeps
 * source order for these VM ops on both targets (checked in run_vm's
 * assembly; with clang this header changes no instruction), so clang and
 * every other compiler (MSVC included) use the plain C operator.
 * test-native-nan-order checks the interpreter's bits on every build.
 * A signaling NaN operand still follows the hardware rule (AArch64 prefers
 * a signaling second operand over a quiet first one; x86 does not).
 *
 * Generated native code pins + and * with NXH_FADD / NXH_FMUL
 * (tools/native-exact-divide.ben) in Tier-B executors, inline and helper
 * bodies and Tier-A kernels, on clang too: clang does commute in generated
 * loops. Not pinned (an asm per operation would stop vectorization): the
 * typed loop strips and their vectorizable kernels, which include the
 * precompiled linalg kernels (matmul over several NaN payloads differs from
 * the VM under clang and GCC), and the opt-in scalar-loop tier.
 * Private to the core; the amalgamation places it before vm.c.
 */
#ifndef BENDER_FP_ORDER_H
#define BENDER_FP_ORDER_H

#if defined(__GNUC__) && !defined(__clang__) && defined(__aarch64__)
static inline double bender_fp_add(double x1, double x2) {
    double r;
    __asm__("fadd %d0, %d1, %d2" : "=w"(r) : "w"(x1), "w"(x2));
    return r;
}
static inline double bender_fp_mul(double x1, double x2) {
    double r;
    __asm__("fmul %d0, %d1, %d2" : "=w"(r) : "w"(x1), "w"(x2));
    return r;
}
#define BENDER_FP_ADD(x1, x2) bender_fp_add((x1), (x2))
#define BENDER_FP_MUL(x1, x2) bender_fp_mul((x1), (x2))
#elif defined(__GNUC__) && !defined(__clang__) && defined(__x86_64__)
#ifdef __AVX__
#define BENDER_FP_ORDER_OP(insn) "v" insn " %2, %1, %0" : "=x"(r) : "x"(x1), "x"(x2)
#else
#define BENDER_FP_ORDER_OP(insn) insn " %2, %0" : "=x"(r) : "0"(x1), "x"(x2)
#endif
static inline double bender_fp_add(double x1, double x2) {
    double r;
    __asm__(BENDER_FP_ORDER_OP("addsd"));
    return r;
}
static inline double bender_fp_mul(double x1, double x2) {
    double r;
    __asm__(BENDER_FP_ORDER_OP("mulsd"));
    return r;
}
#undef BENDER_FP_ORDER_OP
#define BENDER_FP_ADD(x1, x2) bender_fp_add((x1), (x2))
#define BENDER_FP_MUL(x1, x2) bender_fp_mul((x1), (x2))
#else
#define BENDER_FP_ADD(x1, x2) ((x1) + (x2))
#define BENDER_FP_MUL(x1, x2) ((x1) * (x2))
#endif

#endif
