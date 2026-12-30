/* AI-authored native leaf differential and entry recovery checks. */
#include <bender.h>
#include <assert.h>
#include <math.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>

typedef int Leaf(int32_t, const Bender *, Bender *);
extern Leaf leaf_sub, leaf_join, leaf_pair;
extern Leaf leaf_predicate;
extern const char source_predicate[];
extern Leaf leaf_mixed;
extern Leaf leaf_narrow, leaf_compute, leaf_nested;
extern Leaf leaf_split;
extern Leaf leaf_bitwise;
extern const char source_split[];
extern const char source_bitwise[];
extern const char source_narrow[], source_compute[], source_nested[];
extern const char source_mixed[];
extern const char source_sub[], source_join[], source_pair[];

static Bender evaluate(BenderTable *env, const char *src) {
    Bender result;
    assert(!bender_dostring(env, src, "native.ben", &result));
    bender_gcroot(result);
    return result;
}

static Bender run_vm(Bender fn, int argc, Bender *args) {
    Bender out;
    assert(bender_pcall(bender_unwrap_function(fn), argc, args, &out, NULL) == BENDER_SIGNAL_OK);
    return out;
}

/* An empty tuple and an empty string share length +0. Inferring that
 * result must not divide by zero to recover its sign in the host VM. */
static void test_empty_length(BenderTable *env) {
    Bender infer = evaluate(env,
        "(import ./tools/wpo/early-facts :as facts)\n"
        "(do (defn literal [v] (facts/transfer {:op :const :type :any :literal v} []))"
        "  (def receiver (facts/join (literal \"\") (literal [])))"
        "  (def operands [(literal length) receiver])"
        "  (fn [] ((facts/transfer {:op :call :type :any} operands) :literal)))");
    assert(!feclearexcept(FE_ALL_EXCEPT));
    Bender result = run_vm(infer, 0, NULL);
    assert(!(fetestexcept(FE_DIVBYZERO | FE_INVALID)));
    assert(bender_checktype(result, BENDER_NUMBER));
    assert(bender_unwrap_number(result) == 0 && !signbit(bender_unwrap_number(result)));
    bender_gcunroot(infer);
}

/* AI-authored: a zero denominator may itself be an inferred length.
 * Inferring the signed infinity must not execute the user's division. */
static void test_zero_denominator(BenderTable *env) {
    Bender infer = evaluate(env,
        "(import ./tools/wpo/early-facts :as facts)\n"
        "(do (defn literal [v] (facts/transfer {:op :const :type :any :literal v} []))"
        "  (def empty-size (facts/transfer {:op :call} [(literal length) (literal \"\")]))"
        "  (fn [n negative]"
        "    ((facts/transfer {:op :div} [(literal n) (if negative (literal -0.0) empty-size)])"
        "     :literal)))");
    for (int n = -1; n <= 1; n++) {
        for (int neg = 0; neg <= 1; neg++) {
            Bender args[] = {bender_wrap_integer(n), bender_wrap_boolean(neg)};
            assert(!feclearexcept(FE_ALL_EXCEPT));
            assert(!feraiseexcept(FE_INEXACT));
            Bender result = run_vm(infer, 2, args);
            assert(fetestexcept(FE_ALL_EXCEPT) == FE_INEXACT);
            if (n) {
                assert(bender_checktype(result, BENDER_NUMBER));
                assert(bender_unwrap_number(result) == ((n < 0) != neg ? -INFINITY : INFINITY));
            } else {
                assert(bender_checktype(result, BENDER_NIL));
            }
        }
    }
    assert(!feclearexcept(FE_ALL_EXCEPT));
    bender_gcunroot(infer);
}

/* AI-authored: only the program's division may raise FE_INEXACT.
 * Include a denominator derived from a length and a negative interval. */
