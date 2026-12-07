/* AI-authored behavioral test for poll-view refusal and reuse by scalar strips. */
#include "state.h"
#include "fiber.h"
#include <bender-native-poll.h>
#include <assert.h>
#include <float.h>
#include <stdio.h>
#include <string.h>

enum { OUTER = 2, FULL = 3, WIDTH = 128, TAIL = 17, TRIPS = FULL * WIDTH + TAIL };
enum view_mode { COMPLETE, REJECTED, NO_SUSPEND, NO_QUANTUM, NO_REMAINING };
static enum view_mode mode;
static unsigned acquisitions, consumes;
static int crossing_limit;

static int acquire(uint32_t version, uint32_t size, BenderNativePollView *view) {
    ++acquisitions;
    if (!bender_native_poll_view(version, size, view)) return 0;
    switch (mode) {
        case COMPLETE: break;
        case REJECTED: return 0; /* Even complete pointers cannot override refusal. */
        case NO_SUSPEND: view->auto_suspend = NULL; break;
        case NO_QUANTUM: view->quantum = NULL; break;
        case NO_REMAINING: view->remaining = NULL; break;
    }
    return 1;
}

static void consume(const BenderNativePollView *view, int32_t n) {
    assert(mode == COMPLETE);
    if (crossing_limit) {
        assert(consumes == 0 && n == WIDTH);
    } else {
        /* Each inner loop's strip borrows one view for its three full strips and tail.
         * The executor's own polls share a separate cached view (bender_native_poll_cache_view),
         * borrowed at most once per invocation, so at most one acquisition on top. */
        unsigned strips = 1 + consumes / (FULL + 1);
        assert(acquisitions >= strips && acquisitions <= strips + 1);
        assert(n == (consumes % (FULL + 1) == FULL ? TAIL : WIDTH));
    }
    ++consumes;
    bender_native_poll_consume_visible(view, n);
}

#define bender_native_poll_view acquire
#define bender_native_poll_consume_visible consume
#include NATIVE_EXECUTOR_C
#undef bender_native_poll_consume_visible
#undef bender_native_poll_view

static void cross_limit(BenderTable *env, int supported) {
    enum { TOTAL = WIDTH + TAIL, BUDGET = WIDTH + 2 };
    Bender value;
    assert(bender_resolve(env, bender_csymbol("strip-cross-limit"), &value));
    BenderFunction *fn = bender_unwrap_function(value);
    Bender args[] = {bender_wrap_integer(1), bender_wrap_integer(1 + TOTAL),
                     bender_wrap_number(0x1p100)};
    BenderFiber *vm = bender_fiber(fn, 64, 3, args);
    bender_gcroot(bender_wrap_fiber(vm));
    BenderFiber *native = bender_fiber(fn, 64, 3, args);
    bender_gcroot(bender_wrap_fiber(native));

    mode = COMPLETE;
    crossing_limit = 1;
    acquisitions = consumes = 0;
    uint64_t before = bender_native_exit_stat(JOP_DIVIDE);
    for (int resume = 0; resume < 2; ++resume) {
        Bender expected, actual;
        fn->def->native_code = NULL;
        bender_vm.quantum = 1;
        bender_vm.quantum_inherit = BUDGET;
        BenderSignal signal = bender_continue(vm, bender_wrap_nil(), &expected);
        int32_t remaining = bender_vm.quantum_remaining;
        assert(bender_native_register(fn, &CROSS_CODE));
        bender_vm.quantum_inherit = BUDGET;
        assert(bender_continue(native, bender_wrap_nil(), &actual) == signal);
        assert(bender_vm.quantum_remaining == remaining);
        assert(consumes == (unsigned)supported);
        /* AI-authored (Phase 3b): the generic body divides natively
         * (tools/native-exact-divide.ben), so its iterations no longer show
         * up as divide exits; the strip itself is still counted by consumes. */
        uint64_t generic = bender_native_exit_stat(JOP_DIVIDE) - before;
        assert(generic == 0);
        if (!resume) {
            /* Interrupt two iterations after the first strip, in generic code. */
            assert(signal == BENDER_SIGNAL_INTERRUPT && remaining == 0);
            assert(bender_fiber_frame(vm)->pc == bender_fiber_frame(native)->pc);
            for (int i = 0; i < fn->def->slotcount; ++i)
                assert(bender_equals(vm->data[vm->frame + i], native->data[native->frame + i]));
        } else {
            assert(signal == BENDER_SIGNAL_OK);
            assert(bender_checktype(actual, BENDER_NUMBER) && bender_checktype(expected, BENDER_NUMBER));
            double x = bender_unwrap_number(actual), y = bender_unwrap_number(expected);
            assert(y > 0x1p100 && !memcmp(&x, &y, sizeof(x)));
        }
    }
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
    uint8_t text[4096];
    size_t size = fread(text, 1, sizeof(text), fp);
    assert(feof(fp) && !ferror(fp));
    fclose(fp);
    assert(!bender_dobytes(env, text, (int32_t)size, argv[1], NULL));
    Bender value;
    assert(bender_resolve(env, bender_csymbol("strip-sum"), &value));
    BenderFunction *fn = bender_unwrap_function(value);
    Bender args[] = {bender_wrap_integer(1), bender_wrap_integer(1 + TRIPS),
                     bender_wrap_number(-0.75)};
    Bender expected;
    bender_vm.quantum = bender_vm.quantum_inherit = 0;
    assert(!fn->def->native_code);
    assert(bender_pcall(fn, 3, args, &expected, NULL) == BENDER_SIGNAL_OK);
    assert(bender_checktype(expected, BENDER_NUMBER));
    assert(bender_native_register(fn, &STRIP_CODE));

    int can_attempt = 0;
#if defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__)) && FLT_EVAL_METHOD == 0
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    can_attempt = fpcr == 0;
#endif
    BenderNativePollView view = {0};
    int supported = can_attempt && bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,
                                                         sizeof(view), &view);
    for (mode = COMPLETE; mode <= NO_REMAINING; ++mode) {
        acquisitions = consumes = 0;
        uint64_t before = bender_native_exit_stat(JOP_DIVIDE);
        Bender actual;
        assert(bender_pcall(fn, 3, args, &actual, NULL) == BENDER_SIGNAL_OK);
        assert(bender_checktype(actual, BENDER_NUMBER));
        assert(bender_unwrap_number(actual) == bender_unwrap_number(expected));
        uint64_t fallbacks = bender_native_exit_stat(JOP_DIVIDE) - before;
        /* Phase 3b: generic-body iterations divide natively (no exits). */
        assert(fallbacks == 0);
        if (mode == COMPLETE && supported) {
            /* One strip view per inner loop plus the executor's single shared poll view. */
            assert(acquisitions == OUTER + 1 && consumes == OUTER * (FULL + 1));
        } else {
            assert((acquisitions > 0) == can_attempt);
            assert(consumes == 0);
        }
    }
    cross_limit(env, supported);
    puts(supported ? "scalar-strip views: refusal, multi-strip reuse and sum-limit fallback matched interpreter"
                   : "scalar-strip views: platform fallback matched interpreter");
    bender_deinit();
    return 0;
}
