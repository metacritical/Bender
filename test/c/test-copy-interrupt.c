/* AI-authored ARM64 copy JIT interrupt witness. The injection hook is
 * compiled into this test launcher only. */
#define BENDER_JIT_LOOP_PROBE 1
#define BENDER_JIT_ARRAY_COPY_TEST_HOOKS 1
#include "../../src/core/state.h"
#include "../../src/core/fiber.h"
#include <bender-auto-jit.h>
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BENDER_AUTO_JIT_MAC) || defined(AJ_USE_C)
#error "array copy JIT interrupt witness needs macOS ARM64 Clang"
#endif

enum { SOURCE, DESTINATION, INDEX, BOUND, CONDITION, TEMPORARY };
enum { CALL_PC = 2, LATCH_PC = 5, FIRST = 1, NATIVE_FIRST = FIRST + 1, END = 7 };

typedef struct {
    int32_t credits;
    int external;
    int pc;
    int completed;
} Scenario;

typedef struct {
    BenderFiber *fiber;
    const Scenario *scenario;
    int injected;
    int advance;
} Injection;

static Injection *active;

void bender_array_copy_test_hook(const uint32_t *head, BenderFiber *fiber, Bender *slots,
                                 unsigned trips) {
    if (!active) return;
    assert(!active->injected && active->fiber == fiber);
    assert(head == bender_fiber_frame(fiber)->func->def->bytecode);
    assert(slots[INDEX].u64 == bender_wrap_integer(NATIVE_FIRST).u64);
    assert(trips == END - NATIVE_FIRST);
    assert(bender_vm.quantum && !bender_atomic_load_relaxed(&bender_vm.auto_suspend));
    active->injected = 1;
    bender_vm.quantum_remaining = active->scenario->credits;
    if (active->scenario->external) bender_interpreter_interrupt(NULL);
}

/* Zero completed copies leave the entry counters unchanged. Check the native
 * poll exit itself as well, so a VM fallback cannot satisfy those cases. */
static int observe_loop(const uint32_t *head, unsigned distance, unsigned slots, Bender *frame) {
    int advance = aj_loop(head, distance, slots, frame);
    if (active && active->injected) active->advance = advance;
    return advance;
}

#define WORD(op, a, b, c) ((op) | ((uint32_t)(a) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 24))

static BenderFunction *make_copy(unsigned temp) {
    const uint32_t words[] = {
        WORD(JOP_LESS_THAN, CONDITION, INDEX, BOUND),
        WORD(JOP_JUMP_IF_NOT, CONDITION, 5, 0),
        WORD(JOP_CALL_1, temp, SOURCE, INDEX),
        WORD(JOP_PUT, DESTINATION, INDEX, temp),
        WORD(JOP_ADD_IMMEDIATE, INDEX, INDEX, 1),
        JOP_JUMP | ((0u - 5u) << 8),
        WORD(JOP_RETURN, DESTINATION, 0, 0)
    };
    BenderFuncDef *def = bender_funcdef_alloc();
    def->arity = def->min_arity = def->max_arity = 4;
    def->slotcount = (int32_t)temp + 1;
    def->bytecode_length = sizeof words / sizeof *words;
    def->bytecode = bender_malloc(sizeof words);
    memcpy(def->bytecode, words, sizeof words);
    assert(!bender_verify(def));
    BenderFunction *fn = bender_thunk(def);
    bender_gcroot(bender_wrap_function(fn));
    return fn;
}

static Bender source_value(int i) {
    if (i == NATIVE_FIRST) return (Bender){.u64 = UINT64_C(0x8000000000000000)};
    if (i == NATIVE_FIRST + 1) return (Bender){.u64 = 1}; /* smallest subnormal */
    return bender_wrap_integer(10 + i);
}

static Bender destination_value(int i) {
    return bender_wrap_integer(-100 - i);
}

