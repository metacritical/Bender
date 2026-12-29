/* AI-authored differential for the VM-owned lexical call chain. */
#include "state.h"
#include "fiber.h"
#include "native_registry_v2.h"
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <bender-native-gc-gate.h>

static unsigned chain_attempts, chain_hits;
#define BENDER_CHAIN_ATTEMPT() (++chain_attempts)
#define BENDER_CHAIN_HIT() (++chain_hits)
#include "chain.c"
#undef BENDER_CHAIN_ATTEMPT
#undef BENDER_CHAIN_HIT

#ifdef BENDER_NO_INTERPRETER_INTERRUPT
#error This regression requires interpreter interrupts.
#endif

enum { CALL_PC = 2, CALLEE_SLOT = 2, RESULT_SLOT = 3 };

typedef enum {
    KEEP_CALLER,
    CHANGE_CALLER_ARG,
    CHANGE_PUSH_WORD,
    CHANGE_CALLEE_SLOT
} ParkEdit;

typedef struct {
    BenderFunction *middle;
    BenderFunction *leaf;
} ParkedClosures;

static BenderFunction *compile_chain(BenderTable *env) {
    Bender value;
    assert(!bender_dostring(env, CHAIN_SOURCE, "wpo-chain-vm", &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    bender_gcroot(value);
    return bender_unwrap_function(value);
}

static BenderFuncDef *chain_leaf(BenderFunction *root) {
    BenderFuncDef *d = root->def;
    for (int i = 0; i < 2; ++i) {
        assert(d->arity == 2 && d->defs_length == 1 && d->slotcount > RESULT_SLOT);
        assert(d->bytecode_length == 4);
        assert(d->bytecode[0] == (JOP_CLOSURE | (CALLEE_SLOT << 8)));
        assert(d->bytecode[1] == (JOP_PUSH_2 | (1u << 16)));
        assert(d->bytecode[CALL_PC] == (JOP_CALL | (RESULT_SLOT << 8) | (CALLEE_SLOT << 16)));
        assert(d->bytecode[3] == (JOP_RETURN | (RESULT_SLOT << 8)));
        assert(!d->native_code);
        d = d->defs[0];
    }
    assert(d->arity == 2 && d->defs_length == 0 && d->environments_length == 0);
    assert(d->bytecode_length == 2 && (d->bytecode[1] & 255u) == JOP_RETURN);
    return d;
}

static BenderFiber *spawn(BenderFunction *fn, const Bender args[2]) {
    BenderFiber *fiber = bender_fiber(fn, 32, 2, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    return fiber;
}

static void drop_pair(BenderFiber *vm, BenderFiber *linked) {
    bender_gcunroot(bender_wrap_fiber(vm));
    bender_gcunroot(bender_wrap_fiber(linked));
}

static void same_number(Bender actual, Bender expected) {
    assert(bender_checktype(actual, BENDER_NUMBER));
    assert(bender_checktype(expected, BENDER_NUMBER));
    assert(bender_u64(actual) == bender_u64(expected));
}

static Bender step(BenderFiber *fiber, int budget, int calls, BenderSignal signal, int pressure) {
    const uint64_t interp_calls = bender_vm.native_interp_calls;
    const uint64_t native_calls = bender_vm.native_continuations;
    const uint64_t native_returns = bender_vm.native_returns;
    const uint64_t major = bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR);
    if (pressure) {
        bender_vm.next_collection = bender_vm.gc_interval +
                                    bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    }
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = budget;
    Bender out;
    /* A non-nil initial resume replaces the first parameter. Only inject
     * the sentinel on a parked CALL, which must ignore the resume value. */
    Bender input = bender_fiber_status(fiber) == BENDER_STATUS_NEW
        ? bender_wrap_nil() : bender_wrap_integer(999);
    assert(bender_continue(fiber, input, &out) == signal);
    assert(bender_vm.quantum_remaining == budget - calls - (signal == BENDER_SIGNAL_INTERRUPT));
    assert(bender_vm.native_interp_calls == interp_calls + (uint64_t)calls);
    assert(bender_vm.native_continuations == native_calls);
    assert(bender_vm.native_returns == native_returns);
    if (pressure) assert(bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR) > major);
    if (signal == BENDER_SIGNAL_INTERRUPT) {
        assert(bender_checktype(out, BENDER_NIL));
        assert(bender_fiber_status(fiber) == BENDER_STATUS_USER8);
    } else {
        assert(bender_fiber_status(fiber) == BENDER_STATUS_DEAD && fiber->frame == 0);
    }
    return out;
}

static void finish_pair(BenderFiber *vm, BenderFiber *linked, int calls,
                        double result, unsigned hit, int pressure) {
    const unsigned attempts = chain_attempts, hits = chain_hits;
    const uint64_t return_exits = bender_native_exit_stat(JOP_RETURN);
    const int mode = fegetround();
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    Bender expected = step(vm, calls + 1, calls, BENDER_SIGNAL_OK, pressure);
    const int flags = fetestexcept(FE_ALL_EXCEPT);
    assert(fegetround() == mode && (flags & FE_DIVBYZERO));
    assert(chain_attempts == attempts && chain_hits == hits);
    same_number(expected, bender_wrap_number(result));

    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    Bender actual = step(linked, calls + 1, calls, BENDER_SIGNAL_OK, pressure);
    assert(fegetround() == mode && fetestexcept(FE_ALL_EXCEPT) == flags);
    same_number(actual, expected);
    assert(chain_hits == hits + hit);
    assert(bender_native_exit_stat(JOP_RETURN) == return_exits + hit);
    assert(chain_attempts <= attempts + 1 && chain_attempts >= attempts + hit);
}

static void check_value(BenderFunction *oracle, BenderFunction *compiled,
                        double x, double y, double result, unsigned hit) {
    Bender args[] = {bender_wrap_number(x), bender_wrap_number(y)};
    BenderFiber *vm = spawn(oracle, args), *linked = spawn(compiled, args);
    finish_pair(vm, linked, 2, result, hit, 0);
    drop_pair(vm, linked);
}

static BenderFunction *parked_callee(BenderFiber *fiber, int32_t index, int32_t prev,
                                    BenderFunction *fn, const Bender args[2]) {
    const Bender *slots = fiber->data + index;
    BenderStackFrame *frame = bender_stack_frame(fiber->data + index);
    assert(frame->func == fn && frame->prevframe == prev && !frame->env);
    assert(frame->flags == (prev ? 0 : BENDER_STACKFRAME_ENTRANCE));
    assert(frame->pc == fn->def->bytecode + CALL_PC && (*frame->pc & 255u) == JOP_CALL);
    same_number(slots[0], args[0]);
    same_number(slots[1], args[1]);
    assert(bender_checktype(slots[RESULT_SLOT], BENDER_NIL));
    assert(bender_checktype(slots[CALLEE_SLOT], BENDER_FUNCTION));
    BenderFunction *callee = bender_unwrap_function(slots[CALLEE_SLOT]);
    assert(callee->def == fn->def->defs[0]);
    return callee;
}

static ParkedClosures check_parked(BenderFiber *fiber, BenderFunction *root,
                                  const Bender args[2], int depth) {
    const int32_t root_index = BENDER_FRAME_SIZE;
    ParkedClosures found = {parked_callee(fiber, root_index, 0, root, args), NULL};
    BenderFunction *current = root;
    int32_t index = root_index;
    if (depth == 2) {
        index += root->def->slotcount + BENDER_FRAME_SIZE;
        current = found.middle;
        found.leaf = parked_callee(fiber, index, root_index, current, args);
    }
    assert(fiber->frame == index);
    assert(fiber->stackstart == index + current->def->slotcount + BENDER_FRAME_SIZE);
    assert(fiber->stacktop == fiber->stackstart + 2);
    same_number(fiber->data[fiber->stackstart], args[0]);
    same_number(fiber->data[fiber->stackstart + 1], args[1]);
    return found;
}

static void check_interrupt(BenderFunction *oracle, BenderFunction *compiled,
                            int budget, ParkEdit edit) {
    Bender args[] = {bender_wrap_number(-0.0), bender_wrap_number(3.0)};
    BenderFiber *vm = spawn(oracle, args), *linked = spawn(compiled, args);
    const unsigned attempts = chain_attempts, hits = chain_hits;
    step(vm, budget, budget - 1, BENDER_SIGNAL_INTERRUPT, 0);
    step(linked, budget, budget - 1, BENDER_SIGNAL_INTERRUPT, 0);
    assert(chain_attempts == attempts && chain_hits == hits);
    assert(vm->flags == linked->flags && vm->frame == linked->frame);
    assert(vm->stackstart == linked->stackstart && vm->stacktop == linked->stacktop);
    ParkedClosures before_vm = check_parked(vm, oracle, args, budget);
    ParkedClosures before_linked = check_parked(linked, compiled, args, budget);
    assert(before_vm.middle != before_linked.middle);
    if (budget == 2) assert(before_vm.leaf != before_linked.leaf);

    bender_collect();
    ParkedClosures after_vm = check_parked(vm, oracle, args, budget);
    ParkedClosures after_linked = check_parked(linked, compiled, args, budget);
    assert(before_vm.middle == after_vm.middle && before_vm.leaf == after_vm.leaf);
    assert(before_linked.middle == after_linked.middle && before_linked.leaf == after_linked.leaf);

    uint32_t *push = compiled->def->bytecode + 1;
    const uint32_t original_push = *push;
    switch (edit) {
        case KEEP_CALLER:
            break;
        case CHANGE_CALLER_ARG:
            /* JOP_PUSH_2 already copied -0.0. The eventual call must use
             * that copy even though the caller slot now holds +0.0. */
            vm->data[vm->frame] = bender_wrap_number(0.0);
            linked->data[linked->frame] = bender_wrap_number(0.0);
            break;
        case CHANGE_PUSH_WORD:
            /* The root PUSH_2 has already run; swap its source slots. */
            *push = JOP_PUSH_2 | (1u << 8);
            bender_native_invalidate();
            break;
        case CHANGE_CALLEE_SLOT:
            /* At the middle poll, the root has already called its original
             * closure. A different closure with the same def cannot attest it. */
            assert(budget == 2 && !after_linked.middle->def->environments_length);
            linked->data[BENDER_FRAME_SIZE + CALLEE_SLOT] =
                bender_wrap_function(bender_thunk(after_linked.middle->def));
            break;
    }

    /* The interrupted call polls again. Put a real VM collection on its
     * resume path as well, after the explicit collection of parked fibers. */
    finish_pair(vm, linked, 3 - budget, -0.0, edit == KEEP_CALLER, 1);
    *push = original_push;
    if (edit == CHANGE_PUSH_WORD) bender_native_invalidate();
    assert(chain_attempts == attempts + 1);
    drop_pair(vm, linked);
}

static void check_unrelated_leaf(BenderFuncDef *oracle, BenderFuncDef *compiled) {
    Bender args[] = {bender_wrap_integer(7), bender_wrap_integer(8)};
    BenderFiber *vm = spawn(bender_thunk(oracle), args);
    BenderFiber *linked = spawn(bender_thunk(compiled), args);
    const unsigned attempts = chain_attempts;
    finish_pair(vm, linked, 0, 56.0, 0, 0);
    assert(chain_attempts == attempts + 1);
    drop_pair(vm, linked);
}

static uint32_t v2_executor(BenderNativeInvocationV2 *invocation, BenderNativeExitV2 *exit) {
    (void)invocation;
    (void)exit;
    return BENDER_NATIVE_V2_ERROR;
}

static void check_v2_owner(BenderTable *env) {
    BenderFunction *root = compile_chain(env);
    BenderFuncDef *leaf = chain_leaf(root);
    Bender leaf_value = bender_wrap_function(bender_thunk(leaf));
    bender_gcroot(leaf_value);
    const uint64_t region = 1, captures = 0;
    const BenderNativeCodeV2 code = {
        .abi = BENDER_NATIVE_V2_ABI, .size = sizeof code,
        .capabilities = BENDER_NATIVE_V2_BOUND_POLL,
        .execute = v2_executor, .words = leaf->bytecode,
        .region_mask = &region, .known_capture_mask = &captures, .region_mask_words = 1,
        .length = leaf->bytecode_length, .slotcount = leaf->slotcount,
        .arity = leaf->arity, .min_arity = leaf->min_arity, .max_arity = leaf->max_arity,
        .flags = leaf->flags & BENDER_NATIVE_V2_FUNC_FLAGS_MASK
    };
    uint64_t id = 0;
    assert(bender_native_register_v2(bender_unwrap_function(leaf_value), &code, &id) ==
           BENDER_NATIVE_V2_OK);
    assert(id && bender_native_v2_attached(leaf) == id);
    assert(!bender_ssa_chain_attach(root));
    assert(!leaf->native_code && bender_native_v2_attached(leaf) == id);
    bender_gcunroot(leaf_value);
    bender_gcunroot(bender_wrap_function(root));
}

int main(void) {
    bender_native_work_counters(1);
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderFunction *oracle = compile_chain(env), *compiled = compile_chain(env);
    BenderFuncDef *vm_leaf = chain_leaf(oracle), *linked_leaf = chain_leaf(compiled);
    assert(oracle->def != compiled->def && vm_leaf != linked_leaf);
    assert(!vm_leaf->native_code && !linked_leaf->native_code);
    assert(bender_ssa_chain_attach(compiled));
    const BenderNativeCode *descriptor = linked_leaf->native_code;
    assert(descriptor && !bender_ssa_chain_attach(compiled));
    assert(chain_leaf(compiled)->native_code == descriptor && !chain_leaf(oracle)->native_code);

    /* Disable the independent native return fusion so the VM owns each RET. */
    bender_vm.native_continuation = 0;
    bender_native_force_deopt = 0;
    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetround(FE_TONEAREST));
#ifdef CHAIN_EXPECTED
    check_value(oracle, compiled, 12.0, 3.0, CHAIN_EXPECTED, 1);
    assert(!fesetenv(&saved));
#else
    const double values[][3] = {
        {3.0, 7.0, 21.0},
        {-2.25, 8.0, -18.0},
        {-0.0, 3.0, -0.0},
        {0.0, -3.0, -0.0},
        {DBL_MIN, 0.5, 0x0.8p-1022},
        {0x0.0000000000001p-1022, 2.0, 0x0.0000000000002p-1022},
        {DBL_MAX, 2.0, INFINITY}
    };
    for (size_t i = 0; i < sizeof values / sizeof *values; ++i) {
        check_value(oracle, compiled, values[i][0], values[i][1], values[i][2], 1);
    }
    assert(fetestexcept(FE_OVERFLOW) == FE_OVERFLOW);

    for (int budget = 1; budget <= 2; ++budget) {
        check_interrupt(oracle, compiled, budget, KEEP_CALLER);
        check_interrupt(oracle, compiled, budget, CHANGE_CALLER_ARG);
    }
    check_interrupt(oracle, compiled, 2, CHANGE_PUSH_WORD);
    check_interrupt(oracle, compiled, 2, CHANGE_CALLEE_SLOT);
    check_unrelated_leaf(vm_leaf, linked_leaf);
    bender_native_force_deopt = 1;
    check_value(oracle, compiled, 3.0, 7.0, 21.0, 0);
    bender_native_force_deopt = 0;
    assert(!fesetround(FE_DOWNWARD));
    check_value(oracle, compiled, DBL_MAX, 2.0, DBL_MAX, 0);
    assert(!fesetenv(&saved));
    check_value(oracle, compiled, 3.0, 7.0, 21.0, 1);
    check_v2_owner(env);
#endif

    bender_gcunroot(bender_wrap_function(oracle));
    bender_gcunroot(bender_wrap_function(compiled));
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
#ifndef CHAIN_EXPECTED
    puts("lexical chain: native arithmetic, VM polls and frames, GC resume, and refusals agree");
#endif
    return 0;
}
