/* AI-authored: run the real emitted instruction and the VM from identical
 * argument stacks. Assert where the executor retires or refuses JOP_TAILCALL. */
#include "fiber.h"
#include "state.h"
#include <assert.h>
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include NATIVE_EXECUTOR_C

enum Scenario {
    ORDINARY, TIGHT, DUE_GC, MISSING, EXTRA, STACK_LIMIT, OVERFLOWED,
    QUANTUM, SUSPEND, NO_CONT, FORCE_DEOPT, PROFILED, ENTRANCE, TAIL_FRAME
};

static enum Scenario scenario;
static int run_emitted, entries, collections, polls_remaining, tail_pc;
static BenderNativeStep expected_step;
static BenderFunction *step, *caller, *relay, *via_relay;
static BenderFiber *observed_fiber;
static uint32_t *call_pc;

static int finalize(void *data, size_t size) {
    (void)data;
    (void)size;
    assert(observed_fiber == bender_vm.fiber);
    BenderStackFrame *frame = bender_fiber_frame(observed_fiber);
    assert(frame->func == caller && frame->pc == call_pc);
    Bender value = observed_fiber->data[observed_fiber->frame + ((*call_pc >> 8) & 255)];
    assert(bender_checktype(value, BENDER_STRING));
    assert(bender_string_length(bender_unwrap_string(value)) == 8);
    collections++;
    return 0;
}

static const BenderAbstractType observer = {
    .name = "test/native-index-tail",
    .gc = finalize,
};

static BenderNativeStep run_tail(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    assert(*pc == d->bytecode + tail_pc);
    if (entries) {
        assert(scenario == SUSPEND || scenario == QUANTUM);
        return run_emitted ? INDEX_TAIL_CODE.execute(f, d, pc) : BENDER_NATIVE_VM;
    }
    entries++;
    assert(f->stacktop == f->stackstart + 1);
    if (scenario == MISSING) f->stacktop--;
    if (scenario == EXTRA) bender_fiber_push(f, bender_wrap_integer(0));
    if (scenario == TIGHT) {
        bender_fiber_setcapacity(f, f->stacktop);
        f->maxstack = f->stacktop;
    }
    if (scenario == STACK_LIMIT) f->maxstack = f->stacktop - 1;
    if (scenario == OVERFLOWED) f->stack_overflowed = 1;
    if (scenario == SUSPEND) bender_vm.auto_suspend = 1;
    if (scenario == DUE_GC) {
        /* Only this frame holds the fresh receiver until its result is
         * written to the caller. Observe that write at the VM's GC gate. */
        Bender payload = bender_cstringv("rooted!!");
        f->data[f->frame] = bender_wrap_array(bender_array_n(&payload, 1));
        BenderStackFrame *current = bender_fiber_frame(f);
        call_pc = bender_stack_frame(f->data + current->prevframe)->pc;
        observed_fiber = f;
        (void)bender_abstract(&observer, 1);
        bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024;
    }
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = scenario == QUANTUM ? 1 : 2;
    if (!run_emitted) return BENDER_NATIVE_VM;

    BenderStackFrame *frame = bender_fiber_frame(f);
    int32_t frame_offset = f->frame, top = f->stacktop, start = f->stackstart;
    uint32_t *saved = frame->pc;
    const uint64_t retired = INDEX_TAIL_RETIRED[tail_pc];
    feclearexcept(FE_ALL_EXCEPT);
    BenderNativeStep result = INDEX_TAIL_CODE.execute(f, d, pc);
    assert(result == expected_step);
    assert(INDEX_TAIL_RETIRED[tail_pc] - retired == (result == BENDER_NATIVE_FRAME));
    if (result != BENDER_NATIVE_FRAME) {
        assert(f->frame == frame_offset && f->stacktop == top && f->stackstart == start);
        assert(frame->pc == saved && *pc == d->bytecode + tail_pc);
        assert(!fetestexcept(FE_ALL_EXCEPT));
    }
    int expected_polls = scenario == SUSPEND ? 0 : result != BENDER_NATIVE_VM;
    assert(bender_vm.quantum_remaining == (scenario == QUANTUM ? 1 : 2) - expected_polls);
    return result;
}

