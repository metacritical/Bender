/* AI-authored native-vs-VM differential for the S3-lite executor fast paths:
 * the inline keyword field read at (record :key) call sites and the native
 * identity / mixed-type `=`.
 *
 * Built against generated native.c from test/fixtures/native-field-hint.ben
 * and the generated ids.h (NXID_<fn> -> manifest id), under every matrix case
 * of test/suite-native-diff.sh (quantum budgets 1/2 with interrupt PC traces,
 * portable dispatch, no interpreter interrupt, default, default-off and
 * ASan+UBSan). Every run compares the native result, error text and parked
 * PC trace with the VM oracle (native-diff-harness.h).
 *
 * Field reads cover: own-bucket hit at the home bucket, a key displaced from
 * its home bucket (twice in a row, so the per-site hint is reused), a miss,
 * a nil-deleted key (tombstone), a prototype hit, an own key shadowing the
 * prototype, a struct record, an empty table, a large rehashed
 * table followed by a small one at the same site (the stale hint must be
 * bounds-checked), and a wrong-type receiver (array) that must raise the
 * VM's error. A mutating callback between reads deletes, re-adds, rehashes
 * and re-parents the table. The run-time kill switch (bender_native_s3lite)
 * is exercised both ways. */
#include "state.h"
#include "fiber.h"
/* Count the generated code's slow-path reads (the emitter's test seam). */
static uint64_t slow_reads;
static Bender counting_field_slow(BenderTable *t, Bender key, uint32_t *hint) {
    slow_reads++;
    return bender_native_table_field_slow(t, key, hint);
}
#define NX_FIELD_SLOW counting_field_slow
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

static uint64_t exits(int op) { return bender_native_exit_stat(op); }

static BenderTable *rooted_table(int32_t cap) {
    BenderTable *t = bender_table(cap);
    bender_gcroot(bender_wrap_table(t));
    return t;
}

static int32_t home_of(BenderTable *t, Bender kw) {
    return (int32_t)((uint32_t)bender_string_hash(bender_unwrap_keyword(kw)) & (uint32_t)(t->capacity - 1));
}

static int32_t slot_of(BenderTable *t, Bender kw) {
    BenderKV *b = bender_table_find(t, kw);
    assert(b && bender_checktype(b->key, BENDER_KEYWORD));
    return (int32_t)(b - t->data);
}

/* A capacity-8 table whose :a is NOT in its home bucket: a colliding keyword
 * is inserted first. */
static BenderTable *displaced_table_n(int32_t want, Bender ka, Bender kb, int a, int b);
static BenderTable *displaced_table(Bender ka, Bender kb, int a, int b) {
    BenderTable *t = displaced_table_n(4, ka, kb, a, b);
    assert(t->capacity == 8);
    return t;
}
static BenderTable *displaced_table_n(int32_t want, Bender ka, Bender kb, int a, int b) {
    BenderTable *t = rooted_table(want);
    char name[32];
    Bender clash = bender_wrap_nil();
    for (int i = 0; i < 10000; i++) {
        snprintf(name, sizeof name, "clash%d", i);
        Bender k = bender_ckeywordv(name);
        if (home_of(t, k) == home_of(t, ka)) { clash = k; break; }
    }
    assert(!bender_checktype(clash, BENDER_NIL));
    bender_table_put(t, clash, bender_wrap_integer(0));
    bender_table_put(t, ka, bender_wrap_integer(a));
    bender_table_put(t, kb, bender_wrap_integer(b));
    assert(slot_of(t, ka) != home_of(t, ka) && "fixture key is not displaced");
    return t;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    nxh_init(argv[1]);
    BenderFunction *field_sum = nxh_lookup("field-sum");
    BenderFunction *mutate_read = nxh_lookup("mutate-read");
    BenderFunction *eq_count = nxh_lookup("eq-count");
    BenderFunction *mutate = nxh_lookup("mutate");
    Target tf = { field_sum, &NX_CODE(field_sum), &NX_ENTRIES(field_sum) };
    Target tm = { mutate_read, &NX_CODE(mutate_read), &NX_ENTRIES(mutate_read) };
    Target te = { eq_count, &NX_CODE(eq_count), &NX_ENTRIES(eq_count) };

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(field_sum, tf.code));
    assert(!field_sum->def->native_code);
    puts("default-off: field-hint registration refused");
    bender_deinit();
    return 0;
