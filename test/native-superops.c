/* AI-authored native-vs-VM differential for the call superinstructions
 * (callk / calli / call1, bytecode increment 2) in generated Tier-B
 * executors. Built against native.c from test/fixtures/native-superops.ben
 * under every matrix case of test/suite-native-diff.sh (quantum budgets 1/2
 * with interrupt PC traces, portable dispatch, no interpreter interrupt,
 * default, default-off and ASan+UBSan). Each run compares the native result,
 * error text and parked PC trace with the VM oracle.
 *
 * Receivers cover tables (own key, prototype hit, miss), structs, arrays and
 * tuples (in range), strings, buffers; functions and cfunctions as callees;
 * and the error paths: an out-of-range array index, a tuple with a keyword
 * key, a keyword callee (method call), nil, a number, and a Bender function
 * called with the wrong arity. Container reads must not leave the executor
 * (no superinstruction VM exits). */
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-diff-harness.h"

typedef struct { BenderFunction *fn; const BenderNativeCode *code; uint64_t *entries; } Target;

static void run_both(const Target *t, int argc, const Bender *argv, NxhRun *vm, NxhRun *nat) {
    nxh_run_fn(t->fn, 0, t->code, TEST_BUDGET, argc, argv, vm);
    uint64_t e0 = *t->entries;
    nxh_run_fn(t->fn, 1, t->code, TEST_BUDGET, argc, argv, nat);
    assert(*t->entries > e0 && "native descriptor never entered");
    nxh_same(vm, nat);
}

static uint64_t superop_exits(void) {
    return bender_native_exit_stat(JOP_CALL_K) + bender_native_exit_stat(JOP_CALL_I) +
           bender_native_exit_stat(JOP_CALL_1);
}

static int count_op(BenderFunction *fn, uint32_t op) {
    int n = 0;
    for (int32_t pc = 0; pc < fn->def->bytecode_length; pc++)
        n += (fn->def->bytecode[pc] & 0x7F) == op;
    return n;
}

static Bender rooted(const char *src) {
    Bender x = nxh_run(src);
    bender_gcroot(x);
    return x;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    nxh_init(argv[1]);
    BenderFunction *keys = nxh_lookup("sup-keys");
    BenderFunction *index = nxh_lookup("sup-index");
    BenderFunction *calls = nxh_lookup("sup-calls");
    Target tk = { keys, &NX_CODE(sup_keys), &NX_ENTRIES(sup_keys) };
    Target ti = { index, &NX_CODE(sup_index), &NX_ENTRIES(sup_index) };
    Target tc = { calls, &NX_CODE(sup_calls), &NX_ENTRIES(sup_calls) };

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(keys, tk.code));
    assert(!keys->def->native_code);
    puts("default-off: superop registration refused");
    bender_deinit();
    return 0;
#endif

    /* The fixture's sites really are superinstructions. */
    assert(count_op(keys, JOP_CALL_K) >= 1 && count_op(keys, JOP_CALL_I) >= 1);
    assert(count_op(index, JOP_CALL_I) >= 1 && count_op(index, JOP_CALL_1) >= 1);
    assert(count_op(calls, JOP_CALL_K) >= 1 && count_op(calls, JOP_CALL_1) >= 1);

    NxhRun vm, nat;
    /* Container reads never leave the executor. */
    Bender dicts = rooted("@[@{:a 1 1 :one} {:a 2 1 :sone} (table/setproto @{9 :own} @{:a :proto 1 :p1})"
                          " @{} {} @{:a nil 1 false} (struct/with-proto {:a :sp} 1 :s1)]");
    Bender idx = rooted("@[@[10 20 30] [1 2 3 4] \"abcdefghij\" @\"abcdefghij\" @[0 1 2 3 4 5]"
                        " [0 1 2 3 4 5 6] \"0123456789\"]");
    uint64_t x0 = superop_exits();
    Bender a1[1] = { dicts };
    run_both(&tk, 1, a1, &vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_OK);
    printf("callk/calli on dictionaries: %s\n", (const char *) bender_unwrap_string(nat.value));
    Bender a2[1] = { idx };
    run_both(&ti, 1, a2, &vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_OK);
    printf("calli/call1 on indexed values: %s\n", (const char *) bender_unwrap_string(nat.value));
    assert(superop_exits() == x0 && "container superinstruction left the executor");

    /* Error paths: each raises inside a superinstruction, natively and in
     * the VM alike (same text, same interrupt trace). */
    struct { const Target *t; const char *src; } bad[] = {
        { &tk, "@[[1 2 3]]" },          /* callk :a on a tuple */
        { &tk, "@[:kw]" },              /* keyword callee: method lookup fails */
        { &tk, "@[nil]" },              /* nil callee */
        { &tk, "@[7]" },                /* number callee */
        { &tk, "@[(fn [x y] x)]" },     /* arity error through the fallback */
        { &ti, "@[@[0]]" },             /* calli 1 out of range */
        { &ti, "@[[0 1] [0]]" },        /* call1 1 out of range */
        { &ti, "@[\"a\"]" },          /* string index out of range */
        { &ti, "@['sym]" },             /* symbol callee */
    };
    for (size_t j = 0; j < sizeof bad / sizeof bad[0]; j++) {
        Bender rs = rooted(bad[j].src);
        Bender a3[1] = { rs };
        run_both(bad[j].t, 1, a3, &vm, &nat);
        assert(vm.signal == BENDER_SIGNAL_ERROR);
        printf("error path %s: %s\n", bad[j].src, (const char *) bender_formatc("%v", nat.value));
    }

    /* Function and cfunction callees: the ordinary call path. */
    Bender fs = rooted("[id1 type (fn [x] (if (number? x) (* x 2) 5)) {:a 1 2 3}]");
    Bender a4[2] = { fs, bender_wrap_integer(400) };
    run_both(&tc, 2, a4, &vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_OK);
    printf("call paths: %g\n", bender_unwrap_number(nat.value));
    bender_deinit();
    return 0;
}
