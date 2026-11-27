/* AI-authored experimental divide. This is not an artifact admission proof. */
#ifndef BENDER_AMALG
#include "native_divide.h"
#endif
#if BENDER_NATIVE_DIVIDE_AVAILABLE
#include <stdlib.h>
#if !defined(__GNUC__) && !defined(__clang__)
#error Shared native divide requires a qualified compiler register barrier
#endif
#if defined(__FAST_MATH__)
#error Shared native divide forbids fast math
#endif
#if !defined(__aarch64__) && !defined(__x86_64__)
#error Shared native divide is unsupported on this target
#endif
static int bender_native_divide_gate = 0;
BENDER_API int bender_native_divide_enabled(void) {
    return __atomic_load_n(&bender_native_divide_gate, __ATOMIC_ACQUIRE);
}
BENDER_API void bender_native_divide_init(void) {
    const char *value = getenv("BENDER_NATIVE_DIVIDE");
    __atomic_store_n(&bender_native_divide_gate,
                     !value || value[0] != '0' || value[1] != '\0', __ATOMIC_RELEASE);
}
BENDER_API __attribute__((noinline)) Bender bender_numeric_divide_shared(double lhs, double rhs) {
#if defined(__aarch64__)
    __asm__ volatile("" : "+w"(rhs));
    double quotient = lhs / rhs;
    __asm__ volatile("" : "+w"(quotient));
#else
    __asm__ volatile("" : "+x"(rhs));
    double quotient = lhs / rhs;
    __asm__ volatile("" : "+x"(quotient));
#endif
    return bender_wrap_number(quotient);
}
#endif
