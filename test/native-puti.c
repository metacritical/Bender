/* AI-authored native-vs-VM differential for the executor `puti`
 * (JOP_PUT_INDEX: put with an unsigned 8-bit constant index).
 *
 * Built against generated native.c from test/fixtures/native-puti.ben and
 * the generated ids.h. Each case runs one fixture function on two fresh,
 * identical containers: once with the descriptor cleared (the VM is the
 * oracle), once natively. It compares the return value or error text, the
 * interrupt PC trace, and the final container contents, and asserts via
 * bender_native_exit_stat(JOP_PUT_INDEX) whether the native run stayed in the
 * executor (in-bounds array/buffer, existing table key) or left it before any
 * mutation (growth, zero-fill, table insertion/removal, abstract setter,
 * invalid value, non-container receiver), so the VM performs those once. */
#include <math.h>
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-diff-harness.h"

typedef struct { const char *name; BenderFunction *fn; const BenderNativeCode *code; uint64_t *entries; } Target;
typedef Bender (*Maker)(void);
enum { EXITS_NONE = 0, EXITS_SOME = 1 };

/* Abstract container with a setter: counts and records writes. */
static int ab_puts;
static int64_t ab_last_key = -1;
static Bender ab_last_val;
static void ab_put(void *p, Bender key, Bender value) {
    (void)p;
    ab_puts++;
    ab_last_key = bender_checkint(key) ? bender_unwrap_integer(key) : -2;
    ab_last_val = value;
}
static const BenderAbstractType AB_SETTER = { .name = "puti/setter", .put = ab_put };
static const BenderAbstractType AB_NOSET = { .name = "puti/nosetter" };
/* Young object whose gc hook proves it was reclaimed. */
static int tracked_freed;
static int tracked_gc(void *p, size_t len) { (void)p; (void)len; tracked_freed++; return 0; }
static const BenderAbstractType AB_TRACK = { .name = "puti/tracked", .gc = tracked_gc };
static Bender puti_identity_cfun(int32_t argc, Bender *argv) {
    return argc ? argv[0] : bender_wrap_nil();
}

static Bender mk_arr8(void) {
    BenderArray *a = bender_array(8);
    for (int i = 0; i < 8; i++) bender_array_push(a, bender_wrap_integer(100 + i));
    return bender_wrap_array(a);
}
static Bender mk_arr2(void) {
    BenderArray *a = bender_array(2);
    for (int i = 0; i < 2; i++) bender_array_push(a, bender_wrap_integer(100 + i));
    return bender_wrap_array(a);
}
static Bender mk_arr256(void) {
    BenderArray *a = bender_array(256);
    for (int i = 0; i < 256; i++) bender_array_push(a, bender_wrap_integer(i));
    return bender_wrap_array(a);
}
static Bender mk_arr255(void) { /* index 255 is one past the end */
    BenderArray *a = bender_array(255);
    for (int i = 0; i < 255; i++) bender_array_push(a, bender_wrap_integer(i));
    return bender_wrap_array(a);
}
static Bender mk_buf8(void) {
    BenderBuffer *b = bender_buffer(8);
    for (int i = 0; i < 8; i++) bender_buffer_push_u8(b, (uint8_t)(10 + i));
    return bender_wrap_buffer(b);
}
static Bender mk_buf2(void) {
    BenderBuffer *b = bender_buffer(2);
    for (int i = 0; i < 2; i++) bender_buffer_push_u8(b, (uint8_t)(10 + i));
    return bender_wrap_buffer(b);
}
static Bender mk_tab_present(void) { /* integer keys 3 and 0 already exist */
    BenderTable *t = bender_table(4);
    bender_table_put(t, bender_wrap_integer(3), bender_wrap_integer(33));
    bender_table_put(t, bender_wrap_integer(0), bender_wrap_integer(11));
    bender_table_put(t, bender_ckeywordv("other"), bender_wrap_integer(5));
    return bender_wrap_table(t);
}
static Bender mk_tab_absent(void) { /* insertion must go through the VM */
    BenderTable *t = bender_table(4);
    bender_table_put(t, bender_ckeywordv("other"), bender_wrap_integer(5));
    return bender_wrap_table(t);
}
static Bender mk_tab_proto(void) { /* key only in the prototype: put inserts locally */
    BenderTable *p = bender_table(2);
    bender_table_put(p, bender_wrap_integer(3), bender_wrap_integer(77));
    BenderTable *t = bender_table(2);
    t->proto = p;
    return bender_wrap_table(t);
}
static Bender mk_abs_setter(void) { return bender_wrap_abstract(bender_abstract(&AB_SETTER, 8)); }
/* Error text formats the receiver's address, so the error cases must hand
 * the VM and native runs the very same (rooted, immutable-by-use) object. */
