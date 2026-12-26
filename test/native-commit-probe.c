/* Runnable contract for the opt-in fast-PUT commit hook. This is deliberately
 * not a whole native-PC census: alias callbacks and continuation GC exits
 * remain unresolved and cannot authorize a numeric-opportunity stop gate. */
#include <bender.h>
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include "state.h"
#include "gc.h"
#include "native_leaf_call.h"

/* AI-authored: admission must not run a byte-view callback before a poll. */
extern Bender cfun_string_slice(int32_t, Bender *);
static unsigned view_calls;
static BenderByteView probe_bytes(void *p, size_t len) {
    (void)p;
    (void)len;
    ++view_calls;
    BenderByteView view = {0};
    return view;
}
static void check_slice_admission(void) {
    static const BenderAbstractType type = {.name = "probe/bytes", .bytes = probe_bytes};
    Bender slice = bender_wrap_cfunction(cfun_string_slice);
    Bender arg = bender_cstringv("abc");
    assert(bender_native_leaf_cfun(slice, 1, &arg) == cfun_string_slice);
    assert(!bender_native_leaf_cfun(slice, 0, NULL));
    arg = bender_wrap_abstract(bender_abstract(&type, 1));
    assert(!bender_native_leaf_cfun(slice, 1, &arg));
    assert(view_calls == 0);
}

static jmp_buf after_commit;
static unsigned unwind_count;
static void commit_then_unwind(void *opaque) {
    ++*(unsigned *)opaque;
    ++unwind_count;
    longjmp(after_commit, 1);
}
#include <stdio.h>

#ifndef BENDER_NATIVE_COMMIT_PROBE
#error Build this fixture with BENDER_NATIVE_COMMIT_PROBE=1
#endif

static void committed(void *opaque) {
    unsigned *count = opaque;
    ++*count;
}

/* AI-authored isolated subprocess: force the real strict-export barrier
 * rejection on a live marked value. Never inspect the rejected slot after
 * the panic, and terminate without running the collector or VM teardown. */
