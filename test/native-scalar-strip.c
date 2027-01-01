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
static enum { NO_SUSPEND, AT_LAST_CREDIT, AFTER_FULL_STRIP } inject_suspend;
static int injected, rejected;
static int progression;

static void count_consume(const BenderNativePollView *view, int32_t n) {
    assert(n >= 0 && n <= 128);
    consumed += (unsigned)n;
    bender_native_poll_consume_visible(view, n);
    if (inject_suspend == AFTER_FULL_STRIP) {
        /* First strip, with another body to run. No more strip charges are
         * allowed before the generic latch reports this external interrupt. */
        assert(!injected && n == 128 && *view->quantum && *view->remaining > 1);
        bender_interpreter_interrupt(&bender_vm);
        injected = 1;
    } else if (inject_suspend == AT_LAST_CREDIT && !injected && bender_vm.quantum_remaining == 1) {
        bender_interpreter_interrupt(&bender_vm);
        injected = 1;
    }
}

static int check_room(const BenderNativePollView *view, int32_t n) {
    int room = bender_native_poll_room_visible(view, n);
    if (inject_suspend == AFTER_FULL_STRIP && injected) {
        assert(!rejected && n > 0 && *view->remaining > n && !room);
        rejected = 1;
    }
    return room;
}

#define bender_native_poll_consume_visible count_consume
#define bender_native_poll_room_visible check_room
#include NATIVE_EXECUTOR_C
#undef bender_native_poll_room_visible
#undef bender_native_poll_consume_visible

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
    uint64_t expected_div_exits = bender_vm.native_exit_opcodes[JOP_DIVIDE];
    for (unsigned resumes = 0; ; ++resumes) {
        assert(resumes < 4000);
        Bender expected, actual;
        fn->def->native_code = NULL;
        /* A 129-credit interpreter slice stops at the first original latch
         * after the full strip, exactly where the external suspend is due. */
        int ref_budget = inject_suspend == AFTER_FULL_STRIP ? 129 : budget;
        bender_vm.quantum = budget != 0;
        bender_vm.quantum_inherit = ref_budget;
        BenderSignal signal = bender_continue(vm, bender_wrap_nil(), &expected);
        int32_t remaining = bender_vm.quantum_remaining;
        bender_gcroot(expected);

        assert(bender_native_register(fn, progression ? &SEQ_CODE : &STRIP_CODE));
        bender_vm.quantum = budget != 0;
        bender_vm.quantum_inherit = budget;
        assert(signal == bender_continue(native, bender_wrap_nil(), &actual));
        if (inject_suspend != NO_SUSPEND) {
            /* Same edge and slot bits as the reference quantum interrupt,
             * but auto_suspend short-circuits its final decrement. */
            assert(!resumes && injected && signal == BENDER_SIGNAL_INTERRUPT && remaining == 0);
            assert(budget - bender_vm.quantum_remaining == ref_budget - remaining - 1);
            if (inject_suspend == AFTER_FULL_STRIP) {
                assert(rejected && consumed - initial == 128);
                uint32_t latch = *bender_fiber_frame(vm)->pc;
                assert((latch & 0xff) == JOP_JUMP && (int32_t)latch < 0);
                /* AI-authored (Phase 3b): the generic body divides natively
                 * (tools/native-exact-divide.ben), so no divide exit at all. */
                assert(bender_vm.native_exit_opcodes[JOP_DIVIDE] == expected_div_exits);
            }
            bender_interpreter_interrupt_handled(&bender_vm);
            inject_suspend = NO_SUSPEND;
        } else {
            assert(remaining == bender_vm.quantum_remaining);
        }
        same_value(expected, actual);
        bender_gcunroot(expected);
        if (budget == 1) {
            assert(!resumes && signal == BENDER_SIGNAL_INTERRUPT && remaining == 0);
            assert(consumed == initial); /* The sole edge was polled individually. */
            budget = 200; /* Let the retried latch retire on the next resume. */
        }
        if (signal != BENDER_SIGNAL_INTERRUPT) {
            assert(signal == BENDER_SIGNAL_OK || (!expect_strip && signal == BENDER_SIGNAL_ERROR));
            break;
        }

        assert(vm->frame == native->frame && vm->stacktop == native->stacktop);
        assert(bender_fiber_frame(vm)->pc == bender_fiber_frame(native)->pc);
        for (int i = 0; i < fn->def->slotcount; ++i)
            same_value(vm->data[vm->frame + i], native->data[native->frame + i]);
    }
    assert((consumed > initial) == expect_strip);
    if (expect_strip) assert(bender_vm.native_exit_opcodes[JOP_DIVIDE] == expected_div_exits);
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
        inject_suspend = AT_LAST_CREDIT;
        replay(bender_unwrap_function(fn), args, 7, 1);
        assert(injected && !inject_suspend);
        replay(bender_unwrap_function(fn), args, 1, 1);
        Bender long_args[] = {bender_wrap_integer(1), bender_wrap_integer(513),
                              bender_wrap_number(-0.75)};
        injected = 0;
        inject_suspend = AFTER_FULL_STRIP;
        replay(bender_unwrap_function(fn), long_args, 200, 1);
        assert(rejected && !inject_suspend);
    }
    if (!fesetround(FE_DOWNWARD)) {
        args[2] = bender_wrap_number(0);
        replay(bender_unwrap_function(fn), args, 0, 0);
        assert(!fesetround(FE_TONEAREST));
    }
    /* Exercise the exact sum, zero trips, and fallback on inexact seeds.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    assert(bender_resolve(env, bender_csymbol("strip-progression"), &fn));
    progression = 1;
    const double seeds[] = {-0.0, 0, -1, -0x1p52, 0x1p52, 0x1p53, 0.25, 0x1p-1074, 0x1.1p52};
    const int stops[] = {1, 2, 128, 129, 130, 518, 1048576};
    for (size_t b = 0; b < sizeof(budgets) / sizeof(*budgets); ++b)
        for (size_t c = 0; c < sizeof(stops) / sizeof(*stops); ++c)
            for (size_t s = 0; s < sizeof(seeds) / sizeof(*seeds); ++s) {
                Bender inputs[] = {bender_wrap_integer(stops[c] > 1000 ? 1048317 : 1),
                                   bender_wrap_integer(stops[c]), bender_wrap_number(seeds[s])};
                replay(bender_unwrap_function(fn), inputs, budgets[b], supported && stops[c] > 1);
            }
    if (supported) {
        Bender inputs[] = {bender_wrap_integer(1), bender_wrap_integer(513), bender_wrap_number(-3)};
        injected = rejected = 0;
        inject_suspend = AFTER_FULL_STRIP;
        replay(bender_unwrap_function(fn), inputs, 200, 1);
        assert(rejected && !inject_suspend);
    }
    puts("scalar-strip replay: original PCs, slot bits, results and poll budget matched");
    bender_deinit();
    return 0;
}
