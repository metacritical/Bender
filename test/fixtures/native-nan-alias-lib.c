/* AI-authored fixture library for test/suite-native-executor.sh: return
 * arbitrary double/float bit patterns through C return registers so the
 * native FFI alias tier boxes foreign NaN payloads. */
#include <stdint.h>
#include <string.h>

typedef struct { double d; float f; } BenderNanPair;

static double nan_double_of(uint32_t hi, uint32_t lo) {
    uint64_t bits = ((uint64_t) hi << 32) | lo;
    double d;
    memcpy(&d, &bits, sizeof d);
    return d;
}

static float nan_float_of(uint32_t bits) {
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

double bender_test_nan_double(uint32_t hi, uint32_t lo) {
    return nan_double_of(hi, lo);
}

float bender_test_nan_float(uint32_t bits) {
    return nan_float_of(bits);
}

BenderNanPair bender_test_nan_pair(uint32_t hi, uint32_t lo, uint32_t fbits) {
    BenderNanPair p;
    p.d = nan_double_of(hi, lo);
    p.f = nan_float_of(fbits);
    return p;
}