#endif

    Bender ka = bender_ckeywordv("a"), kb = bender_ckeywordv("b");
    NxhRun vm, nat;

    /* ---- record list for field-sum ---- */
    BenderArray *rs = bender_array(16);
    bender_gcroot(bender_wrap_array(rs));
    BenderTable *plain = rooted_table(2);
    bender_table_put(plain, ka, bender_wrap_integer(1));
    bender_table_put(plain, kb, bender_wrap_integer(2));
    BenderTable *nob = rooted_table(2);
    bender_table_put(nob, ka, bender_wrap_integer(3));
    BenderTable *tomb = rooted_table(2);
    bender_table_put(tomb, ka, bender_wrap_integer(4));
    bender_table_put(tomb, kb, bender_wrap_integer(5));
    bender_table_put(tomb, ka, bender_wrap_nil()); /* delete: tombstone */
    BenderTable *proto = rooted_table(2);
    bender_table_put(proto, kb, bender_wrap_integer(6));
    bender_table_put(proto, ka, bender_wrap_integer(60));
    BenderTable *child = rooted_table(2);
    child->proto = proto;
    bender_table_put(child, ka, bender_wrap_integer(7)); /* own :a shadows */
    BenderTable *big = rooted_table(2);
    for (int i = 0; i < 40; i++) {
        char name[16];
        snprintf(name, sizeof name, "f%d", i);
        bender_table_put(big, bender_ckeywordv(name), bender_wrap_integer(i));
    }
    bender_table_put(big, ka, bender_wrap_integer(8));
    bender_table_put(big, kb, bender_wrap_integer(9));
    assert(big->capacity >= 64);
    BenderTable *d1 = displaced_table(ka, kb, 10, 11);
    BenderTable *d2 = displaced_table(ka, kb, 12, 13);
    BenderTable *empty = rooted_table(0);
    assert(empty->count == 0); /* smallest table: capacity 1, no keys */
    BenderTable *falsy = rooted_table(2);
    bender_table_put(falsy, ka, bender_wrap_false());
    BenderKV *sb = bender_struct_begin(2);
    bender_struct_put(sb, ka, bender_wrap_integer(14));
    bender_struct_put(sb, kb, bender_wrap_integer(15));
    Bender st = bender_wrap_struct(bender_struct_end(sb));
    bender_gcroot(st);
    Bender recs[] = {
        bender_wrap_table(plain), bender_wrap_table(nob), bender_wrap_table(tomb),
        bender_wrap_table(child), bender_wrap_table(big), bender_wrap_table(plain),
        bender_wrap_table(d1), bender_wrap_table(d2), bender_wrap_table(empty),
        bender_wrap_table(falsy), st, bender_wrap_table(big), bender_wrap_table(nob)
    };
    for (size_t i = 0; i < sizeof recs / sizeof recs[0]; i++) bender_array_push(rs, recs[i]);

    Bender fargs[1] = { bender_wrap_array(rs) };
    uint64_t c0 = exits(JOP_CALL);
    /* AI-authored (bytecode increment 2): the generation-2 codegen compiles
     * (r :a) to callk, so its exits are counted too. */
    uint64_t ck0 = exits(JOP_CALL_K);
    run_both(&tf, 1, fargs, &vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_OK);
    /* The VM run is the oracle; nxh_run_fn's VM half never exits. */
    assert(exits(JOP_CALL) == c0 && "keyword field read left the executor");
    assert(exits(JOP_CALL_K) == ck0 && "keyword field read (callk) left the executor");
    puts("field reads native: hit/displaced/miss/tombstone/proto/shadow/struct/empty/rehash match VM, 0 call exits");

    /* Inline-path coverage. Home-bucket records never reach the slow path;
     * displaced records reuse the per-site hint, so within one executor
     * entry only the first displaced read per site is slow. Counted with a
     * budget large enough that one entry covers the whole loop. */
    assert(slot_of(plain, ka) == home_of(plain, ka) && slot_of(plain, kb) == home_of(plain, kb));
    BenderArray *homes = bender_array(64), *disp = bender_array(64);
    bender_gcroot(bender_wrap_array(homes));
    bender_gcroot(bender_wrap_array(disp));
    for (int i = 0; i < 32; i++) {
        bender_array_push(homes, bender_wrap_table(plain));
        bender_array_push(disp, bender_wrap_table(i & 1 ? d2 : d1));
    }
    Bender hargs[1] = { bender_wrap_array(homes) }, dargs[1] = { bender_wrap_array(disp) };
    uint64_t s0 = slow_reads;
    run_both(&tf, 1, hargs, &vm, &nat);
    assert(slow_reads == s0 && "home-bucket reads took the slow path");
    s0 = slow_reads;
    uint64_t en0 = *tf.entries;
    run_both(&tf, 1, dargs, &vm, &nat);
    uint64_t dslow = slow_reads - s0, dent = *tf.entries - en0;
    assert(dslow > 0 && "displaced reads never reached the slow path");
    assert(dslow <= 2 * dent && "per-site hint was not reused within an entry");
    if (TEST_BUDGET >= 200) assert(dslow < 64 && "displaced reads were all slow");
    printf("field-read paths: 0 slow reads for 64 home-bucket reads; %llu slow of 64 displaced reads over %llu entries\n",
           (unsigned long long)dslow, (unsigned long long)dent);

    /* Stale hint out of range within ONE entry: a large table whose :a is
     * displaced to a high bucket sets the site hint, then a small table
     * whose :a is also displaced must bounds-check that hint (ASan run). */
    {
        BenderTable *bigd = displaced_table_n(100, ka, kb, 20, 21);
        assert(bigd->capacity >= 128);
        int32_t hi = slot_of(bigd, ka);
        BenderTable *smalld = displaced_table(ka, kb, 22, 23);
        if (hi < smalld->capacity) printf("note: big displaced slot %d within small capacity\n", hi);
        BenderArray *st2 = bender_array(4);
        bender_gcroot(bender_wrap_array(st2));
        bender_array_push(st2, bender_wrap_table(bigd));
        bender_array_push(st2, bender_wrap_table(smalld));
        bender_array_push(st2, bender_wrap_table(bigd));
        Bender sargs[1] = { bender_wrap_array(st2) };
        uint64_t s1 = slow_reads;
        run_both(&tf, 1, sargs, &vm, &nat);
        assert(vm.signal == BENDER_SIGNAL_OK);
        printf("stale out-of-range hint within one entry: matches VM (slow reads=%llu, big slot=%d)\n",
               (unsigned long long)(slow_reads - s1), hi);
    }

    /* No capacity-0 case: bender_table(n) for n >= 0 always allocates at
     * least one bucket, and the VM's own lookup (bender_table_find) indexes
     * data[hash & (capacity - 1)] unconditionally, so a capacity-0 table is
     * not a state the runtime supports. The inline read still tests
     * capacity before indexing. */

    /* Run-time kill switch off: same results via the container-call path. */
    bender_native_s3lite = 0;
    s0 = slow_reads;
    run_both(&tf, 1, fargs, &vm, &nat);
    assert(slow_reads == s0 && "switched-off field read used the inline path");
    assert(vm.signal == BENDER_SIGNAL_OK);
    bender_native_s3lite = 3;
    puts("run-time switch off: field reads match VM through the container path");

    /* Wrong receiver type: an array called with a keyword raises in the VM. */
    BenderArray *bad = bender_array(2);
    bender_gcroot(bender_wrap_array(bad));
    bender_array_push(bad, bender_wrap_table(plain));
    BenderArray *notrec = bender_array(1);
    bender_array_push(notrec, bender_wrap_integer(1));
    bender_array_push(bad, bender_wrap_array(notrec));
    Bender bargs[1] = { bender_wrap_array(bad) };
    run_both(&tf, 1, bargs, &vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_ERROR);
    puts("array receiver with a keyword raises the VM's error natively too");

    /* ---- reads separated by a mutating Bender call ---- */
    BenderTable *mt = rooted_table(2);
    bender_table_put(mt, ka, bender_wrap_integer(1));
    Bender margs[3] = { bender_wrap_table(mt), bender_wrap_function(mutate), bender_wrap_integer(24) };
    BenderTable *mt2 = rooted_table(2);
    bender_table_put(mt2, ka, bender_wrap_integer(1));
    /* The mutation changes the table, so the VM oracle and the native run
     * each get a fresh, identical table. */
    margs[0] = bender_wrap_table(mt);
    nxh_run_fn(tm.fn, 0, tm.code, TEST_BUDGET, 3, margs, &vm);
    margs[0] = bender_wrap_table(mt2);
    uint64_t me0 = *tm.entries;
    nxh_run_fn(tm.fn, 1, tm.code, TEST_BUDGET, 3, margs, &nat);
    assert(*tm.entries > me0);
    nxh_same(&vm, &nat);
    assert(mt->count == mt2->count && mt->capacity == mt2->capacity);
    puts("delete / re-add / rehash / prototype between reads match VM");

    /* ---- native identity / mixed-type `=` ---- */
    BenderTable *t1 = rooted_table(1), *t2 = rooted_table(1);
    BenderArray *a1 = bender_array(1), *a2 = bender_array(1);
    bender_gcroot(bender_wrap_array(a1));
    bender_gcroot(bender_wrap_array(a2));
    BenderBuffer *b1 = bender_buffer(1), *b2 = bender_buffer(1);
    bender_gcroot(bender_wrap_buffer(b1));
    bender_gcroot(bender_wrap_buffer(b2));
    static int ptr_a, ptr_b;
    BenderFiber *fb1 = bender_fiber(mutate, 64, 2, (Bender[]){ bender_wrap_nil(), bender_wrap_nil() });
    BenderFiber *fb2 = bender_fiber(mutate, 64, 2, (Bender[]){ bender_wrap_nil(), bender_wrap_nil() });
    assert(fb1 && fb2);
    bender_gcroot(bender_wrap_fiber(fb1));
    bender_gcroot(bender_wrap_fiber(fb2));
    Bender xs_v[] = {
        bender_wrap_nil(), bender_wrap_table(t1), bender_wrap_table(t1), bender_wrap_table(t1),
        bender_wrap_array(a1), bender_wrap_array(a1), bender_wrap_buffer(b1), bender_wrap_buffer(b1),
        bender_wrap_integer(1), bender_cstringv("x"), bender_ckeywordv("k"), bender_wrap_true(),
        bender_wrap_pointer(&ptr_a), bender_wrap_pointer(&ptr_a), bender_wrap_table(t1),
        bender_wrap_array(a1),
        bender_wrap_fiber(fb1), bender_wrap_fiber(fb1), bender_wrap_function(field_sum),
        bender_wrap_function(field_sum), bender_wrap_fiber(fb1)
    };
    Bender ys_v[] = {
        bender_wrap_table(t1), bender_wrap_nil(), bender_wrap_table(t1), bender_wrap_table(t2),
        bender_wrap_array(a1), bender_wrap_array(a2), bender_wrap_buffer(b1), bender_wrap_buffer(b2),
        bender_cstringv("1"), bender_cstringv("x"), bender_ckeywordv("k"), bender_wrap_nil(),
        bender_wrap_pointer(&ptr_a), bender_wrap_pointer(&ptr_b), bender_wrap_array(a1),
        bender_wrap_table(t1),
        bender_wrap_fiber(fb1), bender_wrap_fiber(fb2), bender_wrap_function(field_sum),
        bender_wrap_function(mutate), bender_wrap_function(field_sum)
    };
    size_t npairs = sizeof xs_v / sizeof xs_v[0];
    BenderArray *xs = bender_array((int32_t)npairs), *ys = bender_array((int32_t)npairs);
    bender_gcroot(bender_wrap_array(xs));
    bender_gcroot(bender_wrap_array(ys));
    for (size_t i = 0; i < npairs; i++) {
        bender_array_push(xs, xs_v[i]);
        bender_array_push(ys, ys_v[i]);
    }
    Bender eargs[2] = { bender_wrap_array(xs), bender_wrap_array(ys) };
    uint64_t q0 = exits(JOP_EQUALS) + exits(JOP_NOT_EQUALS);
    run_both(&te, 2, eargs, &vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_OK);
    /* Every pair here is native, fibers and functions included (function
     * pairs were already handled by the pre-S3-lite same-type path). */
    printf("identity and mixed-type = (incl. fiber/function pairs): match VM, equality exits=%llu\n",
           (unsigned long long)(exits(JOP_EQUALS) + exits(JOP_NOT_EQUALS) - q0));
    assert(exits(JOP_EQUALS) + exits(JOP_NOT_EQUALS) == q0 &&
           "identity / mixed-type = left the executor");

    /* Same-type tuples and structs still compare by content in the VM. */
    Bender *tu1 = bender_tuple_begin(2), *tu2 = bender_tuple_begin(2);
    tu1[0] = tu2[0] = bender_wrap_integer(1);
    tu1[1] = tu2[1] = bender_wrap_integer(2);
    Bender tup1 = bender_wrap_tuple(bender_tuple_end(tu1)), tup2 = bender_wrap_tuple(bender_tuple_end(tu2));
    bender_gcroot(tup1);
    bender_gcroot(tup2);
    BenderArray *cx = bender_array(2), *cy = bender_array(2);
    bender_gcroot(bender_wrap_array(cx));
    bender_gcroot(bender_wrap_array(cy));
    bender_array_push(cx, tup1); bender_array_push(cy, tup2);
    bender_array_push(cx, st); bender_array_push(cy, st);
    Bender cargs[2] = { bender_wrap_array(cx), bender_wrap_array(cy) };
    q0 = exits(JOP_EQUALS) + exits(JOP_NOT_EQUALS);
    run_both(&te, 2, cargs, &vm, &nat);
    assert(vm.signal == BENDER_SIGNAL_OK);
    assert(exits(JOP_EQUALS) + exits(JOP_NOT_EQUALS) > q0 && "content equality must stay in the VM");
    puts("tuple / struct = still exit to the VM with identical results");

    /* Run-time switch: bit 2 off sends mixed-type = back to the VM. */
    bender_native_s3lite = 1;
    q0 = exits(JOP_EQUALS) + exits(JOP_NOT_EQUALS);
    run_both(&te, 2, eargs, &vm, &nat);
    assert(exits(JOP_EQUALS) + exits(JOP_NOT_EQUALS) > q0 && "run-time switch did not disable native =");
    bender_native_s3lite = 3;
    puts("run-time switch off: mixed-type = exits to the VM with identical results");

    bender_collect();
    run_both(&tf, 1, fargs, &vm, &nat);
    puts("field reads stable across a collection");
    bender_deinit();
    return 0;
}
