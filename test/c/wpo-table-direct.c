/* Compare the unmodified generated CALL with fresh VM replay, checking the
 * speculative boundary before replay can hide a change.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <bender.h>
#include <bender-native-gc-gate.h>
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include "native_slice_hit.h"
#include <assert.h>
#include <fenv.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "native.c"

enum { ARG_COUNT = 3, READY_BUDGET = 2 };

typedef enum {
    COMMIT,
    POLL_REFUSAL,
    GC_REFUSAL,
    REPLACED_CALLEE,
    REPLACED_DESCRIPTOR,
    OUTSIDE_I32
} Path;

typedef struct {
    const char *name;
    int subtract;
    Path path;
    double old, delta, updated;
    int rounding;
} Case;

typedef struct {
    BenderFunction *caller;
    BenderFunction *leaf;
    const BenderNativeCode *code;
    unsigned long long *probe;
    int call_pc;
} Site;

static BenderFunction *register_function(Bender value, const BenderNativeCode *code) {
    assert(bender_checktype(value, BENDER_FUNCTION));
    BenderFunction *fun = bender_unwrap_function(value);
    assert(fun->def->arity == ARG_COUNT);
    assert(bender_native_register(fun, code));
    return fun;
}

static void use_thread_stack(BenderFiber *fiber) {
    void *base;
    size_t size;
#if defined(__APPLE__)
    size = pthread_get_stacksize_np(pthread_self());
    base = (char *)pthread_get_stackaddr_np(pthread_self()) - size;
#else
    pthread_attr_t attr;
    assert(!pthread_getattr_np(pthread_self(), &attr));
    assert(!pthread_attr_getstack(&attr, &base, &size));
    assert(!pthread_attr_destroy(&attr));
#endif
    fiber->native_stack_base = fiber->native_stack = base;
    fiber->native_stack_size = size;
}

static void check_table(const BenderTable *table, const BenderTable *original,
                        const BenderKV expected[], int index, Bender value) {
    assert(table->data == original->data && table->capacity == original->capacity);
    assert(table->count == original->count && table->deleted == original->deleted);
    assert(table->proto == original->proto);
    for (int i = 0; i < original->capacity; ++i) {
        assert(bender_u64(table->data[i].key) == bender_u64(expected[i].key));
        assert(bender_u64(table->data[i].value) == bender_u64(i == index ? value : expected[i].value));
    }
}

static Bender replay(BenderFiber *fiber, BenderFuncDef *caller, BenderFuncDef *live_leaf,
                     uint32_t *pc) {
    BenderFuncDef *defs[] = {caller, live_leaf};
    const BenderNativeCode *codes[2];
    uint32_t generations[2];
    for (int i = 0; i < 2; ++i) {
        codes[i] = defs[i]->native_code;
        generations[i] = defs[i]->native_attach_gen;
        defs[i]->native_code = NULL;
        defs[i]->native_attach_gen = bender_native_registry_generation();
    }
    bender_fiber_frame(fiber)->pc = pc;
    Bender out;
    assert(bender_continue(fiber, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    for (int i = 0; i < 2; ++i) {
        defs[i]->native_code = codes[i];
        defs[i]->native_attach_gen = generations[i];
    }
    return out;
}

static int run_case(const Site *site, const Site *other, const Case *test, int reference) {
    BenderFunction *live_fun = test->path == REPLACED_CALLEE ? other->leaf : site->leaf;
    BenderFuncDef *caller = site->caller->def;
    BenderFuncDef *leaf = live_fun->def;
    assert(caller->native_code == site->code && leaf->native_code);
    assert(site->call_pc >= 0 && site->call_pc == caller->bytecode_length - 2);
    const uint32_t call = caller->bytecode[site->call_pc];
    const unsigned dst = (call >> 8) & 0xff, target = (call >> 16) & 0xff;
    assert((call & 0xff) == JOP_CALL && dst < caller->slotcount && target < caller->slotcount);
    assert(caller->bytecode[site->call_pc + 1] == (JOP_RETURN | (dst << 8)));

    const Bender initial = bender_wrap_number(test->old);
    const Bender updated = bender_wrap_number(test->updated);
    const Bender stored = bender_cstringv("equal table key");
    BenderTable *table = bender_table(8);
    const Bender table_value = bender_wrap_table(table);
    bender_gcroot(table_value);
    bender_table_put(table, stored, initial);
    bender_table_put(table, bender_ckeywordv("untouched"), bender_cstringv("sentinel"));
    bender_collect();
    assert(table->gc.flags & BENDER_MEM_OLD);
    assert(!(table->gc.flags & BENDER_MEM_REMEMBERED));
    const Bender query = bender_cstringv("equal table key");
    bender_gcroot(query);
    assert(bender_u64(query) != bender_u64(stored) && bender_equals(query, stored));
    assert(bender_string_head(bender_unwrap_string(stored))->gc.flags & BENDER_MEM_OLD);
    assert(!(bender_string_head(bender_unwrap_string(query))->gc.flags & BENDER_MEM_OLD));
    const BenderTable original = *table;
    BenderKV buckets[original.capacity];
    memcpy(buckets, table->data, sizeof buckets);
    const BenderKV *bucket = bender_table_find(table, query);
    assert(bucket && bender_u64(bucket->key) == bender_u64(stored));
    const int index = (int)(bucket - table->data);

    const Bender args[ARG_COUNT] = {table_value, query, bender_wrap_number(test->delta)};
    BenderFiber *fiber = bender_fiber(site->caller, 64, ARG_COUNT, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    const int frame_index = fiber->frame, start = fiber->stackstart, capacity = fiber->capacity;
    Bender *const data = fiber->data;
    assert(start + ARG_COUNT < capacity);
    Bender *const slots = data + frame_index;
    for (int i = ARG_COUNT; i < caller->slotcount; ++i)
        slots[i] = bender_wrap_integer(-100 - i);
    slots[target] = bender_wrap_function(live_fun);
    memcpy(data + start, args, sizeof args);
    data[start + ARG_COUNT] = bender_wrap_integer(-213);
    fiber->stacktop = start + ARG_COUNT;
    frame->pc = caller->bytecode + site->call_pc;
    const BenderStackFrame original_frame = *frame;
    const int fiber_flags = fiber->flags;
    const int maxstack = fiber->maxstack;
    const int stack_length = start + ARG_COUNT + 1 - frame_index;
    Bender expected_stack[stack_length];
    memcpy(expected_stack, slots, sizeof expected_stack);

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    const int32_t quantum = bender_vm.quantum, remaining = bender_vm.quantum_remaining;
    const int budget = test->path == POLL_REFUSAL ? 1 : READY_BUDGET;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = budget;
    if (test->path == GC_REFUSAL)
        bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    const size_t pressure = bender_vm.next_collection;
    const size_t nursery = fiber->gc_nursery_bytes, young = bender_vm.gc_young_bytes;
    const uint64_t majors = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    const uint64_t minors = bender_native_stat(BENDER_NATIVE_STAT_GC_MINOR);
    const uint64_t barriers = bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS);
    assert(!!bender_native_gc_due() == (test->path == GC_REFUSAL));
    assert(!!bender_native_poll_room(1) == (test->path != POLL_REFUSAL));

    const BenderNativeCode *const attached = leaf->native_code;
    BenderNativeCode replacement = *attached;
    if (!reference && test->path == REPLACED_DESCRIPTOR) {
        /* Warm the original identity proof, then replace just the live
         * attachment. The replacement describes the same bytecode but
         * must not be accepted as the descriptor named by the generated CALL. */
        assert(bender_native_inline_ok(fiber, slots[target], attached, ARG_COUNT));
        assert(leaf->native_verified == attached && leaf->native_inline_epoch);
        leaf->native_code = &replacement;
    }
    const BenderNativeCode *const live_code = leaf->native_code;
    const unsigned long long commits = *site->probe, other_commits = *other->probe;
    const int committed = !reference && test->path == COMMIT;
    const int returns_table = !test->subtract && test->path != REPLACED_CALLEE;
    const Bender expected_result = returns_table ? table_value : updated;
    if (committed) expected_stack[dst] = expected_result;
    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetenv(FE_DFL_ENV));
    assert(!fesetround(test->rounding) && !feraiseexcept(FE_DIVBYZERO));
    uint32_t *pc = frame->pc;
    if (!reference)
        assert(site->code->execute(fiber, caller, &pc) == BENDER_NATIVE_VM);

    assert(*site->probe == commits + committed && *other->probe == other_commits);
    assert(pc == original_frame.pc + committed && frame->pc == original_frame.pc);
    assert(bender_vm.fiber == fiber && fiber->frame == frame_index && bender_fiber_frame(fiber) == frame);
    assert(frame->func == original_frame.func && frame->env == original_frame.env);
    assert(frame->prevframe == original_frame.prevframe && frame->flags == original_frame.flags);
    assert(fiber->data == data && fiber->capacity == capacity && fiber->maxstack == maxstack);
    assert(fiber->flags == fiber_flags && fiber->stackstart == start);
    assert(fiber->stacktop == start + (committed ? 0 : ARG_COUNT));
    assert(!memcmp(slots, expected_stack, sizeof expected_stack));
    assert(leaf->native_code == live_code);
    assert(bender_vm.quantum == 1 && bender_vm.quantum_remaining == budget - committed);
    assert(bender_vm.next_collection == pressure && bender_vm.gc_young_bytes == young);
    assert(fiber->gc_nursery_bytes == nursery);
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) == majors);
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MINOR) == minors);
    assert(fegetround() == test->rounding && fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    check_table(table, &original, buckets, index, committed ? updated : initial);
    /* The fresh query (not the stored, old key) must reach the key barrier.
     * The numeric value has no remembered-set effect, but its barrier still
     * counts. Both calls and the remembered bit are absent on refusal. */
    assert(table->gc.flags == (original.gc.flags | (committed ? BENDER_MEM_REMEMBERED : 0)));
    assert(bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS) == barriers + 2 * committed);

    /* Restore scheduler settings for VM replay, leaving a due collection
     * pending for the VM. Resume at CALL on refusal and at RETURN on commit. */
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    const Bender out = replay(fiber, caller, leaf, pc);
    const int replay_flags = fetestexcept(FE_ALL_EXCEPT);
    assert(fegetround() == test->rounding);
    assert(bender_u64(out) == bender_u64(expected_result));
    check_table(table, &original, buckets, index, updated);
    assert(bender_table_find(table, stored) == bucket);
    assert(*site->probe == commits + committed && *other->probe == other_commits);
    if (test->path == GC_REFUSAL)
        assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) > majors);
    leaf->native_code = attached;
    assert(!fesetenv(&saved));
    bender_gcunroot(root);
    bender_gcunroot(query);
    bender_gcunroot(table_value);
    return replay_flags;
}

