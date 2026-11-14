/* AI-authored native-vs-VM differential for identity-hashed keys in the
 * executor table-read fast paths (bender_native_table_get_fast, used by the
 * guarded `get` emission, and bender_native_container_call_fast, used for
 * `(receiver key)` calls on tables and structs).
 *
 * Built against generated native.c from test/fixtures/native-identity-key.ben
 * and the generated ids.h (NXID_<fn> -> manifest id). For every key type the
 * fast path admits (array, buffer, table, function, cfunction, fiber,
 * pointer) it checks hit, miss and prototype-chain hit against the VM, that
 * the lookup stays native (no JOP_GET / JOP_CALL region exit), and that no
 * abstract hash/compare hook runs. Tuple, struct and abstract keys must keep
 * exiting to the VM and must produce identical results and identical
 * hook-call counts. */
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-diff-harness.h"

static int hook_hash, hook_cmp;
static int32_t ab_hash(void *p, size_t len) { (void)len; hook_hash++; return *(int32_t *)p; }
static int ab_cmp(void *l, void *r) { hook_cmp++; return *(int32_t *)l - *(int32_t *)r; }
static const BenderAbstractType AB = {
    .name = "identity/ab", .compare = ab_cmp, .hash = ab_hash,
};
static Bender cf_dummy(int32_t argc, Bender *argv) { (void)argc; (void)argv; return bender_wrap_nil(); }
static int ptr_dummy_a, ptr_dummy_b;

static Bender mk_abstract(int32_t tag) {
    BenderAbstract a = bender_abstract(&AB, sizeof(int32_t));
    *(int32_t *)a = tag;
    return bender_wrap_abstract(a);
}
static Bender mk_tuple2(int a, int b) {
    Bender *t = bender_tuple_begin(2);
    t[0] = bender_wrap_integer(a);
    t[1] = bender_wrap_integer(b);
    return bender_wrap_tuple(bender_tuple_end(t));
}
static BenderArray *rooted_array(void) {
    BenderArray *a = bender_array(8);
    bender_gcroot(bender_wrap_array(a));
    return a;
}

typedef struct { const char *name; BenderFunction *fn; const BenderNativeCode *code; uint64_t *entries; } Target;

/* Run `t` with receiver/keys; compare native to VM; report deltas. */
static void check(const Target *t, Bender recv, BenderArray *keys,
                  uint64_t *get_exits, uint64_t *call_exits, int *hash_delta) {
    Bender argv[2] = { recv, bender_wrap_array(keys) };
    NxhRun vm, nat;
    int h0 = hook_hash, c0 = hook_cmp;
    nxh_run_fn(t->fn, 0, t->code, TEST_BUDGET, 2, argv, &vm);
    int vm_hash = hook_hash - h0, vm_cmp = hook_cmp - c0;
    h0 = hook_hash; c0 = hook_cmp;
    uint64_t g0 = bender_native_exit_stat(JOP_GET), k0 = bender_native_exit_stat(JOP_CALL) + bender_native_exit_stat(JOP_CALL_K) + bender_native_exit_stat(JOP_CALL_I) + bender_native_exit_stat(JOP_CALL_1);
    uint64_t e0 = *t->entries;
    nxh_run_fn(t->fn, 1, t->code, TEST_BUDGET, 2, argv, &nat);
    *get_exits = bender_native_exit_stat(JOP_GET) - g0;
    /* AI-authored (bytecode increment 2): superinstruction call exits too. */
    *call_exits = bender_native_exit_stat(JOP_CALL) + bender_native_exit_stat(JOP_CALL_K) + bender_native_exit_stat(JOP_CALL_I) + bender_native_exit_stat(JOP_CALL_1) - k0;
    *hash_delta = hook_hash - h0;
    assert(*t->entries > e0 && "native descriptor never entered");
    nxh_same(&vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_OK);
    /* Abstract hooks must run exactly as often natively as in the VM. */
    assert(hook_hash - h0 == vm_hash && hook_cmp - c0 == vm_cmp);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    nxh_init(argv[1]);
    BenderFunction *get_sum = nxh_lookup("get-sum");
    BenderFunction *call_sum = nxh_lookup("call-sum");
    BenderFunction *nop = nxh_lookup("nop");
    Target tg = { "get-sum", get_sum, &NX_CODE(get_sum), &NX_ENTRIES(get_sum) };
    Target tc = { "call-sum", call_sum, &NX_CODE(call_sum), &NX_ENTRIES(call_sum) };

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(get_sum, tg.code));
    assert(!get_sum->def->native_code);
    puts("default-off: identity-key registration refused");
    bender_deinit();
    return 0;
