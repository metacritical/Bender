/* AI-authored probe loaded by suite-wpo-sealed-guard.ben.
 * The suite instruments only executed NX_NUM checks at the selected PC. */
#include <bender.h>
#include <bender-native-inline.h>

static BENDER_THREAD_LOCAL unsigned guard_hits;
static BENDER_THREAD_LOCAL int interrupt_next_poll;
#define bender_native_poll(condition) ((condition) && interrupt_next_poll && !--interrupt_next_poll)
#include "guard-executor.c"
#undef bender_native_poll

/* Invoke the generated portable C against a real frame even when the CLI
 * uses the executor-free VM build; finish its original-PC exit in that VM. */
static Bender run_native(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 4);
    BenderFunction *fn = bender_getfunction(argv, 0);
    BenderFuncDef *d = fn->def;
    BenderFiber *fiber = bender_fiber(fn, 64, 2, argv + 1);
    uint32_t *pc = d->bytecode;
    int force_interrupt = bender_truthy(argv[3]);
    interrupt_next_poll = force_interrupt;
    BenderNativeStep step = nx_1_code.execute(fiber, d, &pc);
    if (force_interrupt) {
        Bender *slots = fiber->data + fiber->frame;
        if (step != BENDER_NATIVE_INTERRUPT || pc != d->bytecode + nx_1_code.length - 2 ||
            !bender_equals(slots[GUARD_SLOT], bender_wrap_integer(1))) {
            bender_panic("expected interrupt after the first increment at the original backedge");
        }
        step = nx_1_code.execute(fiber, d, &pc);
    }
    if (step != BENDER_NATIVE_VM) bender_panic("expected an original-PC VM exit");
    bender_native_set_pc_inline(fiber, pc);
    Bender out;
    BenderSignal signal = bender_continue(fiber, bender_wrap_nil(), &out);
    if (signal != BENDER_SIGNAL_OK) bender_signalv(signal, out);
    return out;
}

static Bender take_guards(int32_t argc, Bender *argv) {
    (void)argv;
    bender_fixarity(argc, 0);
    unsigned count = guard_hits;
    guard_hits = 0;
    return bender_wrap_number(count);
}

static Bender bad_resume(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 2);
    BenderFunction *fn = bender_getfunction(argv, 0);
    Bender args[] = {bender_wrap_integer(1000), bender_wrap_nil()};
    BenderFiber *fiber = bender_fiber(fn, 64, 2, args);
    Bender *slots = fiber->data + fiber->frame;
    slots[GUARD_SLOT] = argv[1];
    uint32_t *pc = fn->def->bytecode + GUARD_PC;
    BenderNativeStep step = nx_1_code.execute(fiber, fn->def, &pc);
    return bender_wrap_boolean(step == BENDER_NATIVE_VM &&
                               pc == fn->def->bytecode + GUARD_PC &&
                               bender_equals(slots[GUARD_SLOT], argv[1]));
}

BENDER_MODULE_ENTRY(BenderTable *env) {
    bender_cfuns(env, NULL, (const BenderReg[]) {
        {"run-native", run_native},
        {"take-guards", take_guards},
        {"bad-resume", bad_resume},
        {NULL, NULL}
    });
}
