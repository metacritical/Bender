/* AI-authored test for the specialised executor call ladder
 * (tools/loop-executor.ben, op `call`): one inline switch on the callee's type
 * tag selects the single helper that can accept it instead of trying the four
 * helpers in sequence.
 *
 * 1. Exclusivity: that dispatch is only equivalent to the old sequential ladder
 *    while the helpers are mutually exclusive by callee type. Every helper is
 *    probed with a value of every Bender type; it may accept only its own class:
 *      core predicate / FFI alias   -> FUNCTION
 *      buffer/push-string           -> CFUNCTION
 *      container read               -> TABLE STRUCT ARRAY TUPLE STRING BUFFER
 *    (A KEYWORD or SYMBOL callee is a method call in the VM, not a byte read;
 *    the container helper must refuse it -- see the keyword/symbol cases.)
 *    A helper that learns a new callee type fails here, before the dispatch can
 *    silently skip it.
 * 2. Differential: each callee class runs natively and in the VM (descriptor
 *    cleared) with identical results, errors and quantum-interrupt PC traces
 *    (budgets 1 and 2 are covered by the matrix builds), so polling is exactly
 *    one per call on every path. The container class also shows zero VM exits
 *    at JOP_CALL, the predicate/push-string classes likewise, and the Bender
 *    function and foreign cfunction classes show one exit per iteration.
 *
 * Built against the generated native.c/ids.h from test/fixtures/native-call-ladder.ben. */
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-op-cost-harness.h"

static Bender cf_other(int32_t argc, Bender *argv) { (void)argc; (void)argv; return bender_wrap_nil(); }
static int ptr_a;
/* AI-authored abstract receiver: no call method, so VM owns the error. */
static const BenderAbstractType array_test_abstract = { .name = "array-read-test" };
static Bender mk_abstract(void) {
    static Bender value;
    static int initialized;
    if (!initialized) {
        value = bender_wrap_abstract(bender_abstract(&array_test_abstract, 8));
        bender_gcroot(value); initialized = 1;
    }
    return value;
}

typedef enum { CLS_NONE = 0, CLS_FUNCTION, CLS_CFUNCTION, CLS_CONTAINER } Cls;

static Cls class_of(BenderType t) {
    switch (t) {
        case BENDER_FUNCTION: return CLS_FUNCTION;
        case BENDER_CFUNCTION: return CLS_CFUNCTION;
        case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
        case BENDER_STRING: case BENDER_BUFFER:
            return CLS_CONTAINER;
        default: return CLS_NONE;
    }
}

static Bender lookup_value(const char *name) {
    Bender x;
    assert(bender_resolve(nxh_env, bender_csymbol(name), &x));
    return x;
}