static BenderFiber *fresh(BenderFunction *fn, int end) {
    BenderArray *src = bender_array(end + 1);
    bender_gcroot(bender_wrap_array(src));
    BenderArray *dst = bender_array(end + 1);
    bender_gcroot(bender_wrap_array(dst));
    for (int i = 0; i <= end; ++i) {
        bender_array_push(src, source_value(i));
        bender_array_push(dst, destination_value(i));
    }
    Bender args[] = {bender_wrap_array(src), bender_wrap_array(dst),
                     bender_wrap_integer(FIRST), bender_wrap_integer(end)};
    BenderFiber *fiber = bender_fiber(fn, 64, 4, args);
    assert(fiber);
    bender_gcroot(bender_wrap_fiber(fiber));
    bender_gcunroot(args[SOURCE]);
    bender_gcunroot(args[DESTINATION]);
    return fiber;
}

static void prewarm(BenderFunction *fn) {
    BenderFiber *fiber = fresh(fn, AJ_HOT + END);
    bender_collect();
    uint64_t entries = AJ_READ(aj_array_copy_entries);
    Bender result;
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(AJ_READ(aj_array_copy_entries) > entries);
    bender_gcunroot(bender_wrap_fiber(fiber));
}

static void check_interrupt(BenderFunction *fn, unsigned temp, const Scenario *scenario) {
    BenderFiber *fiber = fresh(fn, END);
    Bender src = fiber->data[fiber->frame + SOURCE];
    Bender dst = fiber->data[fiber->frame + DESTINATION];
    bender_collect();

    uint64_t entries = AJ_READ(aj_array_copy_entries);
    uint64_t iterations = AJ_READ(aj_array_copy_iterations);
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_inherit = 10000; /* reach machine entry before injecting */
    Injection injection = {.fiber = fiber, .scenario = scenario};
    active = &injection;
    Bender result;
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_INTERRUPT);
    active = NULL;

    /* The last latch belongs to the VM and sees the last credit. */
    int final = scenario->completed == END - NATIVE_FIRST;
    assert(injection.injected && injection.advance == (final ? LATCH_PC : -scenario->pc));
    assert(bender_vm.quantum_remaining == (scenario->external ? scenario->credits : 0));
    assert(AJ_READ(aj_array_copy_entries) == entries + (scenario->completed != 0));
    assert(AJ_READ(aj_array_copy_iterations) == iterations + (uint64_t)scenario->completed);
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    assert(frame->func == fn && frame->pc == fn->def->bytecode + scenario->pc);
    assert(fiber->stacktop == fiber->stackstart);
    const int resume = BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    assert((fiber->flags & resume) == resume);

    int next = NATIVE_FIRST + scenario->completed;
    Bender *slots = fiber->data + fiber->frame;
    assert(slots[SOURCE].u64 == src.u64 && slots[DESTINATION].u64 == dst.u64);
    assert(slots[INDEX].u64 == bender_wrap_integer(next).u64);
    assert(slots[BOUND].u64 == bender_wrap_integer(END).u64);
    Bender last = source_value(next - 1);
    Bender truth = bender_wrap_true();
    Bender cond = (temp == CONDITION && scenario->pc == LATCH_PC) ? last : truth;
    assert(slots[CONDITION].u64 == cond.u64);
    if (temp != CONDITION) assert(slots[temp].u64 == last.u64);

    BenderArray *source = bender_unwrap_array(src);
    BenderArray *destination = bender_unwrap_array(dst);
    assert(source->count == END + 1 && destination->count == END + 1);
    for (int i = 0; i <= END; ++i) {
        Bender copied = source_value(i);
        Bender expected = (i >= FIRST && i < next) ? copied : destination_value(i);
        assert(source->data[i].u64 == copied.u64);
        assert(destination->data[i].u64 == expected.u64);
    }

    if (scenario->external) {
        bender_interpreter_interrupt_handled(NULL);
    } else {
        /* Run the identical function without the loop hook. The first
         * interpreted CALL and JMP consume two credits before JIT entry. */
        bender_vm.auto_jit_loop = NULL;
        BenderFiber *oracle = fresh(fn, END);
        bender_vm.quantum_inherit = scenario->credits + 2;
        assert(bender_continue(oracle, bender_wrap_nil(), &result) == BENDER_SIGNAL_INTERRUPT);
        assert(bender_vm.quantum_remaining == 0);
        assert(bender_fiber_frame(oracle)->pc == frame->pc);
        assert((oracle->flags & resume) == resume);
        Bender *expected = oracle->data + oracle->frame;
        for (unsigned i = INDEX; i <= temp; ++i) assert(expected[i].u64 == slots[i].u64);
        assert(!memcmp(bender_unwrap_array(expected[DESTINATION])->data, destination->data,
                       (END + 1) * sizeof(Bender)));
        bender_vm.auto_jit_loop = observe_loop;
        bender_gcunroot(bender_wrap_fiber(oracle));
    }
    bender_vm.quantum = 0;
    /* The first unread element must see the mutation. A changed destination
     * element just behind the park detects replay of an already retired PUT. */
    Bender unread = bender_wrap_integer(701);
    Bender retired = bender_wrap_integer(-702);
    bender_putindex(src, next, unread);
    bender_putindex(dst, next - 1, retired);
    bender_collect();
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(result.u64 == dst.u64);
    destination = bender_unwrap_array(result);
    assert(destination->count == END + 1);
    for (int i = 0; i <= END; ++i) {
        Bender expected = (i >= FIRST && i < END) ? source_value(i) : destination_value(i);
        if (i == next && next < END) expected = unread;
        if (i == next - 1) expected = retired;
        assert(destination->data[i].u64 == expected.u64);
    }
    bender_gcunroot(bender_wrap_fiber(fiber));
}

