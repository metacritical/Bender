/* AI-authored callable ARRAY differential contract fixture.
 * Compile this SAME file against separately verified baseline/candidate
 * amalgamations through CALLARRAY_AMALGAMATION. No production counters.
 * Ordinary corrected-source coverage only. The registered callback-refresh
 * fixture and source-order checks cover callback boundaries without deliberately
 * moving backing storage. This is not proof of stack movement coverage.
 */
#ifndef CALLARRAY_AMALGAMATION
#error source-verified amalgamation required
#endif
#include CALLARRAY_AMALGAMATION
#include <assert.h>
#include <math.h>
#include <stdio.h>

static BenderTable *fixture_env;
static Bender payload;
static BenderFunction *nested;
static int getter_calls, own_calls, cases;
static Bender keep(Bender x) { bender_gcroot(x); return x; }
static Bender eval_keep(const char *text) {
    Bender out;
    assert(!bender_dostring(fixture_env, text, "callarray-fixture", &out));
    return keep(out);
}

/* mode 0: unchanged generic IN oracle; 1: CALL; 2: TAILCALL.
 * Slot0=callee/receiver, slot1=key, slot2=independent destination.
 * argc concerns the inner call; the outer fixture always takes two arguments. */
static BenderFunction *access_fn(int mode, int argc, unsigned dest) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->slotcount = 3;
    d->arity = d->min_arity = d->max_arity = 2;
    d->bytecode_length = mode == 0 ? 2 : argc + (mode == 2 ? 1 : 2);
    d->bytecode = bender_malloc((size_t)d->bytecode_length * sizeof(uint32_t));
    assert(d->bytecode);
    int pc = 0;
    if (mode == 0) {
        d->bytecode[pc++] = JOP_IN | (dest << 8) | (1u << 24);
    } else {
        for (int i = 0; i < argc; i++) d->bytecode[pc++] = JOP_PUSH | (1u << 8);
        d->bytecode[pc++] = mode == 2 ? JOP_TAILCALL : JOP_CALL | (dest << 8);
    }
    if (mode != 2) d->bytecode[pc++] = JOP_RETURN | (dest << 8);
    assert(pc == d->bytecode_length && !bender_verify(d));
    BenderFunction *fn = bender_thunk(d);
    keep(bender_wrap_function(fn));
    return fn;
}

typedef struct { BenderSignal signal; Bender value; int error_pc; } Outcome;
static Outcome invoke(BenderFunction *fn, Bender receiver, Bender key) {
    Bender args[2] = {receiver, key};
    BenderFiber *f = bender_fiber(fn, 64, 2, args);
    assert(f); keep(bender_wrap_fiber(f));
    Outcome r;
    r.signal = bender_continue(f, bender_wrap_nil(), &r.value);
    keep(r.value); r.error_pc = -1;
    if (r.signal == BENDER_SIGNAL_ERROR) {
        BenderStackFrame *frame = bender_stack_frame(f->data + f->frame);
        assert(frame->func == fn);
        r.error_pc = (int)(frame->pc - fn->def->bytecode);
    }
    return r;
}
static void same(Outcome a, Outcome b, int ok) {
    assert(a.signal == b.signal);
    assert(a.signal == (ok ? BENDER_SIGNAL_OK : BENDER_SIGNAL_ERROR));
    assert(bender_equals(a.value, b.value));
}
static void compare_index(Bender receiver, Bender key, int ok) {
    Outcome oracle = invoke(access_fn(0, 1, 2), receiver, key);
    for (unsigned dest = 0; dest < 3; dest++) {
        Outcome call = invoke(access_fn(1, 1, dest), receiver, key);
        same(oracle, call, ok);
        if (!ok) assert(oracle.error_pc == 0 && call.error_pc == 1);
    }
    Outcome tail = invoke(access_fn(2, 1, 2), receiver, key);
    same(oracle, tail, ok);
    if (!ok) assert(tail.error_pc == 1);
    cases++;
}
static void compare_arity(Bender receiver, int argc) {
    Outcome a = invoke(access_fn(1, argc, 2), receiver, bender_wrap_integer(0));
    Outcome b = invoke(access_fn(2, argc, 2), receiver, bender_wrap_integer(0));
    same(a, b, 0);
    assert(a.error_pc == argc && b.error_pc == argc);
    assert(bender_checktype(a.value, BENDER_STRING));
    const char *text = (const char *)bender_unwrap_string(a.value);
    assert(strstr(text, argc == 0 ? "called with 0 arguments, possibly expected 1" :
                                 "called with 2 arguments, possibly expected 1"));
    cases++;
}
static void expect_call(Bender callee, Bender arg, int argc, Bender expected) {
    for (int mode = 1; mode <= 2; mode++) {
        Outcome r = invoke(access_fn(mode, argc, 0), callee, arg);
        assert(r.signal == BENDER_SIGNAL_OK && bender_equals(r.value, expected));
    }
    cases++;
}