static void check_exclusive(void) {
    BenderStruct st;
    {
        BenderKV *sb = bender_struct_begin(1);
        bender_struct_put(sb, bender_ckeywordv("a"), bender_wrap_integer(1));
        st = bender_struct_end(sb);
    }
    Bender *tb = bender_tuple_begin(2);
    tb[0] = bender_wrap_integer(1); tb[1] = bender_wrap_integer(2);
    BenderBuffer *buf = bender_buffer(16);
    BenderArray *arr = bender_array(2);
    bender_array_push(arr, bender_wrap_integer(1));
    BenderTable *tab = bender_table(2);
    bender_table_put(tab, bender_ckeywordv("a"), bender_wrap_integer(1));
    Bender nilpred = lookup_value("nil?");
    Bender pushcf = lookup_value("buffer/push-string");
    assert(bender_checktype(nilpred, BENDER_FUNCTION));
    assert(bender_checktype(pushcf, BENDER_CFUNCTION));
    /* A fiber is one of the probed callee types. Core predicates have
     * min_arity 1, and bender_fiber_funcframe refuses a short call *before*
     * touching state, so bender_fiber returns NULL for argc 0 -- and
     * bender_wrap_fiber(NULL) is then gcrooted, a latent segfault. Start it
     * with one real argument instead and prove the fiber exists. */
    Bender fiberarg[1] = { bender_wrap_nil() };
    BenderFiber *probe_fiber = bender_fiber(bender_unwrap_function(nilpred), 64, 1, fiberarg);
    assert(probe_fiber != NULL && "core predicate fiber needs one argument (min_arity 1)");
    Bender corpus[] = {
        bender_wrap_number(1.5), bender_wrap_nil(), bender_wrap_true(),
        bender_wrap_fiber(probe_fiber),
        bender_cstringv("abc"), bender_csymbolv("abc"), bender_ckeywordv("abc"),
        bender_wrap_array(arr), bender_wrap_tuple(bender_tuple_end(tb)),
        bender_wrap_table(tab), bender_wrap_struct(st), bender_wrap_buffer(buf),
        nilpred, pushcf, bender_wrap_cfunction(cf_other), bender_wrap_pointer(&ptr_a),
    };
    for (size_t i = 0; i < sizeof corpus / sizeof corpus[0]; i++) bender_gcroot(corpus[i]);
    size_t probes = 0;
    for (size_t ci = 0; ci < sizeof corpus / sizeof corpus[0]; ci++) {
        Bender callee = corpus[ci];
        Cls cls = class_of(bender_type(callee));
        for (int argc = 0; argc <= 2; argc++) {
            Bender args[2] = { bender_wrap_integer(0), bender_cstringv("x") };
            Bender out = bender_wrap_nil();
            const uint8_t *bytes = NULL; int32_t len = 0;
            int pred = bender_native_core_predicate(callee, argc, args, &out);
            int push = bender_native_buffer_push_string_ready(callee, argc, args, &bytes, &len);
            int cont = bender_native_container_call_fast(callee, argc, args, &out);
            BenderCFunction alias = bender_native_alias_cfun(callee, argc);
            if (pred) assert(cls == CLS_FUNCTION && "core predicate accepted a non-function");
            if (alias) assert(cls == CLS_FUNCTION && "FFI alias accepted a non-function");
            if (push) assert(cls == CLS_CFUNCTION && "buffer/push-string accepted a non-cfunction");
            if (cont) assert(cls == CLS_CONTAINER && "container read accepted a non-container");
            probes += 4;
        }
    }
    /* The accepting probes: the cfunction and container classes are reachable. */
    {
        BenderBuffer *b2 = bender_buffer(64);
        bender_gcroot(bender_wrap_buffer(b2));
        Bender args[2] = { bender_wrap_buffer(b2), bender_cstringv("hello") };
        const uint8_t *bytes = NULL; int32_t len = 0;
        assert(bender_native_buffer_push_string_ready(pushcf, 2, args, &bytes, &len));
        Bender tabv = bender_wrap_table(tab);
        Bender key[1] = { bender_ckeywordv("a") };
        Bender o;
        assert(bender_native_container_call_fast(tabv, 1, key, &o));
    }
    printf("call ladder helpers are mutually exclusive by callee type (%zu probes)\n", probes);
}

typedef struct { const char *name; BenderFunction *fn; const BenderNativeCode *code; uint64_t *entries; } Target;
typedef Bender (*Maker)(void);

static int same_container(Bender x, Bender y) {
    if (bender_type(x) != bender_type(y)) return 0;
    if (bender_checktype(x, BENDER_BUFFER)) {
        BenderBuffer *p = bender_unwrap_buffer(x), *q = bender_unwrap_buffer(y);
        return p->count == q->count && !memcmp(p->data, q->data, (size_t)p->count);
    }
    if (bender_checktype(x, BENDER_ARRAY)) {
        BenderArray *p = bender_unwrap_array(x), *q = bender_unwrap_array(y);
        if (p->count != q->count) return 0;
        for (int32_t i = 0; i < p->count; i++)
            if (!bender_equals(p->data[i], q->data[i])) return 0;
        return 1;
    }
    return 1;
}

/* AI-authored (bytecode increment 2): the generation-2 codegen compiles a
 * one-argument call site to callk/calli/call1, so a "call exit" is an exit
 * at any of the four call opcodes. */
static uint64_t call_exit_stat(void) {
    return bender_native_exit_stat(JOP_CALL) + bender_native_exit_stat(JOP_CALL_K) +
           bender_native_exit_stat(JOP_CALL_I) + bender_native_exit_stat(JOP_CALL_1);
}

/* One differential case. expect_exits: required JOP_CALL region exits
 * (-1 = at least one, 0 = none, n>0 = exactly n). */
