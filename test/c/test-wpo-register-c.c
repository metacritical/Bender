/* AI-authored differential for exact subnormal results. The MXCSR
 * denormal-operand bit is outside the usual FE_ALL_EXCEPT mask. */
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <stdio.h>
#include "wpo-register-c.h"

static unsigned status(void) {
#ifdef __x86_64__
    unsigned csr;
    __asm__ volatile("stmxcsr %0" : "=m"(csr) : : "memory");
    return csr & 63u;
#else
    return (unsigned)fetestexcept(FE_ALL_EXCEPT);
#endif
}

int main(void) {
    volatile double x = DBL_MIN, y = 0.5;
    Bender args[2] = {bender_wrap_number(x), bender_wrap_number(y)}, result;
    assert(!feclearexcept(FE_ALL_EXCEPT));
    unsigned before = status();
    assert(bender_ssa_leaf(2, args, &result));
    assert(status() == before);
    assert(result.u64 == UINT64_C(0x0008000000000000));
    assert(isnan(native_mask(result.number, 1)));
    assert(isnan(native_mask(0.5, 1)));
    assert(isnan(native_mask(1, 2147483648.0)));
    assert(status() == before);
    assert(native_mask(-1, -2147483648.0) == -2147483521.0);
    assert(native_mask(-0.0, 0) == 128);
    assert(native_order(-0.0, 0) == 0);
    assert(native_order(1, 2) == 2);
    assert(native_order(2, 1) == 2);
    result.number = native_product(x, y);
    volatile double returned = result.number;
    assert(nx_wpo_finite(returned));
    assert(!nx_wpo_finite(INFINITY) && !nx_wpo_finite(-INFINITY));
    assert(!nx_wpo_finite(NAN));
    assert(status() == before);
    assert(result.u64 == UINT64_C(0x0008000000000000));
    x = 1 + 0x1p-27;
    y = 1 - 0x1p-27;
    assert(native_subtract(x, y) == 0.0);
    volatile double selected = 42;
    assert(native_selected(selected) == 43);
    assert(native_repeated(-selected) == -42);
    assert(native_repeated(selected) == 7);
    for (int i = -20; i <= 20; ++i)
        assert(native_narrower(i * 0.25) == i * 0.25);
    assert(signbit(native_narrower(-0.0)));
    assert(native_mixed(-0.0, 3) == 3);
    assert(native_mixed(4, 3) == 4);
    assert(native_mixed_entry(0, 3) == 3);
    assert(native_mixed_entry(0, -1) == 7);
    assert(native_numeric_test(-0.0, 9) == 9);
    assert(native_predicate(1, 2) == 1);
    assert(native_predicate(4, 2) == 0);
    assert(native_predicate(1, -0.0) == -1);
    assert(native_predicate(NAN, 2) == -1);
    assert(native_predicate(DBL_MAX, 0.5) == -1);
    puts("SSA and native C: exact subnormal, FP status and separate rounding passed");
}
