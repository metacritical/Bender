/* AI-authored differential: inspect the original parked frame on the real
 * interpreter and generated descriptor, then collect and resume each. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include "native.c"

static BenderFunction *resolve(BenderTable *env, const char *name) {
    Bender value;
    assert(bender_resolve(env, bender_csymbol(name), &value) == BENDER_BINDING_DEF);
    assert(bender_checktype(value, BENDER_FUNCTION));
    return bender_unwrap_function(value);
}

static BenderFiber *spawn(BenderFunction *fn, const Bender *args) {
    BenderFiber *f = bender_fiber(fn, 1024, fn->def->arity, args);
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

static void expect_refusal(BenderFiber *f, BenderFuncDef *d) {
    uint32_t *pc = d->bytecode, *saved = bender_fiber_frame(f)->pc;
    Bender before[64];
    size_t bytes = sizeof(Bender) * d->slotcount;
    int32_t top = f->stacktop, remaining = bender_vm.quantum_remaining;
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    assert(d->slotcount <= 64);
    memcpy(before, f->data + f->frame, bytes);
    assert(LOOP_ARRAY_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == d->bytecode && bender_fiber_frame(f)->pc == saved);
    assert(top == f->stacktop && remaining == bender_vm.quantum_remaining);
    assert(!memcmp(before, f->data + f->frame, bytes));
    assert(allocations == bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS));
}

static void guards(BenderFunction *fn) {
    Bender args[] = {bender_wrap_integer(5), bender_wrap_integer(4)};
    BenderFiber *f = spawn(fn, args);
    bender_vm.fiber = f;
    Bender *slots = f->data + f->frame;
    Bender original = slots[1];
    slots[1] = bender_wrap_nil();
    expect_refusal(f, fn->def);
    slots[1] = original;

    size_t pressure = bender_vm.next_collection;
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    expect_refusal(f, fn->def);
    bender_vm.next_collection = pressure;

    int32_t capacity = f->capacity;
    f->capacity = f->stacktop;
    expect_refusal(f, fn->def);
    f->capacity = capacity;

    int native_gate = bender_vm.native_gate;
    assert(native_gate && !bender_native_force_deopt);
    bender_vm.native_gate = 0;
    expect_refusal(f, fn->def);
    bender_vm.native_gate = native_gate;

    bender_native_force_deopt = 1;
    expect_refusal(f, fn->def);
    bender_native_force_deopt = 0;

    assert(!bender_vm.native_traced && !bender_vm.native_code_mutated && !bender_vm.profile_table);
    bender_vm.native_traced = 1;
    expect_refusal(f, fn->def);
    bender_vm.native_traced = 0;
    bender_vm.native_code_mutated = 1;
    expect_refusal(f, fn->def);
    bender_vm.native_code_mutated = 0;
    bender_vm.profile_table = bender_table(0);
    expect_refusal(f, fn->def);
    bender_vm.profile_table = NULL;

    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void overflow(BenderFunction *fn) {
    Bender args[] = {bender_wrap_integer(2), bender_wrap_number(1e308)};
    BenderFiber *f = spawn(fn, args);
    bender_vm.fiber = f;
    BenderFuncDef *d = fn->def;
    const uint32_t *end = d->bytecode + d->bytecode_length;
    uint32_t *store = d->bytecode;
    while (store < end && (*store & 0xFF) != JOP_PUT_INDEX) ++store;
    assert(store < end && store > d->bytecode + 2);
    uint32_t *pc = d->bytecode;
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    assert(bender_vm.native_continuation);
    bender_vm.native_continuation = 0;
    assert(LOOP_ARRAY_DOUBLE_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(!bender_vm.native_calls_ok);
    bender_vm.native_continuation = 1;
    assert(pc == store && bender_fiber_frame(f)->pc == store - 2);
    Bender *slots = f->data + f->frame;
    Bender a = slots[(*store >> 8) & 0xFF], pending = slots[(*store >> 16) & 0xFF];
    assert(bender_checktype(a, BENDER_ARRAY) && bender_checktype(pending, BENDER_NUMBER));
    assert(bender_unwrap_number(bender_unwrap_array(a)->data[0]) == 1e308);
    assert(bender_unwrap_number(pending) == INFINITY);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations + 1);
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

/* The root returns through the original RET on success. A failed finite
 * index must instead expose the first unexecuted GET and restore its array. */