static void test_quotient_bounds(BenderTable *env) {
    Bender infer = evaluate(env,
        "(import ./tools/wpo/early-facts :as facts)\n"
        "(do (defn literal [v] (facts/transfer {:op :const :type :any :literal v} []))"
        "  (def three (facts/transfer {:op :call} [(literal length) (literal \"abc\")]))"
        "  (def inputs [[(literal 1) three]"
        "               [(facts/join (literal -8) (literal 5))"
        "                (facts/join (literal -7) (literal -3))]"
        "               [(literal 1.5) (literal 3.5)]"
        "               [(literal -4.5) (literal -2.5)]"
        "               [(literal 67108864) three]"
        "               [(literal -67108864) three]"
        "               [three (literal 67108864)]"
        "               [(literal 67108865) three]"
        "               [(literal -67108865) three]"
        "               [three (literal 67108865)]"
        "               [(literal 1) (literal 0.5)]])"
        "  (fn [i] ((facts/transfer {:op :div} (inputs i)) :range)))");
    /* Bounds widen at the fixed range buckets. A reversed interval here
     * means inference must decline to provide any range. */
    static const double expected[][2] = {
        {0, 1}, {-2, 3}, {0, 1}, {1, 3},
        {0x1p24, 0x1p53}, {-0x1p53, -0x1p24}, {0x3p-26, 0x3p-26},
        {1, 0}, {1, 0}, {1, 0}, {1, 0}
    };
    const int modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    int original = fegetround();
    assert(original != -1);
    for (unsigned m = 0; m < sizeof modes / sizeof modes[0]; ++m) {
        assert(!fesetround(modes[m]));
        for (size_t i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
            Bender arg = bender_wrap_integer((int32_t)i);
            assert(!feclearexcept(FE_ALL_EXCEPT));
            assert(!feraiseexcept(FE_DIVBYZERO));
            Bender range = run_vm(infer, 1, &arg);
            assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
            if (expected[i][0] > expected[i][1]) {
                assert(bender_checktype(range, BENDER_NIL));
                continue;
            }
            assert(bender_checktype(range, BENDER_TUPLE));
            const Bender *bounds = bender_unwrap_tuple(range);
            assert(bender_tuple_length(bounds) == 2);
            assert(bender_equals(bounds[0], bender_wrap_number(expected[i][0])));
            assert(bender_equals(bounds[1], bender_wrap_number(expected[i][1])));
        }
    }
    assert(!fesetround(original));
    assert(!feclearexcept(FE_ALL_EXCEPT));
    bender_gcunroot(infer);
}

static void compare(Bender fn, Leaf *leaf, int argc, Bender *args) {
    Bender out = bender_wrap_nil();
    assert(leaf(argc, args, &out) == 1);
    Bender vm = run_vm(fn, argc, args);
    assert(bender_equals(out, vm));
    if (bender_checktype(vm, BENDER_NUMBER))
        assert(signbit(bender_unwrap_number(vm)) == signbit(bender_unwrap_number(out)));
}

static void compare_status(Bender fn, Leaf *leaf, int argc, Bender *args) {
    assert(feclearexcept(FE_ALL_EXCEPT) == 0);
    Bender out;
    assert(leaf(argc, args, &out));
    int status = fetestexcept(FE_ALL_EXCEPT);
    assert(feclearexcept(FE_ALL_EXCEPT) == 0);
    Bender expected = run_vm(fn, argc, args);
    assert(fetestexcept(FE_ALL_EXCEPT) == status);
    assert(bender_equals(expected, out));
    if (bender_checktype(expected, BENDER_NUMBER))
        assert(signbit(bender_unwrap_number(expected)) == signbit(bender_unwrap_number(out)));
}

static void status_preserving_miss(Leaf *leaf, int argc, Bender *args) {
    Bender out = bender_wrap_integer(99);
    assert(feclearexcept(FE_ALL_EXCEPT) == 0);
    assert(feraiseexcept(FE_DIVBYZERO) == 0);
    int status = fetestexcept(FE_ALL_EXCEPT);
    assert(!leaf(argc, args, &out));
    assert(fetestexcept(FE_ALL_EXCEPT) == status);
    assert(bender_equals(out, bender_wrap_integer(99)));
    assert(feclearexcept(FE_ALL_EXCEPT) == 0);
}