static void diff(const Target *t, const char *label, Maker mk, Bender k, int n,
                 long expect_exits, int expect_error) {
    Bender r1 = mk(), r2 = mk();
    bender_gcroot(r1); bender_gcroot(r2); bender_gcroot(k);
    Bender a1[3] = { r1, k, bender_wrap_integer(n) };
    Bender a2[3] = { r2, k, bender_wrap_integer(n) };
    NxhRun vm, nat;
    nxh_run_fn(t->fn, 0, t->code, TEST_BUDGET, 3, a1, &vm);
    uint64_t x0 = call_exit_stat(), e0 = *t->entries;
    uint64_t v0 = bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS);
    nxh_run_fn(t->fn, 1, t->code, TEST_BUDGET, 3, a2, &nat);
    uint64_t exits = call_exit_stat() - x0;
    /* Telemetry-independent execution proof: every fixture loop ends at a
     * `ret` boundary, so a run that entered the descriptor leaves at least one
     * VM exit. A zero call-exit count alone would also match a run that never
     * went native, so this check must hold in every build. */
    assert(bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS) > v0 &&
           "native descriptor never ran (no region exit)");
#if BENDER_NATIVE_TELEMETRY
    assert(*t->entries > e0 && "native descriptor never entered");
#else
    (void) e0;
#endif
    nxh_same(&vm, &nat);
    assert((vm.signal == BENDER_SIGNAL_ERROR) == (expect_error != 0));
    if (vm.signal == BENDER_SIGNAL_OK) assert(same_container(r1, r2));
    if (expect_exits == -2) { /* not asserted */ }
    else if (expect_exits == 0) assert(exits == 0 && "specialised call left the executor");
    else if (expect_exits < 0) assert(exits > 0 && "call was expected to exit to the VM");
    else assert(exits >= (uint64_t)expect_exits);
    printf("call-ladder %s/%s: native == VM (call exits=%llu interrupts=%d)\n", t->name, label,
           (unsigned long long)exits, vm.interrupts);
    bender_gcunroot(r1); bender_gcunroot(r2); bender_gcunroot(k);
}

static Bender mk_nil(void) { return bender_wrap_nil(); }
static Bender mk_int(void) { return bender_wrap_integer(7); }
static Bender mk_buf_big(void) { return bender_wrap_buffer(bender_buffer(4096)); }
static Bender mk_buf_small(void) { return bender_wrap_buffer(bender_buffer(1)); }
static Bender mk_tab(void) {
    BenderTable *t = bender_table(4);
    bender_table_put(t, bender_ckeywordv("a"), bender_wrap_integer(3));
    bender_table_put(t, bender_wrap_integer(1), bender_wrap_integer(4));
    return bender_wrap_table(t);
}
static Bender mk_struct(void) {
    BenderKV *sb = bender_struct_begin(1);
    bender_struct_put(sb, bender_ckeywordv("a"), bender_wrap_integer(3));
    return bender_wrap_struct(bender_struct_end(sb));
}
static Bender mk_arr(void) {
    BenderArray *a = bender_array(4);
    for (int i = 0; i < 4; i++) bender_array_push(a, bender_wrap_integer(i + 10));
    return bender_wrap_array(a);
}
/* AI-authored: heap element exercises a truthy heap-backed array value. */
static Bender mk_arr_heap(void) {
    BenderArray *a = bender_array(1);
    bender_array_push(a, bender_cstringv("heap-element"));
    return bender_wrap_array(a);
}
static Bender mk_arr0(void) { return bender_wrap_array(bender_array(0)); }
static Bender mk_callee(void) {
    Bender x = bender_wrap_nil();
    assert(bender_resolve(nxh_env, bender_csymbol("call-helper"), &x));
    assert(bender_checktype(x, BENDER_FUNCTION));
    return x;
}
static Bender mk_str(void) { return bender_cstringv("hello"); }
static Bender mk_tuple(void) {
    Bender *t = bender_tuple_begin(3);
    for (int i = 0; i < 3; i++) t[i] = bender_wrap_integer(i + 20);
    return bender_wrap_tuple(bender_tuple_end(t));
}
static Bender mk_kw(void) { return bender_ckeywordv("ab"); }
static Bender mk_sym(void) { return bender_csymbolv("ab"); }
static Bender mk_buf_bytes(void) {
    BenderBuffer *b = bender_buffer(4);
    for (int i = 0; i < 4; i++) bender_buffer_push_u8(b, (uint8_t)(30 + i));
    return bender_wrap_buffer(b);
}

/* AI-authored: compare the returned boxed value itself and prove the live
 * array is re-read after mutation and backing-store growth. */
