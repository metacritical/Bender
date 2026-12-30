/* Inspect live capture identity and rollback at the original boxed CALL.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <assert.h>
#include <bender.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "fiber.h"
#include "state.h"

#define BENDER_WPO_UNBOXED_PROBE
#include "native.c"

enum { ARG_COUNT = 3, INITIAL_COUNT = 2 };

typedef enum { LIVE_NUMBERS, WRONG_CALLEE, BAD_CAPTURE, GROWTH } Mode;

typedef struct {
    BenderFunction *caller;
    BenderFunction *leaf;
    BenderFunction *replacement;
    Bender *scale;
    Bender *offset;
} CallSite;

/* Detached cells are addressed by the actual LDU operands, not by an assumed
 * environment layout. Distinct slots must continue to supply distinct values. */
static Bender *capture_cell(BenderFunction *function, double initial) {
    Bender *found = NULL;
    for (int i = 0; i < function->def->bytecode_length; ++i) {
        const uint32_t word = function->def->bytecode[i];
        if ((word & 0xffu) != JOP_LOAD_UPVALUE) continue;
        const int env_index = (word >> 16) & 0xffu;
        const int slot = word >> 24;
        assert(env_index < function->def->environments_length);
        BenderFuncEnv *env = function->envs[env_index];
        assert(env && !env->offset && slot < env->length && env->as.values);
        Bender *cell = env->as.values + slot;
        if (bender_checktype(*cell, BENDER_NUMBER) && bender_unwrap_number(*cell) == initial) {
            assert(!found || found == cell);
            found = cell;
        }
    }
    assert(found);
    return found;
}

static void check_capture_miss(BenderFiber *fiber, BenderFunction *closure, int index, int slot) {
    double out = -19.5;
    assert(!nx_ls_capture(fiber, closure, index, slot, &out));
    assert(out == -19.5);
}

/* Yield a VM-created closure while its owning frame is still on the stack.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static void check_capture_owner(BenderTable *env, BenderFunction *caller) {
    Bender owner_value, closure_value;
    assert(!bender_dostring(env, "(fn [cell] (yield (fn [] cell)) nil)",
                           "wpo-array-capture-owner", &owner_value));
    assert(bender_checktype(owner_value, BENDER_FUNCTION));
    bender_gcroot(owner_value);
    const Bender cell = bender_wrap_number(6.25);
    BenderFunction *owner_fn = bender_unwrap_function(owner_value);
    BenderFiber *fiber = bender_fiber(owner_fn, 128, 1, &cell);
    assert(fiber);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    BenderFiber *foreign = bender_fiber(owner_fn, 128, 1, &cell);
    assert(foreign);
    const Bender foreign_root = bender_wrap_fiber(foreign);
    bender_gcroot(foreign_root);
    assert(bender_continue(fiber, bender_wrap_nil(), &closure_value) == BENDER_SIGNAL_YIELD);
    assert(bender_checktype(closure_value, BENDER_FUNCTION));
    bender_gcroot(closure_value);

    BenderFunction *closure = bender_unwrap_function(closure_value);
    const uint32_t word = closure->def->bytecode[0];
    assert((word & 0xffu) == JOP_LOAD_UPVALUE);
    const int index = (word >> 16) & 0xffu, slot = word >> 24;
    assert(index < closure->def->environments_length);
    BenderFuncEnv *capture = closure->envs[index];
    BenderStackFrame *owner = bender_fiber_frame(fiber);
    const int32_t offset = fiber->frame;
    assert(capture && offset > 0 && capture->offset == offset && capture->as.fiber == fiber);
    assert(owner->env == capture && owner->func == owner_fn && slot < capture->length);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;

    double out;
    assert(nx_ls_capture(fiber, closure, index, slot, &out) && out == 6.25);
    check_capture_miss(fiber, closure, closure->def->environments_length, slot);
    /* A finite value in the reserved space after the locals must not be read. */
    assert(offset + capture->length == fiber->stackstart - BENDER_FRAME_SIZE);
    Bender *past = fiber->data + offset + capture->length;
    const Bender saved = *past;
    *past = cell;
    check_capture_miss(fiber, closure, index, capture->length);
    *past = saved;

    capture->offset = -offset;
    check_capture_miss(fiber, closure, index, slot);
    assert(capture->offset == -offset && capture->as.fiber == fiber);
    capture->offset = offset;

    owner->env = NULL;
    check_capture_miss(fiber, closure, index, slot);
    owner->env = capture;
    ++capture->length;
    check_capture_miss(fiber, closure, index, slot);
    --capture->length;

    /* Match the frame layout and env pointer so only the fiber differs. */
    BenderStackFrame *foreign_owner = bender_fiber_frame(foreign);
    assert(foreign->frame == offset && foreign_owner->func == owner_fn && !foreign_owner->env);
    foreign->data[offset + slot] = cell;
    foreign_owner->env = capture;
    bender_vm.fiber = foreign;
    check_capture_miss(foreign, closure, index, slot);
    foreign_owner->env = NULL;
    bender_vm.fiber = fiber;

    const Bender args[] = {bender_wrap_nil(), bender_wrap_nil(), bender_wrap_nil()};
    bender_fiber_pushn(fiber, args, ARG_COUNT);
    assert(!bender_fiber_funcframe(fiber, caller));
    assert(bender_fiber_frame(fiber)->prevframe == offset);
    fiber->data[offset + slot] = bender_wrap_number(-7.5);
    assert(nx_ls_capture(fiber, closure, index, slot, &out) && out == -7.5);
    bender_fiber_popframe(fiber);
    bender_vm.fiber = NULL;

    Bender result;
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(capture->offset == 0);
    bender_gcunroot(closure_value);
    bender_gcunroot(foreign_root);
    bender_gcunroot(root);
    bender_gcunroot(owner_value);
}