static Bender shared_noset, shared_tuple;
static Bender mk_abs_noset(void) {
    if (!bender_checktype(shared_noset, BENDER_ABSTRACT)) {
        shared_noset = bender_wrap_abstract(bender_abstract(&AB_NOSET, 8));
        bender_gcroot(shared_noset);
    }
    return shared_noset;
}
static Bender mk_number(void) { return bender_wrap_integer(5); }
static Bender mk_tuple(void) {
    if (!bender_checktype(shared_tuple, BENDER_TUPLE)) {
        Bender *t = bender_tuple_begin(4);
        for (int i = 0; i < 4; i++) t[i] = bender_wrap_integer(i);
        shared_tuple = bender_wrap_tuple(bender_tuple_end(t));
        bender_gcroot(shared_tuple);
    }
    return shared_tuple;
}

/* Container contents equivalence (values are numbers or fresh heap markers). */
static int same_value(Bender x, Bender y) {
    if (bender_equals(x, y)) return 1;
    if (bender_checktype(x, BENDER_NUMBER) && bender_checktype(y, BENDER_NUMBER) &&
            isnan(bender_unwrap_number(x)) && isnan(bender_unwrap_number(y))) return 1;
    if (bender_type(x) != bender_type(y)) return 0;
    if (bender_checktype(x, BENDER_ARRAY)) {
        BenderArray *p = bender_unwrap_array(x), *q = bender_unwrap_array(y);
        if (p->count != q->count) return 0;
        for (int32_t i = 0; i < p->count; i++)
            if (!same_value(p->data[i], q->data[i])) return 0;
        return 1;
    }
    return 0;
}
static int same_container(Bender x, Bender y) {
    if (bender_type(x) != bender_type(y)) return 0;
    switch (bender_type(x)) {
        case BENDER_ARRAY:
            return same_value(x, y);
        case BENDER_BUFFER: {
            BenderBuffer *p = bender_unwrap_buffer(x), *q = bender_unwrap_buffer(y);
            return p->count == q->count && !memcmp(p->data, q->data, (size_t)p->count);
        }
        case BENDER_TABLE: {
            BenderTable *p = bender_unwrap_table(x), *q = bender_unwrap_table(y);
            if (p->count != q->count) return 0;
            for (int32_t i = 0; i < p->capacity; i++) {
                BenderKV *kv = p->data + i;
                if (bender_checktype(kv->key, BENDER_NIL)) continue;
                if (!same_value(kv->value, bender_table_rawget(q, kv->key))) return 0;
            }
            return 1;
        }
        case BENDER_ABSTRACT:
            return 1; /* no readable state: compared through the setter hook */
        default:
            return bender_equals(x, y);
    }
}

/* One differential case. `expect_exit` is the required presence of
 * JOP_PUT_INDEX region exits in the native run; `expect_error` requires both
 * runs to end in the same panic. */
