/* AI-authored: set a non-default FP control without changing rounding.
 * Linked only into the native differential image. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static void __attribute__((constructor)) set_test_fp_control(void) {
    if (!getenv("BENDER_WPO_TEST_FTZ")) return;
#if defined(__aarch64__)
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    fpcr |= UINT64_C(1) << 24;
    __asm__ volatile("msr fpcr, %0" : : "r"(fpcr));
#elif defined(__x86_64__)
    uint32_t mxcsr;
    __asm__ volatile("stmxcsr %0" : "=m"(mxcsr));
    mxcsr |= UINT32_C(1) << 15;
    __asm__ volatile("ldmxcsr %0" : : "m"(mxcsr));
#else
#error Test requires an AArch64 or x86-64 FP control register
#endif
    fputs("wpo-unboxed fp-test=flush-to-zero\n", stderr);
}
