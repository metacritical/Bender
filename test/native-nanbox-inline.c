/* AI-authored test for the static-inline NaN-box helpers that the generated
 * native.c now defines (tools/loop-executor.ben `nanbox-inline-prelude`).
 *
 * 1. The prelude is active in this translation unit and re-routes the
 *    bender_nanbox_* / bender_checkint names to the nx_* inline versions.
 * 2. Bit-exactness: every inline helper returns exactly the bits of the
 *    exported function it mirrors, over NaN payloads, signed zero, infinities,
 *    denormals, every type tag, aligned pointers and the int32 boundaries.
 *    The exported versions are reached with the `(name)(args)` form, which
 *    bypasses the function-like redefinition and calls the real symbol that
 *    embedders link against.
 * 3. Executors built with the inline helpers agree with the VM (results and
 *    interrupt PC traces) under the quantum budget this binary was built for.
 *
 * Built against the generated native.c/ids.h from test/fixtures/native-op-cost.ben. */
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-op-cost-harness.h"

#ifdef BENDER_NANBOX_64
#ifndef BENDER_NATIVE_INLINE_NANBOX
#error "generated native.c did not enable the inline NaN-box helpers"
#endif
#ifndef bender_nanbox_from_bits
#error "bender_nanbox_from_bits was not redirected to the inline helper"
#endif
#ifndef bender_checkint
#error "bender_checkint was not redirected to the inline helper"
#endif

static uint64_t blob[32];

static const uint64_t bit_corpus[] = {
    0x0000000000000000ull, 0x8000000000000000ull,            /* +0.0, -0.0 */
    0x3FF0000000000000ull, 0xBFF0000000000000ull,            /* 1.0, -1.0 */
    0x7FF0000000000000ull, 0xFFF0000000000000ull,            /* +inf, -inf */
    0x7FF8000000000000ull, 0xFFF8000000000000ull,            /* quiet NaNs */
    0x7FF8000000000001ull, 0xFFF8000000000001ull,            /* NaN payloads */
    0x7FF0000000000001ull,                                    /* signalling NaN */
    0x0000000000000001ull, 0x000FFFFFFFFFFFFFull,            /* denormals */
    0x0010000000000000ull, 0x7FEFFFFFFFFFFFFFull,            /* min normal, max finite */
    BENDER_NANBOX_TAGBITS, ~0ull,
    0x41DFFFFFFFC00000ull,                                    /* 2147483647.0 */
    0xC1E0000000000000ull,                                    /* -2147483648.0 */
    0x41E0000000000000ull,                                    /* 2147483648.0 */
    0xC1E0000000200000ull,                                    /* -2147483649.0 */
    0x3FE0000000000000ull,                                    /* 0.5 */
    0x7FE1CCF385EBC8A0ull,                                    /* 1e300 */
};

static void check_bits(void) {
    size_t n = sizeof bit_corpus / sizeof bit_corpus[0];
    size_t checks = 0;
    for (size_t i = 0; i < n; i++) {
        uint64_t b = bit_corpus[i];
        Bender viabits = nx_nanbox_from_bits(b);
        assert(viabits.u64 == (bender_nanbox_from_bits)(b).u64);
        assert(viabits.u64 == b);
        double d;
        memcpy(&d, &b, sizeof d);
        Bender dv = nx_nanbox_from_double(d);
        Bender ex = (bender_nanbox_from_double)(d);
        /* Compare payload bytes: NaN payloads must survive untouched. */
        assert(dv.u64 == ex.u64);
        assert(!memcmp(&dv, &ex, sizeof dv));
        /* checkint over the same bit pattern read as a Bender value. */
        assert(nx_checkint(viabits) == (bender_checkint)(viabits));
        /* The macro the rest of the header uses must also agree. */
        assert(bender_wrap_number(d).u64 == ex.u64);
        checks += 4;
    }
    /* Every type tag with a spread of payloads, including pointers. */
    for (unsigned t = 0; t < 16; t++) {
        uint64_t tag = bender_nanbox_tag(t);
        void *ptrs[] = { NULL, &blob[0], &blob[1], &blob[31], (void *)&check_bits,
                         (void *)((uintptr_t)&blob[3] & ~(uintptr_t)7) };
        for (size_t p = 0; p < sizeof ptrs / sizeof ptrs[0]; p++) {
            Bender a = nx_nanbox_from_pointer(ptrs[p], tag);
            Bender b = (bender_nanbox_from_pointer)(ptrs[p], tag);
            assert(a.u64 == b.u64);
            Bender ac = nx_nanbox_from_cpointer((const void *)ptrs[p], tag);
            Bender bc = (bender_nanbox_from_cpointer)((const void *)ptrs[p], tag);
            assert(ac.u64 == bc.u64 && ac.u64 == a.u64);
            assert(nx_nanbox_to_pointer(a) == (bender_nanbox_to_pointer)(a));
            checks += 4;
        }
        /* Arbitrary payload bits under this tag, read back as pointers. */
        for (unsigned k = 0; k < 64; k++) {
            Bender x = nx_nanbox_from_bits(tag | ((uint64_t)1 << k));
            assert(nx_nanbox_to_pointer(x) == (bender_nanbox_to_pointer)(x));
            assert(nx_checkint(x) == (bender_checkint)(x));
            checks += 2;
        }
    }
    /* Wrapped integers around the int32 boundaries, plus fractional values. */
    static const double nums[] = {
        -2147483649.0, -2147483648.0, -2147483647.0, -1.0, -0.5, -0.0, 0.0, 0.5,
        1.0, 2147483646.0, 2147483647.0, 2147483648.0, 4294967296.0, 1e300, -1e300,
    };
    for (size_t i = 0; i < sizeof nums / sizeof nums[0]; i++) {
        Bender v = bender_wrap_number(nums[i]);
        assert(nx_checkint(v) == (bender_checkint)(v));
        assert(nx_checkint(v) == (nums[i] >= INT32_MIN && nums[i] <= INT32_MAX &&
                                  nums[i] == (double)(int32_t)nums[i]));
        checks++;
    }
    /* NaN and non-number values are never integers. */
    assert(!nx_checkint(bender_wrap_nil()) && !(bender_checkint)(bender_wrap_nil()));
    assert(!nx_checkint(bender_wrap_true()) && !(bender_checkint)(bender_wrap_true()));
    assert(nx_nanbox_from_bits(bender_wrap_nil().u64).u64 == bender_wrap_nil().u64);
    printf("nanbox inline helpers: %zu bit-exact checks against the exported symbols\n", checks + 4);
}
#endif /* BENDER_NANBOX_64 */

