/* AI-authored execution oracle for suite-wpo-physical-arm64.ben. */
#include <assert.h>
#include <bender.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "fixture.h"

typedef int (*Entry)(const BenderSsaMachineContext *, Bender, int32_t,
                     const Bender *, double *, int32_t *);

static uint64_t bits(double n) {
    uint64_t result;
    memcpy(&result, &n, sizeof result);
    return result;
}

static uint64_t fpsr(void) {
    uint64_t state;
    __asm__ volatile("mrs %0, fpsr" : "=r"(state));
    return state;
}

static double vm(Bender fn, int argc, const Bender *argv) {
    Bender out;
    assert(bender_pcall(bender_unwrap_function(fn), argc, argv, &out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NUMBER));
    return bender_unwrap_number(out);
}

static void hit(Entry entry, Bender fn, int argc, const Bender *argv) {
    const BenderFunction *verified[] = {bender_unwrap_function(fn)};
    const BenderSsaMachineContext context = {verified, 1, NULL, NULL};
    const double want = vm(fn, argc, argv);
    double out = -9999;
    int32_t polls = -99;
    assert(entry(&context, fn, argc, argv, &out, &polls));
    assert(bits(out) == bits(want));
    assert(polls == 0);
}

static void miss(Entry entry, const BenderSsaMachineContext *context, Bender fn,
                 int argc, const Bender *argv) {
    double out = -0.0;
    int32_t polls = -99;
    uint64_t saved = fpsr();
    assert(!entry(context, fn, argc, argv, &out, &polls));
    assert(bits(out) == bits(-0.0) && polls == -99);
    assert(fpsr() == saved);
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender bundle;
    assert(!bender_dostring(env, fixture, "machine-arm64.ben", &bundle));
    bender_gcroot(bundle);
    const Bender *f = bender_unwrap_tuple(bundle);
    Bender clone;
    assert(!bender_dostring(env, "(fn [x y z w] (/ (+ (* x y) z) w))", "clone.ben", &clone));
    bender_gcroot(clone);

    const double leaf_cases[][4] = {
        {0x1.0000000000001p+0, 0x1.fffffffffffffp-1, -1, 1},
        {-0.0, 2, -0.0, 7}, {0x1p-1074, 1, 0, 1},
        {3.25, 9, 1, -11}, {INFINITY, 1, 0, 1}, {DBL_MAX, 2, -1, 3}
    };
    for (size_t i = 0; i < sizeof leaf_cases / sizeof *leaf_cases; i++) {
        Bender argv[4];
        for (unsigned j = 0; j < 4; j++) argv[j] = bender_wrap_number(leaf_cases[i][j]);
        hit(bender_ssa_arm64_leaf, f[0], 4, argv);
    }

    const BenderFunction *leaf_fn[] = {bender_unwrap_function(f[0])};
    const BenderSsaMachineContext leaf = {leaf_fn, 1, NULL, NULL};
    Bender argv[] = {bender_wrap_number(DBL_MAX), bender_wrap_number(2),
                     bender_wrap_number(1), bender_wrap_number(-0.0)};
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_UNDERFLOW));
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, argv); /* roll back overflow */
    assert(isinf(vm(f[0], 4, argv))); /* replay the original args */
    argv[2] = bender_wrap_number(-INFINITY);
    argv[3] = bender_wrap_number(1);
    assert(!feclearexcept(FE_ALL_EXCEPT));
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, argv); /* roll back invalid */
    argv[2] = bender_wrap_number(1);
    assert(!fesetround(FE_DOWNWARD));
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, argv);
    assert(fegetround() == FE_DOWNWARD);
    assert(!fesetround(FE_TONEAREST));
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    __asm__ volatile("msr fpcr, %0" :: "r"(fpcr | (UINT64_C(1) << 24)));
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, argv); /* flush-to-zero */
    __asm__ volatile("msr fpcr, %0" :: "r"(fpcr));
    argv[0] = bender_wrap_number(NAN);
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, argv);
    argv[0].u64 = UINT64_C(0x7ff0000000000001);
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, argv); /* signaling NaN argument */
    argv[0] = bender_wrap_true();
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, argv);
    argv[0] = bender_wrap_number(1);
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 3, argv);
    miss(bender_ssa_arm64_leaf, &leaf, f[0], 4, NULL);
    miss(bender_ssa_arm64_leaf, &leaf, clone, 4, argv);
    assert(!feclearexcept(FE_ALL_EXCEPT));
    argv[0] = bender_wrap_number(DBL_MAX);
    double out;
    int32_t polls;
    assert(bender_ssa_arm64_leaf(&leaf, f[0], 4, argv, &out, &polls));
    assert(fetestexcept(FE_OVERFLOW) && isinf(out) && polls == 0);

    /* Exact subnormal arithmetic and a nonzero subnormal divisor leave
     * FPSR unchanged, even with an exception flag already set. */
    argv[0] = bender_wrap_number(0x1p-1074);
    argv[1] = bender_wrap_number(1);
    argv[2] = bender_wrap_number(0);
    argv[3] = bender_wrap_number(0x1p-1074);
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_INEXACT));
    const uint64_t before_subnormal = fpsr();
    assert(bender_ssa_arm64_leaf(&leaf, f[0], 4, argv, &out, &polls));
    assert(out == 1 && polls == 0 && fpsr() == before_subnormal);

    hit(bender_ssa_arm64_constant, f[1], 0, NULL);
    const Bender conditions[] = {bender_wrap_true(), bender_wrap_false(), bender_wrap_nil(),
                                 bender_wrap_number(0.0), bender_ckeywordv("truthy")};
    for (size_t i = 0; i < sizeof conditions / sizeof *conditions; i++) {
        for (int k = -4; k <= 4; k++) {
            Bender args[] = {conditions[i], bender_wrap_number(k), bender_wrap_number(0.5)};
            hit(bender_ssa_arm64_branches, f[2], 3, args);
            hit(bender_ssa_arm64_copies, f[6], 3, args);
        }
    }
    const BenderFunction *copy_fn[] = {bender_unwrap_function(f[6])};
    const BenderSsaMachineContext copies = {copy_fn, 1, NULL, NULL};
    Bender bad_copy[] = {bender_wrap_true(), bender_wrap_number(1), bender_wrap_nil()};
    miss(bender_ssa_arm64_copies, &copies, f[6], 3, bad_copy); /* invalid phi source */
    bad_copy[0] = bender_wrap_false();
    miss(bender_ssa_arm64_copies, &copies, f[6], 3, bad_copy); /* invalid scalar unbox */
    bad_copy[2].u64 = UINT64_C(0xfff0000000000001);
    miss(bender_ssa_arm64_copies, &copies, f[6], 3, bad_copy); /* boxed signaling NaN */
    const double endpoints[] = {-INFINITY, -4, -0.0, 0.0, 0x1p-1074, 3, INFINITY};
    for (size_t i = 0; i < sizeof endpoints / sizeof *endpoints; i++) {
        for (size_t j = 0; j < sizeof endpoints / sizeof *endpoints; j++) {
            Bender args[] = {bender_wrap_number(endpoints[i]), bender_wrap_number(endpoints[j])};
            hit(bender_ssa_arm64_comparisons, f[3], 2, args);
            hit(bender_ssa_arm64_reused, f[7], 2, args);
        }
    }

    uint32_t seed = 123456;
    for (unsigned run = 0; run < 500; run++) {
        Bender args[10];
        for (unsigned i = 0; i < 10; i++) {
            seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
            args[i] = bender_wrap_number(ldexp((double)((int64_t)seed - INT32_MAX), (int)(seed % 75) - 50));
        }
        hit(bender_ssa_arm64_spill, f[4], 10, args);
    }
    Bender mixed[18];
    for (unsigned i = 0; i < 9; i++) {
        mixed[i * 2] = bender_wrap_false();
        mixed[i * 2 + 1] = bender_wrap_number(i * 13.25 - 17);
    }
    hit(bender_ssa_arm64_mixed, f[5], 18, mixed);
    mixed[16] = bender_wrap_true();
    hit(bender_ssa_arm64_mixed, f[5], 18, mixed);
    mixed[14] = bender_wrap_true();
    hit(bender_ssa_arm64_mixed, f[5], 18, mixed);

    bender_deinit();
    return 0;
}
