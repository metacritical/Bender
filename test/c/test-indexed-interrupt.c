/* AI-authored deterministic interrupt-boundary witness for indexed JIT.
 * The optional hook is compiled into this test launcher only. */
#define BENDER_JIT_LOOP_PROBE 1
#define BENDER_JIT_INDEXED_TEST_HOOKS 1
#include "../../src/core/state.h"
#include "../../src/core/fiber.h"
#include <bender-auto-jit.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BENDER_AUTO_JIT_MAC)
#error "indexed JIT interrupt witness needs macOS ARM64 Clang"
#endif

static int injection, injected;
static double before_index;
static unsigned chunk_count;
static int32_t before_remaining;
static Bender before[9];

void bender_indexed_test_hook(int stage, BenderFiber *fiber, Bender *frame, unsigned count) {
    (void)fiber;
    if (injection != stage || injected || !count) return;
    injected = 1;
    before_index = bender_unwrap_number(frame[3]);
    chunk_count = count;
    before_remaining = bender_vm.quantum_remaining;
    memcpy(before, frame, sizeof before);
    bender_interpreter_interrupt(NULL);
}

static Bender lookup(BenderTable *env, const char *name) {
    Bender value;
    assert(bender_resolve(env, bender_csymbol(name), &value));
    return value;
}

static BenderFiber *fresh(BenderFunction *fn, Bender data) {
    Bender args[] = {bender_wrap_number(801), data, bender_wrap_number(3),
                     bender_wrap_number(0), bender_wrap_number(0)};
    BenderFiber *fiber = bender_fiber(fn, 64, 5, args);
    bender_gcroot(bender_wrap_fiber(fiber));
    return fiber;
}

static void verify_chunk(Bender *frame) {
    double row = bender_unwrap_number(before[2]);
    double index = bender_unwrap_number(before[3]);
    double sum = bender_unwrap_number(before[4]);
    BenderArray *array = bender_unwrap_array(before[1]);
    for (unsigned i = 0; i < chunk_count; ++i) {
        volatile double t = row + index;
        volatile double next = t + 1;
        volatile double product = t * next;
        volatile double half = product / 2;
        volatile double offset = half + row;
        volatile double denominator = offset + 1;
        volatile double value = 1.0 / denominator;
        Bender item = array->data[(int)index];
        volatile double term = value * bender_unwrap_number(item);
        sum += term;
        index += 1;
        before[6] = item;
        before[7] = bender_wrap_number(value);
        before[8] = bender_wrap_number(term);
    }
    before[3] = bender_wrap_number(index);
    before[4] = bender_wrap_number(sum);
    before[5] = bender_wrap_true();
    assert(!memcmp(before, frame, sizeof before));
}

int main(int argc, char **argv) {
    assert(argc == 3);
    int requested = atoi(argv[1]);
    int quantum = atoi(argv[2]);
    assert(requested >= 1 && requested <= 3);
    assert(quantum == 0 || quantum == 10000);
    assert(!setenv("BENDER_JIT_LOOPS", "1", 1));
    assert(!setenv("BENDER_JIT_INDEXED", "1", 1));
    assert(!setenv("BENDER_JIT_REPORT", "1", 1));
    assert(!setenv("BENDER_NO_PROFILE", "1", 1));
    bender_init();
    bender_auto_jit_start();
    bender_vm.quantum = 0;
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender result;
    assert(!bender_dostring(env,
        "(dofile \"test/fixtures/direct-jit-indexed-interrupt.ben\" :env (curenv))",
        "indexed-interrupt", &result));
    BenderFunction *fn = bender_unwrap_function(lookup(env, "ordinary"));
    Bender data = lookup(env, "data");

    /* Prewarm the immutable plan for the already-published cases. The cold
     * second-reservation check (stage 2) must instead hit its initial build. */
    if (requested != 2) {
        BenderFiber *warm = fresh(fn, data);
        int status = bender_continue(warm, bender_wrap_nil(), &result);
        if (status != BENDER_SIGNAL_OK) {
            fprintf(stderr, "warm status=%d result=%s\n", status, bender_description(result));
            bender_stacktrace(warm, result);
        }
        assert(status == BENDER_SIGNAL_OK);
        assert(aj_indexed_entries > 0);
        bender_gcunroot(bender_wrap_fiber(warm));
    }
    injection = requested;
    BenderFiber *fiber = fresh(fn, data);
    unsigned long long entries = aj_indexed_entries;
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = quantum;
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_inherit = quantum;
    /* A fresh VM resume grants a bounded quantum; a cold plan can take
     * several scheduler slices to reach its admission threshold. */
    unsigned slices = 0;
    do {
        assert(++slices <= 32);
        assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_INTERRUPT);
    } while (!injected);
    assert(injected && chunk_count > 0);
    if (quantum) assert(before_remaining > 200);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    double stopped = bender_unwrap_number(fiber->data[fiber->frame + 3]);
    if (injection == 3) {
        assert(aj_indexed_entries == entries + 1);
        assert(frame->pc - fn->def->bytecode == 9);
        assert(stopped == before_index + chunk_count);
        assert(fiber->stacktop == fiber->stackstart);
        verify_chunk(fiber->data + fiber->frame);
        if (quantum) assert(bender_vm.quantum_remaining == before_remaining - (int32_t)(3 * chunk_count - 1));
    } else {
        assert(aj_indexed_entries == entries);
        assert(frame->pc - fn->def->bytecode == 4);
        assert(stopped == before_index);
        assert(fiber->stacktop - fiber->stackstart == 2);
        if (quantum) assert(bender_vm.quantum_remaining == before_remaining);
    }
    bender_interpreter_interrupt_handled(NULL);
    /* The next element was not read by the chunk. Change it while parked,
     * force GC, and verify the eventual result against a VM-only run. */
    bender_putindex(data, (int32_t)stopped, bender_wrap_number(7));
    bender_collect();
    injection = 0;
    bender_vm.quantum = 0;
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    if (requested == 2) assert(aj_indexed_entries > entries);
    Bender indexed_result = result;
    bender_vm.auto_jit_loop = NULL;
    BenderFiber *oracle = fresh(fn, data);
    assert(bender_continue(oracle, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(indexed_result.u64 == result.u64);
    bender_gcunroot(bender_wrap_fiber(oracle));
    bender_gcunroot(bender_wrap_fiber(fiber));
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    puts("indexed JIT interrupt boundary: ok");
    return 0;
}