/* Ordinary callbacks reenter/allocate/collect without forced backing movement. */
static int getter(void *data, Bender key, Bender *out) {
    getter_calls++;
    assert(bender_checkint(key) && bender_unwrap_integer(key) == 0);
    int mode = *(int *)data;
    BenderFiber *current = bender_vm.fiber;
    assert(current);
    Bender nested_out;
    assert(bender_pcall(nested, 0, NULL, &nested_out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_vm.fiber == current && bender_equals(nested_out, payload));
    bender_collect();
    if (mode == 2) bender_panic("callarray getter test error");
    if (mode == 1) return 0;
    *out = payload;
    return 1;
}
static Bender own_call(void *data, int32_t argc, Bender *argv) {
    (void)data; (void)argv;
    own_calls++;
    bender_collect();
    return bender_wrap_integer(argc);
}
static Bender echo_cfun(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    return argv[0];
}
static const BenderAbstractType getter_type = {.name = "test/callarray-getter", .get = getter};
static const BenderAbstractType own_type = {.name = "test/callarray-own", .get = getter, .call = own_call};
static const BenderAbstractType no_getter_type = {.name = "test/callarray-no-getter"};
static Bender make_getter(int mode) {
    int *obj = bender_abstract(&getter_type, sizeof(int));
    *obj = mode;
    return keep(bender_wrap_abstract(obj));
}

int main(void) {
    const char *pool = getenv("BENDER_LANE_PAGES");
    assert(pool && !strcmp(pool, "1"));
    assert(!bender_init());
    fixture_env = bender_core_env(NULL); keep(bender_wrap_table(fixture_env));
    payload = eval_keep("@{:identity @[1 2 3]}");
    bender_def(fixture_env, "callarray-payload", payload, "fixture rooted payload");
    nested = bender_unwrap_function(eval_keep("(fn [] (gccollect) callarray-payload)"));

    /* Direct numeric helper audit in the actual compiled amalgamation. */
    const double valid[] = {0.0, -0.0, 1.0, 127.0, 128.0, 255.0, 511.0};
    const double invalid[] = {-1.0, 0.5, -0.5, NAN, INFINITY, -INFINITY,
        (double)INT32_MIN, (double)INT32_MAX, -2147483649.0, 2147483648.0};
    assert(bender_checkint(bender_wrap_number((double)INT32_MIN)));
    assert(bender_checkint(bender_wrap_number((double)INT32_MAX)));
    for (unsigned i = 0; i < sizeof(valid)/sizeof(*valid); i++)
        assert(bender_checkint(bender_wrap_number(valid[i])));
    const double not_int[] = {0.5, -0.5, NAN, INFINITY, -INFINITY, -2147483649.0, 2147483648.0};
    for (unsigned i = 0; i < sizeof(not_int)/sizeof(*not_int); i++)
        assert(!bender_checkint(bender_wrap_number(not_int[i])));
    BenderArray *a = bender_array(512); Bender av = keep(bender_wrap_array(a));
    for (int i = 0; i < 512; i++) bender_array_push(a, bender_wrap_integer(i));
    for (unsigned i = 0; i < sizeof(valid)/sizeof(*valid); i++) compare_index(av, bender_wrap_number(valid[i]), 1);
    for (unsigned i = 0; i < sizeof(invalid)/sizeof(*invalid); i++) compare_index(av, bender_wrap_number(invalid[i]), 0);
    compare_index(av, bender_wrap_nil(), 0);
    compare_index(av, bender_wrap_true(), 0);
    compare_index(av, eval_keep("\"0\""), 0);
    compare_index(av, bender_wrap_integer(512), 0);
    compare_index(eval_keep("@[]"), bender_wrap_integer(0), 0);
    compare_index(eval_keep("@[10]"), bender_wrap_integer(1), 0);
    compare_arity(av, 0); compare_arity(av, 2);

    BenderFunction *cached_call = access_fn(1, 1, 0);
    BenderFunction *cached_tail = access_fn(2, 1, 2);
    const Bender elements[] = {payload, bender_wrap_nil(), bender_wrap_true(), bender_wrap_integer(19), av};
    for (unsigned i = 0; i < sizeof(elements)/sizeof(*elements); i++) {
        a->data[0] = elements[i]; bender_gc_barrier(a, elements[i]);
        compare_index(av, bender_wrap_integer(0), 1);
        Outcome r = invoke(cached_call, av, bender_wrap_integer(0));
        Outcome t = invoke(cached_tail, av, bender_wrap_integer(0));
        assert(r.signal == BENDER_SIGNAL_OK && t.signal == BENDER_SIGNAL_OK);
        assert(bender_equals(r.value, elements[i]) && bender_equals(t.value, elements[i]));
        if (i == 0) assert(bender_unwrap_table(r.value) == bender_unwrap_table(payload));
        if (i == 4) assert(bender_unwrap_array(t.value) == a);
    }
    int32_t old_capacity = a->capacity;
    for (int i = 0; i <= old_capacity; i++) bender_array_push(a, bender_wrap_integer(23));
    assert(a->capacity > old_capacity);
    Outcome grown = invoke(cached_call, av, bender_wrap_integer(a->count - 1));
    assert(grown.signal == BENDER_SIGNAL_OK && bender_equals(grown.value, bender_wrap_integer(23)));
    bender_array_setcount(a, 1);
    Outcome shrunk = invoke(cached_call, av, bender_wrap_integer(1));
    assert(shrunk.signal == BENDER_SIGNAL_ERROR && shrunk.error_pc == 1);

    const char *indexed[] = {"[10]", "\"a\"", "@\"a\"", "@{0 :yes}", "{0 :yes}"};
    for (unsigned i = 0; i < sizeof(indexed)/sizeof(*indexed); i++) {
        Bender x = eval_keep(indexed[i]); compare_index(x, bender_wrap_integer(0), 1);
        compare_index(x, bender_wrap_integer(255), i >= 3);
        compare_arity(x, 0); compare_arity(x, 2);
    }
    for (int mode = 0; mode < 3; mode++) {
        int before = getter_calls;
        compare_index(make_getter(mode), bender_wrap_integer(0), mode == 0);
        assert(getter_calls == before + 5);
    }
    Bender no_get = keep(bender_wrap_abstract(bender_abstract(&no_getter_type, 1)));
    compare_index(no_get, bender_wrap_integer(0), 0);
    int *own_data = bender_abstract(&own_type, sizeof(int)); *own_data = 0;
    Bender own = keep(bender_wrap_abstract(own_data));
    int before_get = getter_calls, before_own = own_calls;
    for (int n = 0; n <= 2; n++) expect_call(own, bender_wrap_integer(0), n, bender_wrap_integer(n));
    assert(getter_calls == before_get && own_calls == before_own + 6);

    expect_call(eval_keep("(fn [x] x)"), payload, 1, payload);
    expect_call(bender_wrap_cfunction(echo_cfun), payload, 1, payload);
    bender_def(fixture_env, "callarray-array", av, "fixture array");
    expect_call(eval_keep("(fn [k] (callarray-array k))"), bender_wrap_integer(0), 1, av);
    expect_call(eval_keep(":go"), eval_keep("@{:go (fn [self] :done)}"), 1, eval_keep(":done"));
    /* Opposite dispatch: callable numeric key, argument is receiver. */
    expect_call(bender_wrap_integer(0), av, 1, av);
    bender_deinit();
    printf("AI-authored callable-array ordinary contracts passed cases=%d\n", cases);
    return 0;
}
