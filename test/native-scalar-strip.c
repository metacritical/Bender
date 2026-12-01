/* AI-authored original-PC and frame-state replay against the interpreter. */
#include "state.h"
#include "fiber.h"
#include <bender-native-poll.h>
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned consumed;
static int inject_suspend, injected;

static void count_consume(int32_t n) {
    assert(n >= 0 && n <= 128);
    consumed += (unsigned)n;
    bender_native_poll_consume(n);
    if (inject_suspend && !injected && bender_vm.quantum_remaining == 1) {
        bender_interpreter_interrupt(&bender_vm);
        injected = 1;
    }
}

#define bender_native_poll_consume count_consume
#include NATIVE_EXECUTOR_C
#undef bender_native_poll_consume

static void same_value(Bender left, Bender right) {
    assert(bender_type(left) == bender_type(right));
    if (bender_checktype(left, BENDER_NUMBER)) {
        double x = bender_unwrap_number(left);
        double y = bender_unwrap_number(right);
        assert(!memcmp(&x, &y, sizeof(x)));
    } else {
        assert(bender_equals(left, right));
    }
}

static void replay(BenderFunction *fn, Bender *args, int budget, int expect_strip) {
    BenderFiber *vm = bender_fiber(fn, 64, 3, args);
    bender_gcroot(bender_wrap_fiber(vm));
    BenderFiber *native = bender_fiber(fn, 64, 3, args);
    bender_gcroot(bender_wrap_fiber(native));

    unsigned initial = consumed;
    uint64_t initial_div_exits = bender_vm.native_exit_opcodes[JOP_DIVIDE];
    for (unsigned resumes = 0; ; ++resumes) {
        assert(resumes < 4000);
        Bender expected, actual;
        fn->def->native_code = NULL;
        bender_vm.quantum = budget != 0;
        bender_vm.quantum_inherit = budget;
        BenderSignal signal = bender_continue(vm, bender_wrap_nil(), &expected);
        int32_t remaining = bender_vm.quantum_remaining;
        bender_gcroot(expected);

        assert(bender_native_register(fn, &STRIP_CODE));
        bender_vm.quantum = budget != 0;
        bender_vm.quantum_inherit = budget;
        assert(signal == bender_continue(native, bender_wrap_nil(), &actual));
        if (injected && inject_suspend) {
            /* Same edge and slot bits as the reference quantum interrupt,
             * but auto_suspend short-circuits its final decrement. */
            assert(signal == BENDER_SIGNAL_INTERRUPT && remaining == 0);
            assert(bender_vm.quantum_remaining == 1);
            bender_interpreter_interrupt_handled(&bender_vm);
            inject_suspend = 0;
        } else {
            assert(remaining == bender_vm.quantum_remaining);
        }
        same_value(expected, actual);
        bender_gcunroot(expected);
        if (signal != BENDER_SIGNAL_INTERRUPT) {
            assert(signal == BENDER_SIGNAL_OK || signal == BENDER_SIGNAL_ERROR);
            break;
        }

        assert(vm->frame == native->frame && vm->stacktop == native->stacktop);
        assert(bender_fiber_frame(vm)->pc == bender_fiber_frame(native)->pc);
        for (int i = 0; i < fn->def->slotcount; ++i)
            same_value(vm->data[vm->frame + i], native->data[native->frame + i]);
    }
    assert((consumed > initial) == expect_strip);
    /* Even the final body before a budget interrupt must stay native.
     * The original latch, frame and remaining count were checked above. */
    if (expect_strip) assert(bender_vm.native_exit_opcodes[JOP_DIVIDE] == initial_div_exits);
    bender_gcunroot(bender_wrap_fiber(native));
    bender_gcunroot(bender_wrap_fiber(vm));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    FILE *fp = fopen(argv[1], "rb");
    assert(fp);
    char text[4096];
    size_t size = fread(text, 1, sizeof(text) - 1, fp);
    assert(feof(fp) && !ferror(fp));
    fclose(fp);
    text[size] = '\0';
    assert(!bender_dostring(env, text, argv[1], NULL));
    Bender fn;
    assert(bender_resolve(env, bender_csymbol("strip-sum"), &fn));

    int supported = 0;
#if defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__)) && FLT_EVAL_METHOD == 0
    BenderNativePollView view = {0};
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    supported = !fpcr && bender_native_poll_view(1u, sizeof(view), &view);
#endif
    const int budgets[] = {0, 2, 7, 128, 129, 130, 200};
    const double cases[][3] = {
        {1, 1, -0.0}, {1, 2, 0.0}, {1, 128, 0.0}, {1, 129, 0.0}, {1, 130, 0.0},
        {1, 513, -0.75}, {1048550, 1048576, 0.0},
        {1.5, 200, 0.0}, {1, 135, 0x1p101}, {-4, 150, 0.0},
    };
    for (size_t b = 0; b < sizeof(budgets) / sizeof(*budgets); ++b) {
        for (size_t c = 0; c < sizeof(cases) / sizeof(*cases); ++c) {
            Bender args[] = {bender_wrap_number(cases[c][0]), bender_wrap_number(cases[c][1]),
                             bender_wrap_number(cases[c][2])};
            double start = cases[c][0], stop = cases[c][1], seed = cases[c][2];
            int in_domain = start >= 1 && start == (int32_t)start && seed <= 0x1p100;
            replay(bender_unwrap_function(fn), args, budgets[b], supported && in_domain && start < stop);
        }
    }
    Bender args[] = {bender_wrap_integer(1), bender_wrap_integer(129), bender_cstringv("seed")};
    replay(bender_unwrap_function(fn), args, 0, 0);
    if (supported) {
        args[2] = bender_wrap_number(0);
        inject_suspend = 1;
        replay(bender_unwrap_function(fn), args, 7, 1);
        assert(injected && !inject_suspend);
    }
    if (!fesetround(FE_DOWNWARD)) {
        args[2] = bender_wrap_number(0);
        replay(bender_unwrap_function(fn), args, 0, 0);
        assert(!fesetround(FE_TONEAREST));
    }
    puts("scalar-strip replay: original PCs, slot bits, results and poll budget matched");
    bender_deinit();
    return 0;
}