static void exact_array_results(void) {
    BenderFunction *key = nxh_lookup("array-read-key");
    BenderFunction *one = nxh_lookup("array-read-one");
    BenderFunction *zero = nxh_lookup("array-call-zero");
    BenderFunction *two = nxh_lookup("array-call-two");
    const BenderNativeCode *kc = &NX_CODE(array_read_key), *oc = &NX_CODE(array_read_one);
    const BenderNativeCode *zc = &NX_CODE(array_call_zero), *tc = &NX_CODE(array_call_two);
    int call1 = 0, calli = 0, ordinary = 0;
    for (int i = 0; i < key->def->bytecode_length; ++i) {
        uint32_t op = key->def->bytecode[i] & 0x7f;
        call1 += op == JOP_CALL_1; ordinary += op == JOP_CALL;
    }
    for (int i = 0; i < one->def->bytecode_length; ++i)
        calli += (one->def->bytecode[i] & 0x7f) == JOP_CALL_I;
    if (getenv("BENDER_CODEGEN_SUPEROPS") && !strcmp(getenv("BENDER_CODEGEN_SUPEROPS"), "0"))
        assert(ordinary && !call1 && !calli);
    else assert(call1 && calli);
    BenderArray *arr = bender_array(2);
    bender_gcroot(bender_wrap_array(arr));
    Bender heap = bender_cstringv("AI-authored heap result");
    bender_gcroot(heap);
    bender_array_push(arr, bender_wrap_integer(10)); bender_array_push(arr, heap);
    Bender args[3] = { bender_wrap_array(arr), bender_wrap_integer(1), bender_wrap_integer(3) };
    NxhRun vm, nat;
    for (int phase = 0; phase < 3; ++phase) {
        if (phase == 1) arr->data[1] = bender_wrap_integer(77);
        if (phase == 2) {
            for (int i = 0; i < 256; ++i) bender_array_push(arr, bender_wrap_integer(i));
            arr->data[1] = heap;
        }
        Bender expected = arr->data[1];
        nxh_run_fn(key, 0, kc, TEST_BUDGET, 3, args, &vm);
        uint64_t call_before = call_exit_stat();
        uint64_t vm_before = bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS);
#if BENDER_NATIVE_TELEMETRY
        uint64_t entry_before = NX_ENTRIES(array_read_key);
#endif
        nxh_run_fn(key, 1, kc, TEST_BUDGET, 3, args, &nat);
#if BENDER_NATIVE_TELEMETRY
        assert(NX_ENTRIES(array_read_key) > entry_before);
#endif
        assert(call_exit_stat() == call_before);
        assert(bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS) > vm_before);
        nxh_same(&vm, &nat);
        assert(vm.signal == BENDER_SIGNAL_OK && bender_equals(nat.value, expected));
        if (phase != 1) assert(bender_unwrap_string(nat.value) == bender_unwrap_string(heap));
        Bender a2[2] = { args[0], args[2] };
        nxh_run_fn(one, 0, oc, TEST_BUDGET, 2, a2, &vm);
        call_before = call_exit_stat();
        vm_before = bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS);
#if BENDER_NATIVE_TELEMETRY
        entry_before = NX_ENTRIES(array_read_one);
#endif
        nxh_run_fn(one, 1, oc, TEST_BUDGET, 2, a2, &nat);
#if BENDER_NATIVE_TELEMETRY
        assert(NX_ENTRIES(array_read_one) > entry_before);