static void diff(const Target *t, const char *label, Maker mk, Bender v, int n,
                 int expect_exit, int expect_error) {
    Bender c1 = mk(), c2 = mk();
    bender_gcroot(c1); bender_gcroot(c2); bender_gcroot(v);
    Bender a1[3] = { c1, v, bender_wrap_integer(n) };
    Bender a2[3] = { c2, v, bender_wrap_integer(n) };
    NxhRun vm, nat;
    int p0 = ab_puts;
    uint64_t bar0 = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS);
    nxh_run_fn(t->fn, 0, t->code, TEST_BUDGET, 3, a1, &vm);
    uint64_t vm_barriers = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS) - bar0;
    int vm_puts = ab_puts - p0;
    Bender vm_last = ab_last_val; int64_t vm_key = ab_last_key;
    p0 = ab_puts;
    ab_last_key = -1; ab_last_val = bender_wrap_nil();
    uint64_t x0 = bender_native_exit_stat(JOP_PUT_INDEX), e0 = *t->entries;
    bar0 = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS);
    nxh_run_fn(t->fn, 1, t->code, TEST_BUDGET, 3, a2, &nat);
    uint64_t nat_barriers = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS) - bar0;
    uint64_t exits = bender_native_exit_stat(JOP_PUT_INDEX) - x0;
    nxh_same(&vm, &nat);
    assert(*t->entries > e0 && "native descriptor never entered");
    /* Generic and native stores must take the same barrier path. Proven
     * immediate in-range array overwrites can take the experimental fast path;
     * heap values still call the full barrier exactly once. */
    assert(nat_barriers == vm_barriers && "native puti store disagrees with VM barrier policy");
    if (bender_checktype(v, BENDER_NIL) || bender_checktype(v, BENDER_BOOLEAN) ||
            bender_checktype(v, BENDER_NUMBER) || bender_checktype(v, BENDER_CFUNCTION) ||
            bender_checktype(v, BENDER_POINTER)) {
        /* Only array paths elide; buffer/table/abstract paths are outside
         * this narrow optimization and may retain their own policies. */
        if (expect_exit == EXITS_NONE && bender_checktype(c1, BENDER_ARRAY))
#if defined(BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE) && BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
            assert(nat_barriers == (uint64_t)n * (!strcmp(t->name, "put-fill") ? 2 : 1) &&
                   "full-barrier arm must preserve every array barrier call");
#else
            assert(nat_barriers == 0 && "immediate array overwrite called the GC barrier");
#endif
    }
    /* AI-authored growth control: the first out-of-range write must call
     * the full barrier even when its value is immediate. Later overwrites
     * follow the selected policy. */
    if (!strcmp(label, "array-growth") || !strcmp(label, "array-255-growth")) {
#if defined(BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE) && BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE
        uint64_t expected = (uint64_t)n * (!strcmp(t->name, "put-fill") ? 2 : 1);
#else
        uint64_t expected = 1;
#endif
        assert(nat_barriers == expected && "array growth must invoke the full barrier");
    }
    assert((vm.signal == BENDER_SIGNAL_ERROR) == (expect_error != 0));
    if (vm.signal == BENDER_SIGNAL_OK) assert(same_container(c1, c2));
    /* Abstract setter: identical call count, key and value (exactly once). */
    assert(ab_puts - p0 == vm_puts);
    if (vm_puts) { assert(ab_last_key == vm_key); assert(same_value(ab_last_val, vm_last)); }
    if (expect_exit == EXITS_NONE) assert(exits == 0 && "in-range puti left the executor");
    else assert(exits > 0 && "puti guard did not exit to the VM");
    printf("puti %s/%s: matches VM (exits=%llu interrupts=%d)\n", t->name, label,
           (unsigned long long)exits, vm.interrupts);
    bender_gcunroot(c1); bender_gcunroot(c2); bender_gcunroot(v);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    bender_native_work_counters(1); /* AI-authored: the work counters are opt-in since P3h */
    nxh_init(argv[1]);
    BenderFunction *fill = nxh_lookup("put-fill");
    BenderFunction *high = nxh_lookup("put-high");
    BenderFunction *val = nxh_lookup("put-val");
    Target tf = { "put-fill", fill, &NX_CODE(put_fill), &NX_ENTRIES(put_fill) };
    Target th = { "put-high", high, &NX_CODE(put_high), &NX_ENTRIES(put_high) };
    Target tv = { "put-val", val, &NX_CODE(put_val), &NX_ENTRIES(put_val) };

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(fill, tf.code));
    assert(!fill->def->native_code);
    puts("default-off: puti registration refused");
    bender_deinit();
    return 0;