/* Changes to the callee must invalidate an already successful closure proof.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static void check_closure_epoch(BenderFiber *fiber, BenderFunction *leaf) {
    const Bender callee = bender_wrap_function(leaf);
    BenderFuncDef *def = leaf->def;
    const BenderNativeCode *code = def->native_code;
    uint32_t *const ret = def->bytecode + def->bytecode_length - 1;
    const uint32_t saved = *ret;
    assert((saved & 0xffu) == JOP_RETURN);
    assert(nx_ls_closure_ok(fiber, callee, code, ARG_COUNT));
    *ret = JOP_RETURN_NIL;
    bender_native_invalidate();
    assert(!nx_ls_closure_ok(fiber, callee, code, ARG_COUNT));
    *ret = saved;
    bender_native_invalidate();
    assert(nx_ls_closure_ok(fiber, callee, code, ARG_COUNT));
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

static void check_array(BenderArray *array, const double *values, int count) {
    assert(array->count == count);
    for (int i = 0; i < count; ++i)
        assert(bender_u64(array->data[i]) == bender_u64(bender_wrap_number(values[i])));
}

static void check_call(const CallSite *site, const char *name, Mode mode, const double *final) {
    fprintf(stderr, "array captures: %s\n", name);
    const int committed = mode == LIVE_NUMBERS;
    const int grows = mode == GROWTH;
    BenderFuncDef *def = site->caller->def, *leaf_def = site->leaf->def;
    const BenderNativeCode *caller_code = def->native_code, *leaf_code = leaf_def->native_code;
    uint32_t *const call_pc = def->bytecode + def->bytecode_length - 2;
    const uint32_t word = *call_pc;
    const unsigned dst = (word >> 8) & 0xffu, target = (word >> 16) & 0xffu;
    assert((word & 0xffu) == JOP_CALL && call_pc[1] == (JOP_RETURN | (dst << 8)));
    assert(dst != target && dst < (unsigned)def->slotcount && target < (unsigned)def->slotcount);

    const double initial[] = {4, 8};
    const Bender input[] = {bender_wrap_number(initial[0]), bender_wrap_number(initial[1])};
    BenderArray *array = bender_array_n(input, INITIAL_COUNT);
    const Bender value = bender_wrap_array(array);
    Bender *const data = array->data;
    const int capacity = array->capacity;
    const Bender args[] = {value, bender_wrap_integer(0), bender_wrap_integer(grows ? 2 : 1)};
    BenderFiber *fiber = bender_fiber(site->caller, 128, ARG_COUNT, args);
    assert(fiber && !fiber->shared_stack && !fiber->native_stack_base);
    const Bender root = bender_wrap_fiber(fiber);
    bender_gcroot(root);
    const int start = fiber->stackstart;
    assert(fiber->stacktop == start && fiber->capacity >= start + ARG_COUNT);
    BenderStackFrame *const frame = bender_fiber_frame(fiber);
    Bender *const slots = fiber->data + fiber->frame;
    slots[dst] = bender_wrap_integer(-113);
    slots[target] = bender_wrap_function(mode == WRONG_CALLEE ? site->replacement : site->leaf);
    memcpy(fiber->data + start, args, sizeof args);
    fiber->stacktop += ARG_COUNT;
    frame->pc = call_pc;
    Bender expected_slots[def->slotcount];
    memcpy(expected_slots, slots, sizeof expected_slots);
    if (committed) expected_slots[dst] = value;

    const Bender saved_scale = *site->scale, saved_offset = *site->offset;
    if (committed) {
        *site->scale = bender_wrap_number(-3.25);
        *site->offset = bender_wrap_number(0.75);
    }
    if (mode == BAD_CAPTURE) *site->offset = bender_wrap_nil();

    use_thread_stack(fiber);
    assert(!bender_vm.fiber);
    bender_vm.fiber = fiber;
    assert(bender_native_branch_room(fiber));
    if (committed) check_closure_epoch(fiber, site->leaf);
    const int32_t quantum = bender_vm.quantum, remaining = bender_vm.quantum_remaining;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = 64;
    const uint64_t lengths = nx_wpo_length_hits, writes = nx_wpo_write_hits;
    uint32_t *pc = frame->pc;
    assert(caller_code->execute(fiber, def, &pc) == BENDER_NATIVE_VM);
    assert(nx_wpo_length_hits == lengths + committed);
    assert(nx_wpo_write_hits == writes + committed);
    if (!committed) assert(bender_vm.quantum_remaining == 64);
    assert(pc == call_pc + committed && frame->pc == call_pc);
    assert(bender_fiber_frame(fiber) == frame && fiber->data + fiber->frame == slots);
    assert(fiber->stackstart == start && fiber->stacktop == start + (committed ? 0 : ARG_COUNT));
    assert(!memcmp(slots, expected_slots, sizeof expected_slots));
    assert(!memcmp(fiber->data + start, args, sizeof args));
    assert(array->data == data && array->capacity == capacity);
    check_array(array, committed ? final : initial, INITIAL_COUNT);

    /* A miss replays at CALL; a commit returns the already-published receiver. */
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = remaining;
    bender_vm.fiber = NULL;
    fiber->native_stack_base = fiber->native_stack = NULL;
    fiber->native_stack_size = 0;
    frame->pc = pc;
    def->native_code = leaf_def->native_code = NULL;
    Bender result;
    const BenderSignal signal = bender_continue(fiber, bender_wrap_nil(), &result);
    assert(signal == (mode == BAD_CAPTURE ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
    if (signal == BENDER_SIGNAL_OK) assert(bender_u64(result) == bender_u64(value));
    check_array(array, final, INITIAL_COUNT + grows);
    def->native_code = caller_code;
    leaf_def->native_code = leaf_code;
    *site->scale = saved_scale;
    *site->offset = saved_offset;
    bender_gcunroot(root);
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-array-captures", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    const BenderTuple defs = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(defs) == 3);
    for (int i = 0; i < 3; ++i) assert(bender_checktype(defs[i], BENDER_FUNCTION));
    BenderFunction *caller = bender_unwrap_function(defs[0]);
    BenderFunction *leaf = bender_unwrap_function(defs[1]);
    BenderFunction *replacement = bender_unwrap_function(defs[2]);
    assert(caller->def->arity == ARG_COUNT && caller->def->bytecode_length >= 2);
    assert(leaf->def->arity == ARG_COUNT && replacement->def->arity == ARG_COUNT);
    assert(bender_native_register(caller, &CAPTURE_CALLER_CODE));
    assert(bender_native_register(leaf, &CAPTURE_LEAF_CODE));
    const CallSite site = {caller, leaf, replacement, capture_cell(leaf, 2.5), capture_cell(leaf, -1.25)};
    assert(site.scale == capture_cell(replacement, 2.5));
    assert(site.offset == capture_cell(replacement, -1.25));
    check_call(&site, "live numeric cells", LIVE_NUMBERS, (double[]){-13, -12.25});
    check_call(&site, "wrong callee with the same captures", WRONG_CALLEE, (double[]){-1.5, 0.25});
    check_call(&site, "nonnumeric second capture", BAD_CAPTURE, (double[]){10, 8});
    check_call(&site, "growth on the second write", GROWTH, (double[]){10, 8, 8.75});
    check_capture_owner(env, caller);
    bender_deinit();
    puts("Array captures: live values, stack ownership, bounds, callee identity and rollback checked");
    return 0;
}
