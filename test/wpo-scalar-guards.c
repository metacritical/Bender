/* AI-authored: call exact generated Stage 1 entries at VM guard boundaries. */
#include "fiber.h"
#include "state.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include "native.c"

static BenderFiber *new_fiber(BenderTable *env, const char *name, const Bender *args,
                             const BenderNativeCode *code) {
    Bender fn;
    assert(bender_resolve(env, bender_csymbol(name), &fn) == BENDER_BINDING_DEF);
    assert(bender_checktype(fn, BENDER_FUNCTION));
    BenderFunction *func = bender_unwrap_function(fn);
    assert(bender_native_matches(func->def, code));
    BenderFiber *f = bender_fiber(func, 1024, code->arity, args);
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}

static void expect_refusal(BenderFiber *f, const BenderNativeCode *code) {
    BenderFuncDef *d = bender_fiber_frame(f)->func->def;
    uint32_t *pc = d->bytecode;
    uint32_t *saved_pc = bender_fiber_frame(f)->pc;
    int32_t base = f->frame, top = f->stacktop, start = f->stackstart;
    Bender *data = f->data;
    int32_t capacity = f->capacity;
    int32_t quantum = bender_vm.quantum_remaining;
    Bender slots[64];
    assert(d->slotcount <= (int)(sizeof(slots) / sizeof(*slots)));
    size_t bytes = (size_t)d->slotcount * sizeof(Bender);
    memcpy(slots, f->data + base, bytes);
    assert(code->execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == d->bytecode && bender_fiber_frame(f)->pc == saved_pc);
    assert(f->frame == base && f->stacktop == top && f->stackstart == start);
    assert(f->data == data && f->capacity == capacity);
    assert(bender_vm.quantum_remaining == quantum);
    assert(!memcmp(slots, f->data + base, bytes));
}