static void read_guard(BenderFunction *fn, double key, int valid) {
    Bender args[] = {bender_wrap_integer(3), bender_wrap_integer(10), bender_wrap_number(key)};
    BenderFiber *f = spawn(fn, args);
    BenderFuncDef *d = fn->def;
    uint32_t *pc = d->bytecode;
    uint32_t *first = pc;
    while (first < d->bytecode + d->bytecode_length && (*first & 255u) != JOP_GET) ++first;
    assert(first < d->bytecode + d->bytecode_length);
    bender_vm.fiber = f;
    bender_vm.quantum = 0;
    const uint64_t before = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    fenv_t saved;
    assert(!fegetenv(&saved) && !feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    assert(LOOP_ARRAY_VARIABLE_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    assert(!fesetenv(&saved));
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == before + !valid);
    if (valid) {
        assert((*pc & 255u) == JOP_RETURN);
        assert(bender_unwrap_number(f->data[f->frame + (*pc >> 8)]) == 13);
    } else {
        assert(pc == first);
        bender_collect();
        Bender *slots = f->data + f->frame;
        Bender receiver = slots[(*pc >> 16) & 255u];
        assert(bender_checktype(receiver, BENDER_ARRAY));
        BenderArray *a = bender_unwrap_array(receiver);
        assert(a->count == 1 && bender_unwrap_number(a->data[0]) == 10);
        assert(bender_u64(slots[*pc >> 24]) == bender_u64(args[2]));
    }
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void index_guard(BenderFunction *fn) {
    Bender args[] = {bender_wrap_integer(3), bender_wrap_integer(1),
                     bender_wrap_number(1.5), bender_wrap_integer(3)};
    BenderFiber *f = spawn(fn, args);
    BenderFuncDef *d = fn->def;
    uint32_t *store = NULL, *read = NULL, *last_commit = NULL;
    for (int i = 0; i < d->bytecode_length; ++i) {
        uint32_t *word = d->bytecode + i;
        unsigned op = *word & 255u;
        if (op == JOP_PUT && !store) store = word;
        if (op == JOP_IN && !read) read = word;
        /* The total read can be a GET with a loaded key or an immediate GET. */
        if (!store && (op == JOP_GET || op == JOP_GET_INDEX || op == JOP_PUT_INDEX))
            last_commit = word;
    }
    assert(store && read && last_commit && last_commit < store);
    bender_vm.fiber = f;
    bender_vm.quantum = 0;
    uint32_t *pc = d->bytecode;
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    fenv_t saved;
    assert(!fegetenv(&saved) && !feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    assert(nx_loop_array_index(bender_wrap_nil()) == -1);
#ifdef BENDER_NANBOX_64
    assert(nx_loop_array_index(bender_nanbox_from_bits(UINT64_C(0x7ff0000000000001))) == -1);
#endif
    /* First iteration succeeds; the fractional key in the second iteration
     * must exit before the PUT can convert it or change any field. */
    assert(LOOP_ARRAY_INDEX_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
    assert(!fesetenv(&saved));
    assert(pc == store);
    assert(bender_fiber_frame(f)->pc == last_commit);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations + 2);
    bender_collect();
    Bender *slots = f->data + f->frame;
    Bender receiver = slots[(*store >> 8) & 255u];
    assert(bender_checktype(receiver, BENDER_ARRAY));
    assert(bender_equals(receiver, slots[(*read >> 16) & 255u]));
    assert(bender_unwrap_number(slots[(*store >> 16) & 255u]) == 1.5);
    assert(bender_unwrap_number(slots[(*store >> 24) & 255u]) == 6);
    BenderArray *array = bender_unwrap_array(receiver);
    assert(array->count == 4 && bender_unwrap_number(array->data[0]) == 2);
    for (int i = 1; i < 4; ++i) assert(bender_unwrap_number(array->data[i]) == 1);
    int totals = 0;
    for (int i = 0; i < d->slotcount; ++i) {
        if (!bender_checktype(slots[i], BENDER_ARRAY)) continue;
        BenderArray *total = bender_unwrap_array(slots[i]);
        if (total == array) continue;
        assert(total->count == 1 && bender_unwrap_number(total->data[0]) == 5);
        ++totals;
    }
    assert(totals > 0);
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

#ifndef BENDER_NO_INTERPRETER_INTERRUPT
static void compare_pause(BenderFiber *vm, BenderFiber *native, int arrays) {
    BenderStackFrame *vf = bender_fiber_frame(vm);
    BenderStackFrame *nf = bender_fiber_frame(native);
    BenderArray *vm_arrays[5] = {NULL}, *native_arrays[5] = {NULL};
    int aliases = 0, distinct = 0;
    assert(vf->pc == nf->pc && vm->flags == native->flags);
    assert(vm->stacktop == native->stacktop && vm->stackstart == native->stackstart);
    for (int i = 0; i < vf->func->def->slotcount; ++i) {
        Bender a = vm->data[vm->frame + i];
        Bender b = native->data[native->frame + i];
        if (bender_checktype(a, BENDER_ARRAY)) {
            assert(bender_checktype(b, BENDER_ARRAY));
            BenderArray *va = bender_unwrap_array(a);
            BenderArray *na = bender_unwrap_array(b);
            /* These fixtures give each birth a different width. */
            int width = va->count;
            assert(width >= 1 && width <= 4 && na->count == width && va != na);
            if (!vm_arrays[width]) {
                vm_arrays[width] = va;
                native_arrays[width] = na;
                ++distinct;
            }
            assert(va == vm_arrays[width] && na == native_arrays[width]);
            for (int j = 0; j < width; ++j)
                assert(bender_equals(va->data[j], na->data[j]));
            ++aliases;
        } else {
            assert(bender_equals(a, b));
        }
    }
    assert(distinct == arrays && aliases > arrays);
}

static void interrupt(BenderFunction *fn, const Bender *args, const BenderNativeCode *code,
                      uint64_t arrays, int result) {
    BenderFiber *vm = spawn(fn, args), *native = spawn(fn, args);
    Bender a, b;
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = 2;
    assert(bender_continue(vm, bender_wrap_nil(), &a) == BENDER_SIGNAL_INTERRUPT);
    assert(bender_native_register(fn, code));
    bender_vm.quantum_inherit = 2;
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    assert(bender_continue(native, bender_wrap_nil(), &b) == BENDER_SIGNAL_INTERRUPT);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations + arrays);
    assert(bender_vm.quantum_remaining == 0 && bender_equals(a, b));
    compare_pause(vm, native, (int)arrays);

    /* Both arrays and all their aliases are ordinary roots at this point. */
    bender_collect();
    compare_pause(vm, native, (int)arrays);
    bender_vm.quantum = 0;
    assert(bender_continue(vm, bender_wrap_integer(999), &a) == BENDER_SIGNAL_OK);
    assert(bender_continue(native, bender_wrap_integer(999), &b) == BENDER_SIGNAL_OK);
    assert(bender_equals(a, b) && bender_unwrap_number(b) == result);
    bender_gcunroot(bender_wrap_fiber(vm));
    bender_gcunroot(bender_wrap_fiber(native));
}
#endif

#if !BENDER_NATIVE_TELEMETRY
static void expect_zero_counters(int32_t id) {
    Bender arg = bender_wrap_integer(id);
    BenderTuple counters = bender_unwrap_tuple(cfun_executor_stats(1, &arg));
    assert(bender_tuple_length(counters) == 6);
    for (int i = 0; i < 6; ++i)
        assert(bender_unwrap_number(counters[i]) == 0);
}
#endif

int main(void) {
    bender_native_work_counters(1);
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fixture;
    assert(!bender_dostring(env, "(dofile \"test/fixtures/wpo-loop-array.ben\" :env (make-env))",
                            "wpo-loop-array-guards", &fixture));
    assert(bender_checktype(fixture, BENDER_TABLE));
    bender_gcroot(fixture);
    BenderFunction *fn = resolve(bender_unwrap_table(fixture), "wpo-loop-array-carry");
    assert(bender_native_matches(fn->def, &LOOP_ARRAY_CODE));
    BenderFunction *doubling = resolve(bender_unwrap_table(fixture), "wpo-loop-array-double");
    assert(bender_native_register(doubling, &LOOP_ARRAY_DOUBLE_CODE));
    BenderFunction *indexed = resolve(bender_unwrap_table(fixture), "wpo-loop-array-index-flow");
    assert(bender_native_matches(indexed->def, &LOOP_ARRAY_INDEX_CODE));
    guards(fn);
    overflow(doubling);
    BenderFunction *variable = resolve(bender_unwrap_table(fixture), "wpo-loop-array-variable");
    assert(bender_native_matches(variable->def, &LOOP_ARRAY_VARIABLE_CODE));
    read_guard(variable, -0.0, 1);
    read_guard(variable, 0.5, 0);
    read_guard(variable, 1, 0);
    index_guard(indexed);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    Bender carry_args[] = {bender_wrap_integer(5), bender_wrap_integer(4)};
    interrupt(fn, carry_args, &LOOP_ARRAY_CODE, 1, -5);
    Bender index_args[] = {bender_wrap_integer(4), bender_wrap_integer(1),
                           bender_wrap_integer(1), bender_wrap_integer(4)};
    interrupt(indexed, index_args, &LOOP_ARRAY_INDEX_CODE, 2, 77);
#if BENDER_NATIVE_TELEMETRY
    assert(LOOP_ARRAY_OPS > 0 && LOOP_ARRAY_EDGES == 2);
    assert(LOOP_ARRAY_INDEX_OPS > 0 && LOOP_ARRAY_INDEX_EDGES == 3);
#endif
#endif
#if !BENDER_NATIVE_TELEMETRY
    expect_zero_counters(LOOP_ARRAY_ID);
    expect_zero_counters(LOOP_ARRAY_DOUBLE_ID);
    expect_zero_counters(LOOP_ARRAY_INDEX_ID);
#endif
    bender_deinit();
    puts("loop array: entry refusals, pre-access recovery, FP flags and original interrupt frames agree");
    return 0;
}