static void test_scalars(Bender predicate, Bender bitwise) {
    const double cases[][2] = {
        {-0.0, 0.0}, {-1.0, 1.0}, {-2147483648.0, 2147483647.0},
        {2147483647.0, 2147483647.0}, {0x55555555, 0x33333333}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        Bender args[] = {bender_wrap_true(), bender_wrap_number(cases[i][0]),
                        bender_wrap_number(cases[i][1])};
        compare_status(bitwise, leaf_bitwise, 3, args);
        compare_status(predicate, leaf_predicate, 2, args + 1);
        args[0] = bender_wrap_false();
        compare_status(bitwise, leaf_bitwise, 3, args);
    }
    uint64_t signaling_bits = UINT64_C(0x7ff0000000000001);
    double signaling;
    memcpy(&signaling, &signaling_bits, sizeof signaling);
    const double invalid[] = {NAN, signaling, INFINITY, -INFINITY,
                              0.5, -0x1p-1022, -2147483649.0, 2147483648.0};
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        Bender value = bender_wrap_number(invalid[i]);
        Bender args[] = {bender_wrap_true(), value, bender_wrap_integer(7)};
        status_preserving_miss(leaf_bitwise, 3, args);
        if (i < 2) status_preserving_miss(leaf_predicate, 2, args + 1);
        else compare_status(predicate, leaf_predicate, 2, args + 1);
        args[1] = args[2];
        args[2] = value;
        status_preserving_miss(leaf_bitwise, 3, args);
        if (i < 2) status_preserving_miss(leaf_predicate, 2, args + 1);
        args[0] = bender_wrap_false();
        compare_status(bitwise, leaf_bitwise, 3, args);
    }
}