static BenderArray *panic_target;
static Bender panic_value;
static unsigned panic_commits;
static void panic_committed(void *opaque) {
    (void)opaque;
    assert(bender_equals(panic_target->data[0], panic_value));
    ++panic_commits;
}
static Bender invoke_panic_probe(int32_t argc, Bender *argv) {
    (void)argc; (void)argv;
    bender_native_array_put_fast_probe(bender_wrap_array(panic_target),
        bender_wrap_integer(0), panic_value, panic_committed, NULL);
    assert(0 && "strict heap barrier failed to reject export");
    return bender_wrap_nil();
}
static void strict_panic_child(void) {
    bender_native_work_counters(1); /* AI-authored: the work counters are opt-in since P3h */
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    panic_target = bender_array(1);
    bender_array_push(panic_target, bender_wrap_nil());
    bender_gcroot(bender_wrap_array(panic_target));
    BenderArray *isolated = bender_array(0);
    panic_value = bender_wrap_array(isolated);
    bender_gcroot(panic_value);
    isolated->gc.flags |= BENDER_MEM_ISOLATED;
    bender_vm.heap_strict_live = 1;
    bender_def(env, "invoke-panic-probe", bender_wrap_cfunction(invoke_panic_probe), NULL);
    uint64_t before = bender_vm.work_barrier_calls;
    Bender result = bender_wrap_nil();
    int signal = bender_dostring(env, "(invoke-panic-probe)", "probe", &result);
    assert(signal == BENDER_SIGNAL_ERROR);
    assert(panic_commits == 1);
    assert(bender_vm.work_barrier_calls == before + 1);
    assert(bender_checktype(result, BENDER_STRING));
    assert(strstr((const char *)bender_unwrap_string(result), "strict proc value escaping"));
    puts("heap-value commit precedes strict barrier panic: passed");
    fflush(stdout);
    _Exit(0);
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "strict-panic")) strict_panic_child();
    assert(argc == 1);
    unsigned count = 0;
    Bender key = bender_wrap_integer(0);
    Bender value = bender_wrap_integer(17);
    bender_native_work_counters(1); /* AI-authored: the work counters are opt-in since P3h */
    bender_init();

    check_slice_admission();
    BenderArray *array = bender_array(1);
    bender_array_push(array, bender_wrap_nil());
    Bender a = bender_wrap_array(array);
    assert(!bender_native_array_put_fast_probe(a, bender_wrap_integer(1), value, committed, &count));
    assert(count == 0);
    assert(bender_native_array_put_fast_probe(a, key, value, committed, &count));
    assert(count == 1 && bender_equals(array->data[0], value));

    BenderBuffer *buffer = bender_buffer(1);
    bender_buffer_push_u8(buffer, 0);
    Bender b = bender_wrap_buffer(buffer);
    assert(!bender_native_buffer_put_fast_probe(b, key, bender_wrap_nil(), committed, &count));
    assert(count == 1);
    assert(bender_native_buffer_put_fast_probe(b, key, value, committed, &count));
    assert(count == 2 && buffer->data[0] == 17);

    BenderTable *table = bender_table(0);
    Bender t = bender_wrap_table(table);
    Bender tk = bender_wrap_integer(2);
    assert(!bender_native_table_put_fast_probe(t, tk, value, committed, &count));
    assert(count == 2);
    /* AI-authored: the general 'put helper cannot insert without capacity, so
     * capacity 0 falls back cleanly before inserting via bender_table_put. */
    assert(!bender_native_table_put_fast_any_probe(t, tk, value, committed, &count));
    assert(count == 2);
    bender_table_put(table, tk, bender_wrap_integer(1));
    assert(bender_native_table_put_fast_probe(t, tk, value, committed, &count));
    assert(count == 3 && bender_equals(bender_table_get(table, tk), value));
    /* AI-authored: once capacity covers the load threshold, 'put inserts new
     * keys and removes existing keys (value == nil) natively with commit hooks
     * firing right after mutation. */
    BenderTable *pre = bender_table(8);
    Bender tp = bender_wrap_table(pre);
    Bender tk2 = bender_wrap_integer(5);
    assert(bender_native_table_put_fast_any_probe(tp, tk2, value, committed, &count));
    assert(count == 4 && pre->count == 1 && bender_equals(bender_table_get(pre, tk2), value));
    assert(bender_native_table_put_fast_any_probe(tp, tk2, bender_wrap_nil(), committed, &count));
    assert(count == 5 && pre->count == 0 && bender_checktype(bender_table_get(pre, tk2), BENDER_NIL));
    /* Successful no-op keys are still completed bytecode operations. */
    assert(bender_native_table_put_fast_probe(t, bender_wrap_nil(), value, committed, &count));
    assert(count == 6);
    /* Forced unwind from the commit hook demonstrates that the mutation
     * precedes a nonlocal exit (a barrier panic would run after the hook). */
    if (!setjmp(after_commit)) {
        bender_native_array_put_fast_probe(a, key, bender_wrap_integer(19),
                                    commit_then_unwind, &count);
        assert(0 && "commit hook did not unwind");
    }
    assert(unwind_count == 1 && count == 7);
    assert(bender_equals(array->data[0], bender_wrap_integer(19)));
    if (!setjmp(after_commit)) {
        bender_native_table_put_fast_probe(t, tk, bender_wrap_integer(23),
                                    commit_then_unwind, &count);
        assert(0 && "table commit hook did not unwind");
    }
    assert(unwind_count == 2 && count == 8);
    assert(bender_equals(bender_table_get(table, tk), bender_wrap_integer(23)));
    if (!setjmp(after_commit)) {
        bender_native_table_put_fast_any_probe(tp, bender_wrap_integer(9), bender_wrap_integer(29),
                                    commit_then_unwind, &count);
        assert(0 && "table any insert commit hook did not unwind");
    }
    assert(unwind_count == 3 && count == 9);
    assert(bender_equals(bender_table_get(pre, bender_wrap_integer(9)), bender_wrap_integer(29)));
    puts("native fast-PUT commit contract: passed");
    bender_deinit();
    return 0;
}