static void check_rounding_refusal(BenderFunction *fn) {
    BenderFiber *fiber = fresh(fn, END);
    bender_collect();
    uint64_t iterations = AJ_READ(aj_array_copy_iterations);
    int rounding = fegetround();
    assert(!fesetround(FE_DOWNWARD));
    Bender result;
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(fegetround() == FE_DOWNWARD && !fesetround(rounding));
    assert(AJ_READ(aj_array_copy_iterations) == iterations);
    for (int i = FIRST; i < END; ++i)
        assert(bender_unwrap_array(result)->data[i].u64 == source_value(i).u64);
    bender_gcunroot(bender_wrap_fiber(fiber));
}

int main(void) {
    static const Scenario scenarios[] = {
        {1, 0, CALL_PC, 0},                         /* first CALL */
        {2, 0, LATCH_PC, 1},                        /* first latch */
        {3, 0, CALL_PC, 1},                         /* second CALL */
        {3, 1, CALL_PC, 0},                         /* auto_suspend wins over quantum */
        {2 * (END - NATIVE_FIRST), 0, LATCH_PC, END - NATIVE_FIRST},
    };
    assert(!setenv("BENDER_JIT", "1", 1));
    assert(!setenv("BENDER_JIT_LOOPS", "1", 1));
    assert(!setenv("BENDER_JIT_ARRAY_COPY", "1", 1));
    assert(!setenv("BENDER_JIT_REPORT", "1", 1));
    assert(!setenv("BENDER_NO_PROFILE", "1", 1));
    assert(!setenv("BENDER_QUANTUM_REFILL", "0", 1));
    assert(!bender_init());
    bender_auto_jit_start();
    assert(bender_vm.auto_jit_loop == aj_loop);
    bender_vm.auto_jit_loop = observe_loop;
    bender_vm.quantum = 0;

    /* Exercise both separate slots and the compiler's reusable scratch slot. */
    for (unsigned temp = CONDITION; temp <= TEMPORARY; ++temp) {
        BenderFunction *fn = make_copy(temp);
        prewarm(fn);
        for (size_t i = 0; i < sizeof scenarios / sizeof *scenarios; ++i)
            check_interrupt(fn, temp, &scenarios[i]);
        check_rounding_refusal(fn);
        bender_gcunroot(bender_wrap_function(fn));
    }
    bender_deinit();
    puts("array copy JIT interrupt boundary: ok");
    return 0;
}