/* Assemble once, then compare VM execution in all four rounding modes.
 * Integer loads cannot reproduce cancellation's negative zero.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void test_lvn_cancellation(BenderTable *env) {
    const char *cases[] = {
        "(ldi 0 1) (ldi 1 1) (sub 2 0 1)",
        "(ldi 0 0) (ldi 1 0) (sub 2 0 1)",
        "(ldi 0 -1) (ldi 1 1) (add 2 0 1)",
        "(ldi 0 7) (addim 2 0 -7)"
    };
    const int modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    fenv_t saved;
    assert(!fegetenv(&saved));
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        assert(!fesetround(FE_TONEAREST));
        char source[160];
        snprintf(source, sizeof source, "(asm {:arity 0 :bytecode '[%s (ret 2)]})", cases[i]);
        Bender plain = evaluate(env, source);
        snprintf(source, sizeof source, "(asm {:arity 0 :bytecode '[%s (ret 2)]} :o)", cases[i]);
        Bender optimized = evaluate(env, source);
        for (unsigned j = 0; j < sizeof modes / sizeof modes[0]; ++j) {
            assert(!fesetround(modes[j]));
            Bender a = run_vm(plain, 0, NULL);
            Bender b = run_vm(optimized, 0, NULL);
            assert(bender_checktype(a, BENDER_NUMBER) && bender_checktype(b, BENDER_NUMBER));
            assert(bender_unwrap_number(a) == 0 && bender_unwrap_number(b) == 0);
            assert(!!signbit(bender_unwrap_number(a)) == (modes[j] == FE_DOWNWARD));
            assert(!!signbit(bender_unwrap_number(a)) == !!signbit(bender_unwrap_number(b)));
        }
        bender_gcunroot(optimized);
        bender_gcunroot(plain);
    }
    assert(!fesetenv(&saved));
}

int main(void) {
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    test_lvn_cancellation(env);
    test_empty_length(env);
    test_zero_denominator(env);
    test_quotient_bounds(env);
    Bender sub = evaluate(env, source_sub);
    Bender predicate = evaluate(env, source_predicate);
    Bender mixed = evaluate(env, source_mixed);
    Bender narrow = evaluate(env, source_narrow);
    Bender compute = evaluate(env, source_compute);
    Bender nested = evaluate(env, source_nested);
    Bender split = evaluate(env, source_split);
    Bender join = evaluate(env, source_join);
    Bender pair = evaluate(env, source_pair);
    Bender bitwise = evaluate(env, source_bitwise);
    int original = fegetround();
    assert(original != -1);
    const int modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
    for (unsigned m = 0; m < sizeof modes / sizeof modes[0]; ++m) {
        assert(fesetround(modes[m]) == 0);
        Bender in[] = {bender_wrap_boolean(1), bender_wrap_number(1.0), bender_wrap_number(0x1p-54)};
        compare(compute, leaf_compute, 3, in);
        in[0] = bender_wrap_boolean(0);
        compare(compute, leaf_compute, 3, in);
        test_scalars(predicate, bitwise);
    }
    assert(fesetround(original) == 0);
    Bender args[] = {bender_wrap_number(-0.0), bender_wrap_number(0), bender_wrap_number(7)};
    compare(sub, leaf_sub, 2, args);
    for (int i = -100; i <= 100; i++) {
        args[0] = bender_wrap_number(i * 0.25);
        args[1] = bender_wrap_number(i * 0.5);
        compare(sub, leaf_sub, 2, args);
        compare(predicate, leaf_predicate, 2, args);
    }
    for (int flag = 0; flag <= 1; flag++) {
        args[0] = bender_wrap_boolean(flag);
        compare(join, leaf_join, 3, args);
        compare(mixed, leaf_mixed, 3, args);
        compare(narrow, leaf_narrow, 3, args);
        compare(compute, leaf_compute, 3, args);
        for (int other = 0; other <= 1; other++) {
            Bender inputs[] = {args[0], bender_wrap_boolean(other),
                               bender_wrap_number(-0.0), bender_wrap_number(0.0)};
            compare(nested, leaf_nested, 4, inputs);
            inputs[2] = bender_wrap_number(-4.5);
            inputs[3] = bender_wrap_number(1.25);
            compare(split, leaf_split, 4, inputs);
        }
    }
    Bender zero[] = {bender_wrap_number(0), bender_wrap_number(-0.0), bender_wrap_number(-0.0)};
    compare(mixed, leaf_mixed, 3, zero);
    zero[0] = bender_wrap_nil();
    compare(mixed, leaf_mixed, 3, zero);
    compare(pair, leaf_pair, 0, NULL);
    Bender out = bender_wrap_integer(99);
    Bender control = evaluate(env, "(fn [] 12)");
    bender_native_work_counters(1);
    uint64_t start = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    for (int i = 0; i < 100; i++)
        assert(leaf_pair(0, NULL, &out) && bender_equals(out, bender_wrap_integer(12)));
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == start);
    for (int i = 0; i < 100; i++) assert(bender_equals(run_vm(control, 0, NULL), out));
    uint64_t middle = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    for (int i = 0; i < 100; i++) assert(bender_equals(run_vm(pair, 0, NULL), out));
    uint64_t delta = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) - middle;
    assert(delta == middle - start + 100);
    printf("100 pair projections: native 0, VM %llu managed allocations including call overhead\n",
           (unsigned long long) delta);
    bender_native_work_counters(0);
    out = bender_wrap_integer(99);
    assert(!leaf_sub(1, args, &out));
    args[0] = evaluate(env, "@{:- (fn [x y] (put x :calls (+ 1 (x :calls))) y) :calls 0}");
    assert(!leaf_sub(2, args, &out));
    assert(!leaf_predicate(2, args, &out));
    assert(bender_equals(out, bender_wrap_integer(99)));
    BenderTable *receiver = bender_unwrap_table(args[0]);
    Bender calls = bender_ckeywordv("calls");
    assert(bender_equals(bender_table_get(receiver, calls), bender_wrap_integer(0)));
    out = run_vm(sub, 2, args);
    assert(bender_equals(out, args[1]));
    assert(bender_equals(bender_table_get(receiver, calls), bender_wrap_integer(1)));
    puts("SSA C: native results and scalar FP status matched VM; entry fallback dispatched once");
    bender_deinit();
    return 0;
}