#endif

    /* Key universe. Every pure-type key is stored in T with value index+1. */
    BenderArray *arr0 = rooted_array(), *arr1 = rooted_array();
    BenderBuffer *buf0 = bender_buffer(4); bender_gcroot(bender_wrap_buffer(buf0));
    BenderTable *tab0 = bender_table(2); bender_gcroot(bender_wrap_table(tab0));
    BenderFiber *fib0 = bender_fiber(nop, 64, 0, NULL); bender_gcroot(bender_wrap_fiber(fib0));
    Bender k_arr = bender_wrap_array(arr0), k_buf = bender_wrap_buffer(buf0),
           k_tab = bender_wrap_table(tab0), k_fn = bender_wrap_function(call_sum),
           k_cf = bender_wrap_cfunction(cf_dummy), k_fib = bender_wrap_fiber(fib0),
           k_ptr = bender_wrap_pointer(&ptr_dummy_a);
    Bender k_proto_arr = bender_wrap_array(arr1);  /* only in the prototype */
    Bender k_ab = mk_abstract(7), k_tup = mk_tuple2(1, 2);
    bender_gcroot(k_ab); bender_gcroot(k_tup);

    BenderTable *proto = bender_table(2); bender_gcroot(bender_wrap_table(proto));
    BenderTable *T = bender_table(8); bender_gcroot(bender_wrap_table(T));
    T->proto = proto;
    Bender pure[7] = { k_arr, k_buf, k_tab, k_fn, k_cf, k_fib, k_ptr };
    for (int i = 0; i < 7; i++) bender_table_put(T, pure[i], bender_wrap_integer(i + 1));
    bender_table_put(proto, k_proto_arr, bender_wrap_integer(50));
    bender_table_put(T, k_ab, bender_wrap_integer(100));      /* abstract key present */
    bender_table_put(T, k_tup, bender_wrap_integer(200));     /* tuple key present */
    bender_table_put(T, bender_wrap_integer(3), bender_wrap_integer(300)); /* number key */

    /* Struct receiver with the same pure keys (call-sum only). */
    BenderKV *sb = bender_struct_begin(7);
    for (int i = 0; i < 7; i++) bender_struct_put(sb, pure[i], bender_wrap_integer(i + 1));
    Bender S = bender_wrap_struct(bender_struct_end(sb));
    bender_gcroot(S);

    /* Query lists. */
    BenderArray *q_hit = rooted_array(), *q_proto = rooted_array(), *q_miss = rooted_array(),
                *q_all = rooted_array(), *q_nonpure = rooted_array();
    for (int i = 0; i < 7; i++) bender_array_push(q_hit, pure[i]);
    bender_array_push(q_proto, k_proto_arr);
    /* Misses: fresh objects of every pure identity type, a second pointer. */
    bender_array_push(q_miss, bender_wrap_array(bender_array(1)));
    bender_array_push(q_miss, bender_wrap_buffer(bender_buffer(1)));
    bender_array_push(q_miss, bender_wrap_table(bender_table(1)));
    bender_array_push(q_miss, bender_wrap_fiber(bender_fiber(nop, 64, 0, NULL)));
    bender_array_push(q_miss, bender_wrap_pointer(&ptr_dummy_b));
    bender_array_push(q_miss, bender_wrap_function(get_sum));
    for (int i = 0; i < 7; i++) bender_array_push(q_all, pure[i]);
    bender_array_push(q_all, k_proto_arr);
    for (int i = 0; i < q_miss->count; i++) bender_array_push(q_all, q_miss->data[i]);
    bender_array_push(q_all, bender_wrap_integer(3));
    bender_array_push(q_all, bender_ckeywordv("absent"));
    /* Non-pure: abstract (user hash/compare hooks) and a freshly built tuple
     * equal by content to a stored tuple key. */
    bender_array_push(q_nonpure, k_ab);
    bender_array_push(q_nonpure, mk_tuple2(1, 2));
    bender_array_push(q_nonpure, k_arr);

    BenderArray *lists[] = { q_hit, q_proto, q_miss, q_all };
    const char *lnames[] = { "hit", "proto", "miss", "all" };
    uint64_t ge, ce; int hd;

    /* The pure lookups must complete without a VM exit and without ever
     * touching an abstract hook, although T holds abstract/tuple keys. */
    for (int li = 0; li < 4; li++) {
        check(&tg, bender_wrap_table(T), lists[li], &ge, &ce, &hd);
        assert(ge == 0 && "get with identity key left the executor");
        assert(hd == 0 && "pure key lookup invoked an abstract hook");
        check(&tc, bender_wrap_table(T), lists[li], &ge, &ce, &hd);
        assert(ce == 0 && "container call with identity key left the executor");
        assert(hd == 0);
        check(&tc, S, lists[li], &ge, &ce, &hd);
        assert(ce == 0 && "struct container call with identity key left the executor");
        printf("identity keys native (%s): table get/call + struct call match VM, 0 exits\n", lnames[li]);
    }

    /* Non-pure keys keep exiting to the VM, with identical results and
     * identical hook-call counts (checked inside check()). */
    check(&tg, bender_wrap_table(T), q_nonpure, &ge, &ce, &hd);
    assert(ge > 0 && "abstract/tuple key was not left to the VM");
    check(&tc, bender_wrap_table(T), q_nonpure, &ge, &ce, &hd);
    assert(ce > 0);
    puts("tuple/abstract keys still exit to the VM with identical results and hooks");

    /* GC between runs: lookups depend on stable object addresses. */
    bender_collect();
    check(&tg, bender_wrap_table(T), q_all, &ge, &ce, &hd);
    assert(ge == 0);
    puts("identity keys stable across a collection");

    bender_deinit();
    return 0;
}
