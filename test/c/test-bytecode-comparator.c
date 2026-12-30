/* A stateful abstract comparator makes each bytecode comparison observable,
 * including through immutable containers. AI-authored by OpenAI GPT-6.2 Sol Fast. */
#include <bender.h>
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>

static int calls;

static int compare_probe(void *lhs, void *rhs) {
    (void)lhs;
    (void)rhs;
    return ++calls % 2 ? 0 : -1;
}

static int32_t hash_probe(void *data, size_t len) {
    (void)data;
    (void)len;
    /* Let equality reach the comparator inside equal-shaped constants. */
    return 0;
}

static const BenderAbstractType probe_type = {
    .name = "bytecode-comparator-probe",
    .compare = compare_probe,
    .hash = hash_probe,
};

static Bender evaluate(BenderTable *env, const char *source) {
    Bender value;
    assert(!bender_dostring(env, source, "bytecode-comparator", &value));
    return value;
}

static Bender expect_two_compares(BenderTable *env, const char *source, int32_t argc, const Bender *argv) {
    Bender function = evaluate(env, source);
    assert(bender_checktype(function, BENDER_FUNCTION));
    Bender result;
    calls = 0;
    assert(bender_pcall(bender_unwrap_function(function), argc, argv, &result, NULL) == BENDER_SIGNAL_OK);
    if (calls != 2) fprintf(stderr, "%s: expected 2 comparator calls, got %d\n", source, calls);
    assert(calls == 2);
    return result;
}

static Bender switch_to_nearest(int32_t argc, Bender *argv) {
    (void)argv;
    assert(argc == 0);
    assert(fegetround() == FE_DOWNWARD);
    assert(!fesetround(FE_TONEAREST));
    return bender_wrap_nil();
}