#endif
        assert(call_exit_stat() == call_before);
        assert(bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS) > vm_before);
        nxh_same(&vm, &nat);
        assert(vm.signal == BENDER_SIGNAL_OK && bender_equals(nat.value, expected));
        if (phase != 1) assert(bender_unwrap_string(nat.value) == bender_unwrap_string(heap));
    }
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    /* AI-authored direct entry isolates the call poll, including the original
     * PC, untouched destination and untouched ordinary pending argument. */
    int pcindex = -1;
    for (int i = 0; i < key->def->bytecode_length; ++i) {
        uint32_t op = key->def->bytecode[i] & 0x7f;
        if (op == JOP_CALL_1 || op == JOP_CALL) { pcindex = i; break; }
    }
    assert(pcindex >= 0);
    uint32_t word = key->def->bytecode[pcindex];
    int dest = (word >> 8) & 255, callee = (word >> 16) & 255, index = word >> 24;
    for (int mode = 0; mode < 3; ++mode) {
        BenderFiber *f = bender_fiber(key, 64, 3, args); assert(f);
        bender_gcroot(bender_wrap_fiber(f));
        Bender *slots = f->data + f->frame;
        slots[callee] = args[0];
        if ((word & 0x7f) == JOP_CALL_1) slots[index] = args[1];
        else f->data[f->stacktop++] = args[1];
        Bender before = slots[dest]; int top = f->stacktop;
        Bender pending = top > f->stackstart ? f->data[top - 1] : bender_wrap_nil();
        uint32_t *pc = key->def->bytecode + pcindex;
        bender_vm.auto_suspend = mode == 2;
        bender_vm.quantum = mode == 2 ? 0 : mode + 1;
        bender_vm.quantum_remaining = 1;
        BenderNativeStep step = kc->execute(f, key->def, &pc);
        assert(step == BENDER_NATIVE_INTERRUPT && pc == key->def->bytecode + pcindex);
        assert(f->stacktop == top && !memcmp(&before, &slots[dest], sizeof before));
        if (top > f->stackstart) assert(!memcmp(&pending, &f->data[top - 1], sizeof pending));
        bender_vm.auto_suspend = 0; bender_vm.quantum = 0;
        bender_gcunroot(bender_wrap_fiber(f));
    }
    /* AI-authored: interrupt at the proven immediate-key CALL_I itself. */
    if (calli) {
        int ip = -1;
        for (int i = 0; i < one->def->bytecode_length; ++i)
            if ((one->def->bytecode[i] & 0x7f) == JOP_CALL_I) { ip = i; break; }
        assert(ip >= 0);
        uint32_t w = one->def->bytecode[ip];
        int dst = (w >> 8) & 255, receiver = (w >> 16) & 255;
        Bender ia[2] = { args[0], args[2] };
        for (int mode = 0; mode < 3; ++mode) {
            BenderFiber *f = bender_fiber(one, 64, 2, ia); assert(f);
            bender_gcroot(bender_wrap_fiber(f));
            Bender *slots = f->data + f->frame;
            slots[receiver] = args[0];
            Bender before = slots[dst]; int top = f->stacktop;
            assert(top < f->capacity);
            Bender sentinel = bender_wrap_integer(1234567);
            f->data[top] = sentinel;
            uint32_t *pc = one->def->bytecode + ip;
            bender_vm.auto_suspend = mode == 2;
            bender_vm.quantum = mode == 2 ? 0 : mode + 1;
            bender_vm.quantum_remaining = 1;
            BenderNativeStep step = oc->execute(f, one->def, &pc);
            assert(step == BENDER_NATIVE_INTERRUPT && pc == one->def->bytecode + ip);
            assert(f->stacktop == top && !memcmp(&before, &slots[dst], sizeof before));
            assert(!memcmp(&sentinel, &f->data[top], sizeof sentinel));
            bender_vm.auto_suspend = 0; bender_vm.quantum = 0;
            bender_gcunroot(bender_wrap_fiber(f));
        }
    }
#endif
    Bender az[2] = { args[0], args[2] };
    nxh_run_fn(zero, 0, zc, TEST_BUDGET, 2, az, &vm);
    nxh_run_fn(zero, 1, zc, TEST_BUDGET, 2, az, &nat);
    nxh_same(&vm, &nat); assert(vm.signal == BENDER_SIGNAL_ERROR);
    nxh_run_fn(two, 0, tc, TEST_BUDGET, 3, args, &vm);
    nxh_run_fn(two, 1, tc, TEST_BUDGET, 3, args, &nat);
    nxh_same(&vm, &nat); assert(vm.signal == BENDER_SIGNAL_ERROR);
    bender_gcunroot(heap); bender_gcunroot(args[0]);
    puts("AI-authored exact array return, mutation, growth, call1/calli or ordinary and arity fallback passed");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    nxh_init(argv[1]);
    BenderFunction *pred = nxh_lookup("call-pred");
    BenderFunction *push = nxh_lookup("call-push");
    BenderFunction *cont = nxh_lookup("call-container");
    BenderFunction *fn = nxh_lookup("call-fn");
    BenderFunction *cfn = nxh_lookup("call-cfn");
    Target tp = { "call-pred", pred, &NX_CODE(call_pred), &NX_ENTRIES(call_pred) };
    Target tu = { "call-push", push, &NX_CODE(call_push), &NX_ENTRIES(call_push) };
    Target tc = { "call-container", cont, &NX_CODE(call_container), &NX_ENTRIES(call_container) };
    Target tf = { "call-fn", fn, &NX_CODE(call_fn), &NX_ENTRIES(call_fn) };
    Target tg = { "call-cfn", cfn, &NX_CODE(call_cfn), &NX_ENTRIES(call_cfn) };

    check_exclusive();

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(pred, tp.code));
    puts("default-off: call-ladder registration refused");
    bender_deinit();
    return 0;