typedef struct { const char *name; BenderFunction *fn; const BenderNativeCode *code; uint64_t *entries; } Target;

static void same_run(const Target *t, int argc, const Bender *argv, int expect_ok) {
    NxhRun vm, nat;
    uint64_t e0 = *t->entries;
    /* Execution proof that holds in every build: the native run's region
     * leaves through at least one VM exit (every fixture loop ends at a `ret`
     * boundary), and bender_vm.native_vm_exits is counted by the VM itself,
     * independent of BENDER_NATIVE_TELEMETRY. The per-definition totals are
     * real storage in every build, but their increments are compiled out with
     * BENDER_NATIVE_TELEMETRY=0, so there they must stay unchanged. */
    nxh_run_fn(t->fn, 0, t->code, TEST_BUDGET, argc, argv, &vm);
    uint64_t v0 = bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS);
    nxh_run_fn(t->fn, 1, t->code, TEST_BUDGET, argc, argv, &nat);
    assert(bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS) > v0 &&
           "native descriptor never ran (no region exit)");
#if BENDER_NATIVE_TELEMETRY
    assert(*t->entries > e0 && "native descriptor never entered");
#else
    assert(*t->entries == e0 && "telemetry-off build counted an entry");
#endif
    nxh_same(&vm, &nat);
    assert((vm.signal == BENDER_SIGNAL_OK) == (expect_ok != 0));
    printf("native-op-cost %s: native == VM (interrupts=%d)\n", t->name, vm.interrupts);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    nxh_init(argv[1]);
    BenderFunction *sum = nxh_lookup("sum-loop");
    BenderFunction *cmp = nxh_lookup("cmp-loop");
    BenderFunction *idx = nxh_lookup("idx-loop");
    Target ts = { "sum-loop", sum, &NX_CODE(sum_loop), &NX_ENTRIES(sum_loop) };
    Target tc = { "cmp-loop", cmp, &NX_CODE(cmp_loop), &NX_ENTRIES(cmp_loop) };
    Target ti = { "idx-loop", idx, &NX_CODE(idx_loop), &NX_ENTRIES(idx_loop) };

#ifdef BENDER_NANBOX_64
    check_bits();
#endif

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(sum, ts.code));
    puts("default-off: op-cost registration refused");
    bender_deinit();
    return 0;
#endif

    int n = 6 * TEST_BUDGET; /* several quanta so interrupts park on the back-edge */
    Bender a1[1] = { bender_wrap_integer(n) };
    same_run(&ts, 1, a1, 1);
    same_run(&tc, 1, a1, 1);
    BenderArray *arr = bender_array(n);
    bender_gcroot(bender_wrap_array(arr));
    for (int i = 0; i < n; i++) bender_array_push(arr, bender_wrap_integer(i * 7 - 11));
    Bender a2[2] = { bender_wrap_array(arr), bender_wrap_integer(n) };
    same_run(&ti, 2, a2, 1);
    /* Out of range read returns nil: the add guard exits to the VM, which raises. */
    Bender a3[2] = { bender_wrap_array(arr), bender_wrap_integer(n + 3) };
    same_run(&ti, 2, a3, 0);

    bender_deinit();
    return 0;
}