/* Repeating arithmetic after a callback must use its new rounding mode.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static void test_arithmetic_rounding(BenderTable *env) {
    static const struct {
        const char *op;
        int rhs;
        int operand;
        double expected[2];
    } cases[] = {
        {"add", -1, 2, {-0.0, 0.0}},
        {"addim", -1, -1, {-0.0, 0.0}},
        {"sub", 1, 2, {-0.0, 0.0}},
        {"subim", 1, 1, {-0.0, 0.0}},
        {"div", 10, 2, {0x1.9999999999999p-4, 0x1.999999999999ap-4}},
        {"divim", 10, 10, {0x1.9999999999999p-4, 0x1.999999999999ap-4}},
        {"mod", 1, 2, {-0.0, 0.0}},
    };
    fenv_t saved;
    assert(!fegetenv(&saved));
    assert(!fesetround(FE_TONEAREST));
    Bender callback = bender_wrap_cfunction(switch_to_nearest);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        for (int optimized = 0; optimized < 2; optimized++) {
            char source[256];
            snprintf(source, sizeof(source),
                     "(asm {:arity 1 :bytecode '[(ldi 1 1) (ldi 2 %d) (%s 3 1 %d) "
                     "(call 5 0) (%s 4 1 %d) (push2 3 4) (mkbtp 5) (ret 5)]}%s)",
                     cases[i].rhs, cases[i].op, cases[i].operand,
                     cases[i].op, cases[i].operand, optimized ? " :o" : "");
            Bender function = evaluate(env, source);
            assert(bender_checktype(function, BENDER_FUNCTION));
            assert(!fesetround(FE_DOWNWARD));
            Bender result;
            assert(bender_pcall(bender_unwrap_function(function), 1, &callback, &result, NULL) == BENDER_SIGNAL_OK);
            assert(bender_checktype(result, BENDER_TUPLE));
            BenderTuple pair = bender_unwrap_tuple(result);
            assert(bender_tuple_length(pair) == 2);
            for (int j = 0; j < 2; j++) {
                assert(bender_checktype(pair[j], BENDER_NUMBER));
                double actual = bender_unwrap_number(pair[j]);
                double expected = cases[i].expected[j];
                if (actual != expected || !!signbit(actual) != !!signbit(expected)) {
                    fprintf(stderr, "%s: result %d expected %a, got %a\n", source, j, expected, actual);
                    assert(0);
                }
            }
        }
    }
    assert(!fesetenv(&saved));

    /* Both exact adds can still be replaced with an integer load. */
    assert(bender_unwrap_boolean(evaluate(env,
        "(deep= (disasm (asm '{:bytecode [(ldi 0 2) (ldi 1 3) (add 2 0 1)"
        " (addim 3 2 4) (ret 3)]} :o) :bytecode) '@[(ldi 0 9) (ret 0)])")));
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    Bender keep = bender_wrap_table(env);
    bender_gcroot(keep);
    test_arithmetic_rounding(env);
    Bender args[2];
    args[0] = bender_wrap_abstract(bender_abstract(&probe_type, 1));
    bender_def(env, "probe-left", args[0], NULL);
    args[1] = bender_wrap_abstract(bender_abstract(&probe_type, 1));
    bender_def(env, "probe-right", args[1], NULL);

    static const struct {
        const char *op;
        BenderType result_type;
        int first;
        int second;
    } expect[] = {
        {"eq", BENDER_BOOLEAN, 1, 0},
        {"neq", BENDER_BOOLEAN, 0, 1},
        {"cmp", BENDER_NUMBER, 0, -1},
        {"lt", BENDER_BOOLEAN, 0, 1},
        {"lte", BENDER_BOOLEAN, 1, 1},
        {"gt", BENDER_BOOLEAN, 0, 0},
        {"gte", BENDER_BOOLEAN, 1, 0},
    };
    for (size_t i = 0; i < sizeof(expect) / sizeof(expect[0]); i++) {
        const char *op = expect[i].op;
        char source[256];
        snprintf(source, sizeof(source),
                 "(asm {:arity 2 :bytecode '[(%s 2 0 1) (%s 3 0 1) (push2 2 3) (mktup 4) (ret 4)]} :o)",
                 op, op);
        Bender result = expect_two_compares(env, source, 2, args);
        assert(bender_checktype(result, BENDER_TUPLE));
        BenderTuple pair = bender_unwrap_tuple(result);
        assert(bender_tuple_length(pair) == 2);
        for (int j = 0; j < 2; j++) {
            int expected = j ? expect[i].second : expect[i].first;
            assert(bender_checktype(pair[j], expect[i].result_type));
            if (expect[i].result_type == BENDER_NUMBER) {
                assert(bender_unwrap_integer(pair[j]) == expected);
            } else {
                assert(bender_unwrap_boolean(pair[j]) == expected);
            }
        }

        snprintf(source, sizeof(source),
                 "(asm {:arity 2 :bytecode '[(%s 2 0 1) (%s 2 0 1) (retn)]} :o)", op, op);
        assert(bender_checktype(expect_two_compares(env, source, 2, args), BENDER_NIL));
    }

    /* Even when the operands are constants, a nested abstract may compare. */
    expect_two_compares(env,
                        "(asm {:constants [[{:leaf [probe-left]}] [{:leaf [probe-right]}]]"
                        " :bytecode '[(ldc 0 0) (ldc 1 1) (eq 2 0 1) (eq 3 0 1)"
                        " (push2 2 3) (mktup 4) (ret 4)]} :o)", 0, NULL);
    expect_two_compares(env,
                        "(asm {:constants [[{:leaf [probe-left]}] [{:leaf [probe-right]}]]"
                        " :bytecode '[(ldc 0 0) (ldc 1 1) (cmp 2 0 1) (cmp 2 0 1) (retn)]} :o)", 0, NULL);

    /* The compiler's dead-result path exercises DSE even with LVN disabled. */
    expect_two_compares(env,
                        "(let [env (make-env)] (put env :optimize 0)"
                        " ((compile '(fn [x y] (= x y) (= x y) nil) env)))", 2, args);
    bender_gcunroot(keep);
    bender_deinit();
    return 0;
}