static BenderFunction *lookup(BenderTable *env, const char *name) {
    Bender value;
    assert(bender_resolve(env, bender_csymbol(name), &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    return bender_unwrap_function(value);
}

static BenderSignal exercise(Bender receiver, Bender index, Bender *out) {
    Bender args[] = {bender_wrap_function(relay), bender_wrap_function(step), receiver, index};
    BenderFiber *f;
    if (scenario == ENTRANCE) f = bender_fiber(step, 64, 2, args + 2);
    else if (scenario == TAIL_FRAME) f = bender_fiber(via_relay, 64, 4, args);
    else f = bender_fiber(caller, 64, 3, args + 1);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    entries = collections = 0;
    bender_vm.quantum = 0;
    bender_vm.native_continuation = scenario != NO_CONT;
    bender_native_force_deopt = scenario == FORCE_DEOPT;
    if (scenario == PROFILED) bender_profile_start();
    BenderSignal sig = bender_continue(f, bender_wrap_nil(), out);
    polls_remaining = bender_vm.quantum_remaining;
    assert(entries == 1 && collections == (scenario == DUE_GC));
    observed_fiber = NULL;
    if (scenario == SUSPEND || scenario == QUANTUM) {
        assert(sig == BENDER_SIGNAL_INTERRUPT && polls_remaining == (scenario == SUSPEND ? 2 : 0));
        assert(f->stacktop == f->stackstart + 1);
        assert(bender_fiber_frame(f)->pc == step->def->bytecode + tail_pc);
        bender_vm.auto_suspend = bender_vm.quantum = 0;
        assert(bender_continue(f, bender_wrap_nil(), out) == BENDER_SIGNAL_OK);
        sig = BENDER_SIGNAL_OK;
    }
    if (scenario == PROFILED) {
        (void)bender_profile_rows();
        Bender record = bender_table_get(bender_vm.profile_table, bender_wrap_pointer(step->def));
        Bender receivers = bender_get(record, bender_ckeywordv("receivers"));
        assert(bender_checktype(receivers, BENDER_ARRAY));
        Bender mask = bender_unwrap_array(receivers)->data[tail_pc];
        assert(bender_unwrap_integer(mask) & BENDER_TFLAG_STRING);
        bender_gcroot(*out);
        (void)bender_profile_stop();
        bender_gcunroot(*out);
    }
    bender_gcunroot(bender_wrap_fiber(f));
    return sig;
}

static void check(enum Scenario mode, Bender receiver, Bender key, BenderSignal expected_signal,
                  BenderNativeStep optimized) {
    scenario = mode;
    expected_step = INDEX_TAIL_ENABLED ? optimized : BENDER_NATIVE_VM;
    bender_gcroot(receiver);
    bender_gcroot(key);
    Bender vm, native;
    run_emitted = 0;
    assert(exercise(receiver, key, &vm) == expected_signal);
    int vm_remaining = polls_remaining;
    bender_gcroot(vm);
    run_emitted = 1;
    assert(exercise(receiver, key, &native) == expected_signal);
    assert(bender_equals(native, vm) && polls_remaining == vm_remaining);
    bender_gcunroot(vm);
    bender_gcunroot(key);
    bender_gcunroot(receiver);
}

static Bender identity(int32_t argc, Bender *argv) {
    assert(argc == 1);
    return argv[0];
}

int main(int argc, char **argv) {
    assert(argc == 2);
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    FILE *source = fopen(argv[1], "rb");
    assert(source);
    uint8_t text[4096];
    size_t n = fread(text, 1, sizeof text, source);
    assert(feof(source) && !ferror(source));
    fclose(source);
    assert(!bender_dobytes(env, text, (int32_t)n, argv[1], NULL));
    step = lookup(env, "index-tail-step");
    caller = lookup(env, "index-tail-caller");
    relay = lookup(env, "index-tail-relay");
    via_relay = lookup(env, "index-tail-via-relay");

    tail_pc = step->def->bytecode_length - 1;
    assert(tail_pc >= 0 && tail_pc < 64 && (step->def->bytecode[tail_pc] & 255) == JOP_TAILCALL);
    assert(bender_native_region_allowed(&INDEX_TAIL_CODE, tail_pc));
    static BenderNativeCode armed_code;
    static uint64_t mask;
    mask = UINT64_C(1) << tail_pc;
    armed_code = INDEX_TAIL_CODE;
    armed_code.region_mask = &mask;
    armed_code.execute = run_tail;
    assert(bender_native_register(step, &armed_code));

    Bender elements[] = {bender_wrap_nil(), bender_cstringv("element")};
    Bender array = bender_wrap_array(bender_array_n(elements, 2));
    bender_gcroot(array);
    Bender tuple = bender_wrap_tuple(bender_tuple_n(elements, 2));
    bender_gcroot(tuple);
    Bender string = bender_cstringv("a\xFF");
    bender_gcroot(string);
    BenderBuffer *bytes = bender_buffer(2);
    bender_buffer_push_u8(bytes, 'a');
    bender_buffer_push_u8(bytes, 0xFF);
    Bender buffer = bender_wrap_buffer(bytes);
    bender_gcroot(buffer);
    Bender zero = bender_wrap_integer(0);
    Bender receivers[] = {array, tuple, string, buffer};
    for (size_t i = 0; i < sizeof receivers / sizeof receivers[0]; ++i) {
        check(ORDINARY, receivers[i], bender_wrap_number(-0.0), BENDER_SIGNAL_OK, BENDER_NATIVE_FRAME);
        check(ORDINARY, receivers[i], bender_wrap_integer(1), BENDER_SIGNAL_OK, BENDER_NATIVE_FRAME);
        check(ORDINARY, receivers[i], bender_wrap_integer(2), BENDER_SIGNAL_ERROR, BENDER_NATIVE_VM);
    }
    check(TIGHT, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_FRAME);
    check(DUE_GC, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_FRAME);
    check(QUANTUM, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_INTERRUPT);
    check(SUSPEND, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_INTERRUPT);
    check(NO_CONT, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    check(FORCE_DEOPT, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    check(PROFILED, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    check(ENTRANCE, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    check(TAIL_FRAME, string, zero, BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    check(MISSING, string, zero, BENDER_SIGNAL_ERROR, BENDER_NATIVE_VM);
    check(EXTRA, string, zero, BENDER_SIGNAL_ERROR, BENDER_NATIVE_VM);
    check(STACK_LIMIT, string, zero, BENDER_SIGNAL_ERROR, BENDER_NATIVE_VM);
    check(OVERFLOWED, string, zero, BENDER_SIGNAL_ERROR, BENDER_NATIVE_VM);
    check(ORDINARY, bender_wrap_cfunction(identity), zero, BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    BenderTable *table = bender_table(1);
    bender_table_put(table, zero, string);
    check(ORDINARY, bender_wrap_table(table), zero, BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    Bender method = bender_ckeywordv("method");
    BenderTable *object = bender_table(1);
    bender_table_put(object, method, bender_wrap_cfunction(identity));
    check(ORDINARY, method, bender_wrap_table(object), BENDER_SIGNAL_OK, BENDER_NATIVE_VM);
    union { uint64_t bits; double number; } signaling_nan = {UINT64_C(0x7ff0000000000001)};
    Bender snan = bender_wrap_number(signaling_nan.number);
    check(ORDINARY, snan, array, BENDER_SIGNAL_ERROR, BENDER_NATIVE_VM);
    Bender bad_keys[] = {bender_wrap_integer(-1), bender_wrap_number(0.5), snan,
                         bender_wrap_number(2147483648.0),
                         bender_wrap_number(INFINITY), bender_wrap_number(NAN),
                         bender_ckeywordv("index"), bender_cstringv("0")};
    for (size_t i = 0; i < sizeof bad_keys / sizeof bad_keys[0]; ++i)
        check(ORDINARY, string, bad_keys[i], BENDER_SIGNAL_ERROR, BENDER_NATIVE_VM);
    puts(INDEX_TAIL_ENABLED ? "indexed tail returns match VM" : "disabled indexed tail sites match VM");
    bender_deinit();
    return 0;
}