#endif

    Bender nil = bender_wrap_nil();
    int n = 4 * TEST_BUDGET; /* several quanta so interrupts park on the edge */

    /* In bounds: stays in the executor. */
    diff(&tf, "array-in-bounds", mk_arr8, nil, n, EXITS_NONE, 0);
    diff(&th, "array-255-in-bounds", mk_arr256, nil, n, EXITS_NONE, 0);
    diff(&tf, "buffer-in-bounds", mk_buf8, nil, n, EXITS_NONE, 0);
    diff(&tf, "table-existing-keys", mk_tab_present, nil, n, EXITS_NONE, 0);
    diff(&tv, "array-value", mk_arr8, bender_wrap_integer(9), n, EXITS_NONE, 0);
    diff(&tv, "array-nil", mk_arr8, bender_wrap_nil(), n, EXITS_NONE, 0);
    diff(&tv, "array-boolean", mk_arr8, bender_wrap_true(), n, EXITS_NONE, 0);
    diff(&tv, "array-nan", mk_arr8, bender_wrap_number(NAN), n, EXITS_NONE, 0);
    diff(&tv, "array-negative-zero", mk_arr8, bender_wrap_number(-0.0), n, EXITS_NONE, 0);
    diff(&tv, "array-cfunction", mk_arr8, bender_wrap_cfunction(puti_identity_cfun), n, EXITS_NONE, 0);
    diff(&tv, "array-pointer", mk_arr8, bender_wrap_pointer(&tracked_freed), n, EXITS_NONE, 0);
    diff(&tv, "buffer-int-value", mk_buf8, bender_wrap_integer(300), n, EXITS_NONE, 0); /* & 0xFF */
    diff(&tv, "table-existing-value", mk_tab_present, bender_wrap_integer(9), n, EXITS_NONE, 0);

    /* Growth / zero-fill / insertion / removal: exit before mutation. */
    diff(&tf, "array-growth", mk_arr2, nil, n, EXITS_SOME, 0);
    diff(&th, "array-255-growth", mk_arr255, nil, n, EXITS_SOME, 0);
    diff(&tf, "buffer-growth-zero-fill", mk_buf2, nil, n, EXITS_SOME, 0);
    diff(&tf, "table-insertion", mk_tab_absent, nil, n, EXITS_SOME, 0);
    diff(&tv, "table-proto-key-inserts-locally", mk_tab_proto, bender_wrap_integer(9), n, EXITS_SOME, 0);
    diff(&tv, "table-nil-value-removes", mk_tab_present, nil, n, EXITS_SOME, 0);

    /* Errors: raised once, by the VM, with identical text. */
    diff(&tv, "buffer-non-integer", mk_buf8, bender_wrap_number(1.5), n, EXITS_SOME, 1);
    diff(&tv, "number-receiver", mk_number, bender_wrap_integer(1), n, EXITS_SOME, 1);
    diff(&tv, "tuple-receiver", mk_tuple, bender_wrap_integer(1), n, EXITS_SOME, 1);
    diff(&tv, "abstract-without-setter", mk_abs_noset, bender_wrap_integer(1), n, EXITS_SOME, 1);

    /* Abstract setter: exactly n calls, never executed natively. */
    diff(&tv, "abstract-setter", mk_abs_setter, bender_wrap_integer(42), n, EXITS_SOME, 0);
    assert(ab_puts > 0);

    /* GC barrier accounting. diff() already requires identical
     * BENDER_NATIVE_STAT_BARRIER_CALLS in the VM and native runs; make the
     * array case explicit so it cannot degenerate to 0 == 0: n stores of a
     * heap value into an in-range array slot call bender_gc_barrier exactly
     * once each, natively. (The collector currently marks promoted pages
     * dirty at the young->old transition and clears the flag only at a
     * major that also resets ages, so a plain minor cannot distinguish a
     * missing barrier by object survival; the call count is the observable.)
     * The survival check afterwards is a smoke test, not a discriminator. */
    {
        Bender c = mk_arr8();
        bender_gcroot(c);
        for (int i = 0; i < 4; i++) bender_collect_minor();
        tracked_freed = 0;
        Bender young = bender_wrap_abstract(bender_abstract(&AB_TRACK, 8));
        Bender args[3] = { c, young, bender_wrap_integer(n) };
        NxhRun r;
        uint64_t bar0 = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS);
        uint64_t x0 = bender_native_exit_stat(JOP_PUT_INDEX);
        nxh_run_fn(val, 1, tv.code, TEST_BUDGET, 3, args, &r);
        assert(r.signal == BENDER_SIGNAL_OK);
        assert(bender_native_exit_stat(JOP_PUT_INDEX) == x0 && "barrier case must store natively");
        assert(bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS) - bar0 == (uint64_t)n &&
               "each native array puti must call bender_gc_barrier once");
        void *stored_ptr = bender_unwrap_abstract(bender_unwrap_array(c)->data[3]);
        young = bender_wrap_nil(); args[1] = young;
        bender_collect_minor();
        bender_collect_minor();
        bender_collect();
        assert(tracked_freed == 0);
        assert(bender_unwrap_abstract(bender_unwrap_array(c)->data[3]) == stored_ptr);
        bender_gcunroot(c);
        puts("puti heap-value array stores call the GC barrier once each; stored object survives collections");
    }

    bender_deinit();
    return 0;
}