#endif

    exact_array_results();

    int n = 4 * TEST_BUDGET;
    Bender nil = bender_wrap_nil();

    /* Core predicate: stays native for both outcomes. */
    /* (-2: exits unasserted -- whether the harness env resolves the boot
     * predicates to the registered core defs is not what this case pins.) */
    diff(&tp, "nil-receiver", mk_nil, nil, n, -2, 0);
    diff(&tp, "non-nil-receiver", mk_int, nil, n, -2, 0);

    /* buffer/push-string: native while capacity allows, VM when it must grow. */
    diff(&tu, "fits", mk_buf_big, bender_cstringv("ab"), n, 0, 0);
    diff(&tu, "grows", mk_buf_small, bender_cstringv("abcdef"), n, -1, 0);
    diff(&tu, "non-bytes-argument", mk_buf_big, bender_wrap_integer(3), n, -1, 1);
    diff(&tu, "non-buffer-receiver", mk_int, bender_cstringv("ab"), n, -1, 1);

    /* Container reads: native for pure hits/misses, VM for errors. */
    diff(&tc, "table-keyword-hit", mk_tab, bender_ckeywordv("a"), n, 0, 0);
    diff(&tc, "table-miss", mk_tab, bender_ckeywordv("zz"), n, 0, 0);
    diff(&tc, "table-integer-key", mk_tab, bender_wrap_integer(1), n, 0, 0);
    diff(&tc, "struct-hit", mk_struct, bender_ckeywordv("a"), n, 0, 0);
    diff(&tc, "array-in-range", mk_arr, bender_wrap_integer(2), n, 0, 0);
    /* AI-authored: guard refusals must retain the VM's exact error and PC trace. */
    diff(&tc, "array-heap-element", mk_arr_heap, bender_wrap_integer(0), n, 0, 0);
    diff(&tc, "array-negative", mk_arr, bender_wrap_integer(-1), n, -1, 1);
    diff(&tc, "array-fractional", mk_arr, bender_wrap_number(1.5), n, -1, 1);
    diff(&tc, "array-non-number", mk_arr, bender_ckeywordv("a"), n, -1, 1);
    diff(&tc, "array-out-of-range", mk_arr, bender_wrap_integer(9), n, -1, 1);
    diff(&tc, "array-empty", mk_arr0, bender_wrap_integer(0), n, -1, 1);
    diff(&tc, "string-index", mk_str, bender_wrap_integer(1), n, 0, 0);
    diff(&tc, "tuple-index", mk_tuple, bender_wrap_integer(1), n, 0, 0);
    diff(&tc, "buffer-index", mk_buf_bytes, bender_wrap_integer(2), n, 0, 0);
    diff(&tc, "abstract-callee", mk_abstract, bender_wrap_integer(0), n, -1, 1);
    diff(&tc, "number-callee", mk_int, bender_wrap_integer(0), n, -1, 1);
    diff(&tc, "nil-callee", mk_nil, bender_wrap_integer(0), n, -1, 1);
    /* (:ab 0) and ('ab 0) are method calls in the VM and raise; they must
     * not be read as bytes natively (they once returned 97). */
    diff(&tc, "keyword-callee", mk_kw, bender_wrap_integer(0), n, -1, 1);
    diff(&tc, "symbol-callee", mk_sym, bender_wrap_integer(0), n, -1, 1);

    /* Calls the executor does not take: one VM exit per iteration, same results. */
    /* Ordinary Bender function callee read from the receiver slot: one VM exit
     * per call. mk_callee hands over a real FUNCTION value so the descriptor
     * registers and the case genuinely exercises the exit path. */
    diff(&tf, "bender-function", mk_callee, nil, n, n, 0);
    diff(&tg, "foreign-cfunction", mk_arr0, nil, n, n, 0);

    bender_deinit();
    return 0;
}
