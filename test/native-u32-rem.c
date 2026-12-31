/* Compare generated remainder paths with the VM, including refused inputs.
 * Run via test/suite-native-u32-rem.ben. AI-authored by OpenAI GPT-6.3 Astra. */
#include <fenv.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "../src/core/vm_int_rem.h"

static unsigned misses;
#include "rem.h"

/* Start at the actual rem instruction. The preceding load may have been
 * bypassed; s[1] intentionally need not hold the suggested divisor. */
#define NX_TICK() ((void)0)
#define NX_NUM(slot, pc) ((void)0)
#define bender_unwrap_number(x) (x)
#define bender_wrap_number(x) (x)
static __attribute__((noinline)) double literal(double x, double y) {
    double s[] = {x, y, 0};
#include "literal.inc"
    return s[2];
}

static __attribute__((noinline)) double dynamic(double x, double y) {
    return nx_int_rem(x, y);
}

static __attribute__((noinline)) double reference(double x, double y) {
    return bender_vm_rem(x, y);
}

static uint64_t bits(double x) {
    uint64_t raw;
    memcpy(&raw, &x, sizeof(raw));
    return raw;
}

static double number(uint64_t raw) {
    double x;
    memcpy(&x, &raw, sizeof(x));
    return x;
}

static int check(double x, double y, int narrow) {
    if (feclearexcept(FE_ALL_EXCEPT) || feraiseexcept(FE_DIVBYZERO)) return 0;
    double expected = reference(x, y);
    int flags = fetestexcept(FE_ALL_EXCEPT);
    for (int hinted = 0; hinted < 2; ++hinted) {
        int fast = narrow && (!hinted || bits(y) == bits(97.0));
        misses = 0;
        if (feclearexcept(FE_ALL_EXCEPT) || feraiseexcept(FE_DIVBYZERO)) return 0;
        double got = hinted ? literal(x, y) : dynamic(x, y);
        int after = fetestexcept(FE_ALL_EXCEPT);
        if (bits(got) != bits(expected) || after != flags || misses != (unsigned)!fast) {
            fprintf(stderr, "rem(%016" PRIx64 ",%016" PRIx64 ") hint=%d: "
                    "got %016" PRIx64 "/%x/%u wanted %016" PRIx64 "/%x/%d\n",
                    bits(x), bits(y), hinted, bits(got), after, misses, bits(expected), flags, !fast);
            return 0;
        }
    }
    return 1;
}

int main(void) {
    const double accepted[] = {1, 2, 31, 97, 65537, 2147483648.0, 4294967295.0};
    const double refused[] = {-0.0, -97, -194, -3.5, 3.5, 4294967295.5,
        4294967296.0, 9007199254740991.0, 9007199254740992.0, 1e300,
        number(1), INFINITY, -INFINITY, number(UINT64_C(0x7ff8000000000345)),
        number(UINT64_C(0x7ff0000000000123))};
    if (!check(194, 97, 1) || !check(97, 0, 0)) return 1;
    for (size_t i = 0; i < sizeof(accepted) / sizeof(*accepted); ++i) {
        if (!check(0, accepted[i], 1)) return 1;
        for (size_t j = 0; j < sizeof(accepted) / sizeof(*accepted); ++j)
            if (!check(accepted[i], accepted[j], 1)) return 1;
    }
    for (size_t i = 0; i < sizeof(refused) / sizeof(*refused); ++i)
        if (!check(refused[i], 97, 0) || !check(194, refused[i], 0)) return 1;
    /* Check every possible location of the integer/fraction boundary in
     * the supported exponent range, using either operand as the probe. */
    for (unsigned e = 0; e < 32; ++e) {
        for (unsigned b = 0; b < 52; ++b) {
            double n = number(((uint64_t)(1023 + e) << 52) | (UINT64_C(1) << b));
            int exact = e + b >= 52;
            if (!check(n, 97, exact) || !check(4294967295.0, n, exact)) return 1;
        }
    }
    return 0;
}