/* The VM rejects an invalid start before reading the end index. A failed
 * speculative probe must leave the floating-point environment untouched.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void check_slice_refusals(BenderTable *env, BenderFunction *caller) {
    Bender slice;
    assert(bender_resolve(env, bender_csymbol("string/slice"), &slice));
    Bender table = bender_wrap_table(bender_table(8));
    Bender text = bender_cstringv("a");
    Bender args[] = {table, text, bender_wrap_integer(1)};
    BenderFiber *f = bender_fiber(caller, 64, ARG_COUNT, args);
    const double endpoints[][2] = {
        {2, 0.5}, {0.5, 1}, {0, 0.5}, {-0.0, 1.5}, {0, 2147483648.0}
    };
    assert(f && f->stackstart + 3 + BENDER_FRAME_SIZE <= f->capacity);
    f->stacktop = f->stackstart + 3;
    Bender *pending = f->data + f->stackstart;
    pending[0] = text;
    fenv_t saved;
    assert(!fegetenv(&saved));
    for (size_t i = 0; i < sizeof endpoints / sizeof *endpoints; ++i) {
        pending[1] = bender_wrap_number(endpoints[i][0]);
        pending[2] = bender_wrap_number(endpoints[i][1]);
        assert(!feclearexcept(FE_ALL_EXCEPT));
        assert(!feraiseexcept(FE_DIVBYZERO));
        assert(!bender_native_slice_hit(f, slice, table, bender_wrap_nil(), NULL, 0));
        assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    }
    assert(!fesetenv(&saved));
    puts("direct: refused slice indices preserve FP status");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    bender_native_work_counters(1);
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-table-direct", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    BenderTuple f = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(f) == 4);
    const Site sites[] = {
        {register_function(f[0], &ADD_CALLER), register_function(f[1], &ADD_LEAF),
         &ADD_CALLER, &ADD_PROBE, ADD_CALL_PC},
        {register_function(f[2], &SUB_CALLER), register_function(f[3], &SUB_LEAF),
         &SUB_CALLER, &SUB_PROBE, SUB_CALL_PC},
    };
    check_slice_refusals(env, sites[0].caller);
    const Case cases[] = {
        {"add both signed maxima", 0, COMMIT, INT32_MAX, INT32_MAX, 4294967294.0, FE_TONEAREST},
        {"add both signed minima", 0, COMMIT, INT32_MIN, INT32_MIN, -4294967296.0, FE_TONEAREST},
        {"subtract signed endpoints", 1, COMMIT, INT32_MIN, INT32_MAX, -4294967295.0, FE_TONEAREST},
        {"subtract reversed endpoints", 1, COMMIT, INT32_MAX, INT32_MIN, 4294967295.0, FE_TONEAREST},
        {"nearest add cancellation", 0, COMMIT, -7, 7, 0.0, FE_TONEAREST},
        {"downward add cancellation", 0, COMMIT, -7, 7, -0.0, FE_DOWNWARD},
        {"downward subtract cancellation", 1, COMMIT, 7, 7, -0.0, FE_DOWNWARD},
        {"stored value above signed max", 0, OUTSIDE_I32, 2147483648.0, 1, 2147483649.0, FE_TONEAREST},
        {"stored value below signed min", 0, OUTSIDE_I32, -2147483649.0, 1, -2147483648.0, FE_TONEAREST},
        {"delta above signed max", 1, OUTSIDE_I32, 1, 2147483648.0, -2147483647.0, FE_TONEAREST},
        {"delta below signed min", 1, OUTSIDE_I32, -1, -2147483649.0, 2147483648.0, FE_TONEAREST},
        {"negative-zero input", 1, OUTSIDE_I32, -0.0, 0.0, -0.0, FE_TONEAREST},
        {"one poll short", 0, POLL_REFUSAL, 10, 3, 13, FE_TONEAREST},
        {"major collection due", 0, GC_REFUSAL, 10, 3, 13, FE_TONEAREST},
        {"live callee replaced by subtract", 0, REPLACED_CALLEE, 20, 3, 17, FE_TONEAREST},
        {"live descriptor replaced after warming", 0, REPLACED_DESCRIPTOR, 20, 3, 23, FE_TONEAREST},
        {"original descriptor restored", 0, COMMIT, 20, 3, 23, FE_TONEAREST},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const Case *test = &cases[i];
        const Site *site = &sites[test->subtract], *other = &sites[!test->subtract];
        printf("direct: %s\n", test->name);
        fflush(stdout);
        const int reference = run_case(site, other, test, 1);
        assert(run_case(site, other, test, 0) == reference);
    }
    bender_gcunroot(functions);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    puts("direct: CALL recovery, probes, both table barriers and VM replay matched");
    return 0;
}
