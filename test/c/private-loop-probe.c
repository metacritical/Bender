/* Compare emitted code with exact iteration counts and strict binary64
 * products, including sticky flags. AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#if defined(__clang__)
#pragma STDC FENV_ACCESS ON
#endif
#define NXLS_STRICT_FP
#define NXLS_OPAQUE(x) (x)
#define NXLS_RETURN(x) return (x)
#define bender_unwrap_number(x) (x)
#include "probe.inc"

int main(void) {
    assert(fixed());
    assert(check_bound(-0.0) == 1);
    assert(check_bound(0.25) == -1 && check_bound(255.5) == -1);
    assert(check_bound(-1) == -1 && check_bound(257) == -1);
    double bad;
    uint64_t bits = UINT64_C(0x7ff0000000000001);
    memcpy(&bad, &bits, sizeof bad);
    assert(feclearexcept(FE_ALL_EXCEPT) == 0);
    assert(check_bound(bad) == -1 && !fetestexcept(FE_ALL_EXCEPT));
    int32_t polls;
    for (int limit = 0; limit <= 256; ++limit) {
        assert(check_bound(limit) == 1);
        for (int stop = 0; stop <= 257; ++stop) {
            int completed = stop < limit ? stop : limit;
            assert(nxls_pfn_1_1(stop, limit, &polls) == completed);
            assert(polls == completed + 1);
        }
    }
    volatile double inputs[] = {-0.0, 0.0, 0x1p-1074, -0x1p-1074, DBL_MIN,
                                1.0, -37.25, DBL_MAX, -DBL_MAX, INFINITY};
    volatile double two = 2.0;
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; i++) {
        assert(!feclearexcept(FE_ALL_EXCEPT));
        volatile double ref = inputs[i] * two;
        int flags = fetestexcept(FE_ALL_EXCEPT);
        assert(!feclearexcept(FE_ALL_EXCEPT));
        volatile double result = nxls_pfn_2_2(inputs[i], 1.0, 0.0, &polls);
        assert(flags == fetestexcept(FE_ALL_EXCEPT));
        assert(polls == 2 && ref == result && signbit(ref) == signbit(result));
    }
    puts("PASS private loops: 66306 exits, captured bounds, zero arguments, doubling and FP flags");
}
