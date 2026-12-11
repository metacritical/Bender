/*
 * AI-authored: exact integer fast path for the VM's `%` (JOP_REMAINDER).
 *
 * bender_vm_rem(x, y) equals fmod(x, y) bit for bit. It is the same rule as
 * the native tiers' nx_int_rem (tools/native-exact-divide.ben). For integral
 * x and y with |x|, |y| < 2^53 and y != 0, fmod is the exact truncated
 * remainder (C99 7.12.10.1: exact, sign of x). That is what int64 `%`
 * computes on the exactly converted operands. A zero remainder carries the
 * sign of x, so it is copysign(0.0, x): -0.0 for x = -0.0 or for a negative
 * multiple of y. The range test uses C99's quiet isless, so NaN (unordered)
 * falls through. Every other input (non-integral, magnitude >= 2^53,
 * y == 0, NaN, an infinity) still calls fmod. The conversions and the final
 * int64 -> double are exact, so no FP barrier is needed. vm.c-private.
 */
#ifndef BENDER_VM_INT_REM_H
#define BENDER_VM_INT_REM_H

#include <math.h>
#include <stdint.h>

static inline double bender_vm_rem(double x, double y) {
    if (isless(fabs(x), 9007199254740992.0) && isless(fabs(y), 9007199254740992.0)) {
        int64_t xi = (int64_t) x, yi = (int64_t) y;
        if ((double) xi == x && (double) yi == y && yi != 0) {
            int64_t r = xi % yi;
            return r != 0 ? (double) r : copysign(0.0, x);
        }
    }
    return fmod(x, y);
}

#endif