static void check_gc(BenderTable *env) {
    Bender payload = bender_wrap_array(bender_array(0));
    Bender args[] = {bender_wrap_nil(), bender_wrap_false(), payload,
                     bender_wrap_integer(6), bender_wrap_integer(2)};
    BenderFiber *f = new_fiber(env, "wpo-scalar-dynamic", args, &DYNAMIC_CODE);
    bender_vm.fiber = f;
    bender_collect();

    /* The first removed push checkpoint would collect. */
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    assert(bender_native_gc_due());
    expect_refusal(f, &DYNAMIC_CODE);
    bender_vm.fiber = NULL;
    uint64_t majors = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    Bender value;
    assert(bender_continue(f, bender_wrap_nil(), &value) == BENDER_SIGNAL_OK);
    assert(bender_equals(value, payload));
    assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) > majors);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_poll_and_stack(BenderTable *env) {
    Bender args[] = {bender_wrap_integer(5), bender_wrap_integer(6), bender_wrap_integer(1)};
    BenderFiber *f = new_fiber(env, "wpo-scalar-dynamic-call", args, &CALL_CODE);
    bender_vm.fiber = f;
    bender_collect();
    bender_vm.quantum = 2;
    bender_vm.quantum_remaining = 1;
    expect_refusal(f, &CALL_CODE);
    bender_vm.quantum_remaining = 2;
    int32_t maxstack = f->maxstack;
    f->maxstack = f->stacktop + 1;
    expect_refusal(f, &CALL_CODE);
    f->maxstack = maxstack;

    BenderFuncDef *d = bender_fiber_frame(f)->func->def;
    uint32_t *pc = d->bytecode;
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    assert(CALL_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == d->bytecode + d->bytecode_length - 1);
    assert(bender_fiber_frame(f)->pc == d->bytecode + 5);
    assert(bender_vm.quantum_remaining == 1);
    assert(bender_unwrap_number(f->data[f->frame + (*pc >> 8)]) == 11);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations);
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_fp_refusal(BenderTable *env, const char *name, const Bender *args,
                             const BenderNativeCode *code) {
    BenderFiber *f = new_fiber(env, name, args, code);
    bender_vm.fiber = f;
    bender_collect();
    assert(!feclearexcept(FE_ALL_EXCEPT));
    expect_refusal(f, code);
    assert(!fetestexcept(FE_ALL_EXCEPT));
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_mutation(BenderTable *env) {
    Bender args[] = {bender_wrap_integer(5), bender_wrap_integer(6),
                     bender_wrap_integer(0), bender_wrap_integer(1)};
    BenderFiber *f = new_fiber(env, "wpo-scalar-mutate-order", args, &MUTATION_CODE);
    bender_vm.fiber = f;
    bender_collect();
    bender_vm.quantum = 2;
    bender_vm.quantum_remaining = 1;
    expect_refusal(f, &MUTATION_CODE);
    bender_vm.quantum_remaining = 2;

    f->data[f->frame + 2] = bender_wrap_integer(4);
    expect_refusal(f, &MUTATION_CODE);
    f->data[f->frame + 2] = args[2];
    size_t pressure = bender_vm.next_collection;
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    expect_refusal(f, &MUTATION_CODE);
    bender_vm.next_collection = pressure;

    BenderFuncDef *d = bender_fiber_frame(f)->func->def;
    uint32_t *pc = d->bytecode;
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    assert(MUTATION_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == d->bytecode + d->bytecode_length - 1);
    assert(bender_fiber_frame(f)->pc == d->bytecode + 13);
    assert(bender_vm.quantum_remaining == 1);
    assert(bender_unwrap_number(f->data[f->frame + (*pc >> 8)]) == 682);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations);
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_reference_store(BenderTable *env) {
    Bender payload = bender_wrap_array(bender_array(0));
    Bender args[] = {bender_wrap_nil(), bender_wrap_integer(0), payload};
    BenderFiber *f = new_fiber(env, "wpo-scalar-mutate-boxed", args, &MUTATION_BOXED_CODE);
    bender_vm.fiber = f;
    bender_collect();
    expect_refusal(f, &MUTATION_BOXED_CODE);
    bender_vm.fiber = NULL;
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    Bender value;
    assert(bender_continue(f, bender_wrap_nil(), &value) == BENDER_SIGNAL_OK);
    assert(bender_equals(value, payload));
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) > allocations);
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(void) {
    assert(nx_wpo_scalar_numeric(bender_wrap_number(0x1p-1074), 1));
    assert(!nx_wpo_scalar_numeric(bender_wrap_nil(), 0));
    assert(!nx_wpo_scalar_numeric(bender_wrap_boolean(1), 1));
    assert(nx_wpo_scalar_index(bender_wrap_number(-0.0)) == 0);
    assert(nx_wpo_scalar_index(bender_wrap_number(3)) == 3);
    assert(nx_wpo_scalar_index(bender_wrap_number(0.5)) == -1);
    assert(nx_wpo_scalar_immediate(bender_wrap_nil()));
    assert(nx_wpo_scalar_immediate(bender_wrap_boolean(0)));
    bender_native_work_counters(1);
    assert(!bender_init());
    bender_native_registry_add(&DYNAMIC_CODE);
    bender_native_registry_add(&IN_CODE);
    bender_native_registry_add(&CALL_CODE);
    bender_native_registry_add(&MUTATION_CODE);
    bender_native_registry_add(&MUTATION_BOXED_CODE);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender result;
    assert(!bender_dostring(env,
        "(def fixture-env (make-env))"
        "(put fixture-env :args [nil \"defs\"])"
        "(dofile \"test/suite-wpo-scalar.ben\" :env fixture-env)",
        "wpo-scalar-guards", &result));
    assert(bender_checktype(result, BENDER_TABLE));
    bender_gcroot(result);
    BenderTable *fixture = bender_unwrap_table(result);
    check_gc(fixture);
    check_poll_and_stack(fixture);
    check_mutation(fixture);
    check_reference_store(fixture);
    /* Adding one to 2^53 would set inexact before the VM reports the bad index. */
    Bender arithmetic[] = {bender_wrap_number(0x1p53), bender_wrap_integer(4), bender_wrap_integer(2)};
    check_fp_refusal(fixture, "wpo-scalar-dynamic-in", arithmetic, &IN_CODE);
#ifdef BENDER_NANBOX_64
    Bender signaling[] = {bender_wrap_nil(), bender_wrap_nil(), bender_wrap_nil(), bender_wrap_nil(),
                          bender_nanbox_from_bits(UINT64_C(0x7ff0000000000001))};
    check_fp_refusal(fixture, "wpo-scalar-dynamic", signaling, &DYNAMIC_CODE);
    Bender signaling_store[] = {bender_wrap_nil(), bender_wrap_integer(0), signaling[4]};
    check_fp_refusal(fixture, "wpo-scalar-mutate-boxed", signaling_store, &MUTATION_BOXED_CODE);
#endif
    bender_deinit();
    puts("WPO scalar entries: GC, stack, poll, index, store and FP refusal guards preserve the frame");
    return 0;
}
