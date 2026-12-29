/* AI-authored ARM64 copy JIT interrupt and guard witness. The injection
 * hook is compiled into this test launcher only. */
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
enum { CALL_PC = 2, PUT_PC = 3, LATCH_PC = 5, FIRST = 1, NATIVE_FIRST = FIRST + 1, END = 7 };

typedef enum {
    NO_REFUSAL, PENDING_ARGUMENT, NO_STACK_ROOM, GC_DUE, LIVE_BREAKPOINT,
    RESUME_NO_USEVAL, LIVE_SANDBOX, EXPIRED_CREDIT, TAGGED_SOURCE, INFINITE_DESTINATION,
#ifdef BENDER_NATIVE_EXECUTORS
    PENDING_AOT,
#endif
    VM_SANDBOX, VM_BREAKPOINT, VM_AOT
} Refusal;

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
static Refusal refusal;
static unsigned loop_calls, machine_checks;

void bender_array_copy_test_hook(const uint32_t *head, BenderFiber *fiber, Bender *slots,
                                 unsigned trips) {
    ++machine_checks;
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

static void assert_unchanged(const uint32_t *head, unsigned distance, unsigned slots, Bender *frame) {
    BenderFiber *fiber = bender_vm.fiber;
    int32_t base = fiber->frame, top = fiber->stacktop, start = fiber->stackstart;
    int32_t flags = fiber->flags, credits = bender_vm.quantum_remaining;
    uint32_t *pc = bender_fiber_frame(fiber)->pc;
    size_t pressure = bender_vm.next_collection;
    uint32_t gc_cycle = bender_vm.gc_visit_cycle;
    uint64_t entries = AJ_READ(aj_array_copy_entries), iterations = AJ_READ(aj_array_copy_iterations);
    int fp_status = fetestexcept(FE_ALL_EXCEPT);
    unsigned checks = machine_checks;
    Bender before[TEMPORARY + 1], contents[2][END + 1];
    BenderArray *arrays[] = {bender_unwrap_array(frame[SOURCE]), bender_unwrap_array(frame[DESTINATION])};
    Bender *backing[] = {arrays[0]->data, arrays[1]->data};
    assert(slots == CONDITION + 1 || slots == TEMPORARY + 1);
    memcpy(before, frame, slots * sizeof(*frame));
    for (unsigned i = 0; i < 2; ++i) {
        assert(arrays[i]->count == END + 1);
        memcpy(contents[i], backing[i], sizeof contents[i]);
    }

    assert(aj_loop(head, distance, slots, frame) == 0);
    int expired_at_entry = refusal == EXPIRED_CREDIT && before[INDEX].u64 != bender_wrap_integer(END).u64;
    assert(machine_checks == checks + (unsigned)expired_at_entry);
    assert(AJ_READ(aj_array_copy_entries) == entries && AJ_READ(aj_array_copy_iterations) == iterations);
    assert(fiber == bender_vm.fiber && fiber->frame == base && fiber->data + base == frame);
    assert(fiber->flags == flags && fiber->stacktop == top && fiber->stackstart == start);
    assert(bender_fiber_frame(fiber)->pc == pc && bender_vm.quantum_remaining == credits);
    assert(bender_vm.next_collection == pressure && bender_vm.gc_visit_cycle == gc_cycle);
    assert(fetestexcept(FE_ALL_EXCEPT) == fp_status);
    assert(!memcmp(before, frame, slots * sizeof(*frame)));
    for (unsigned i = 0; i < 2; ++i) {
        assert(arrays[i]->count == END + 1 && arrays[i]->data == backing[i]);
        assert(!memcmp(contents[i], backing[i], sizeof contents[i]));
    }
}

/* Inject after the original latch poll, while the real frame is current.
 * Restore the conditions before dispatch so the VM can finish this copy. */
static void probe_refusal(const uint32_t *head, unsigned distance, unsigned slots, Bender *frame) {
    BenderFiber *fiber = bender_vm.fiber;
    assert(fiber && fiber->data + fiber->frame == frame && fiber->stacktop == fiber->stackstart);
    BenderFuncDef *def = bender_fiber_frame(fiber)->func->def;
    assert(head == def->bytecode && distance == LATCH_PC);
    assert(!bender_native_gc_due());
    int32_t top = fiber->stacktop, maxstack = fiber->maxstack, flags = fiber->flags;
    int32_t quantum = bender_vm.quantum, credits = bender_vm.quantum_remaining;
    uint32_t put = def->bytecode[PUT_PC], sandbox = bender_vm.sandbox_flags;
    size_t pressure = bender_vm.next_collection;
#ifdef BENDER_NATIVE_EXECUTORS
    int gate = bender_vm.native_gate;
    uint32_t generation = def->native_attach_gen;
#endif
    Bender pending = bender_wrap_integer(900);
    switch (refusal) {
        case PENDING_ARGUMENT:
            assert(top < fiber->capacity && top + 1 < fiber->maxstack);
            bender_fiber_push(fiber, pending);
            break;
        case NO_STACK_ROOM: fiber->maxstack = top; break;
        case GC_DUE:
            bender_vm.next_collection = SIZE_MAX;
            assert(bender_native_gc_due());
            break;
        /* The VM was already past its shape screen. Restore the word
         * before redispatch; the debugger case below leaves it installed. */
        case LIVE_BREAKPOINT: def->bytecode[PUT_PC] |= 0x80u; break;
        case RESUME_NO_USEVAL: fiber->flags |= BENDER_FIBER_RESUME_NO_USEVAL; break;
        case LIVE_SANDBOX: bender_vm.sandbox_flags |= BENDER_SANDBOX_FS_WRITE; break;
        case EXPIRED_CREDIT:
            bender_vm.quantum = 1;
            bender_vm.quantum_remaining = 0;
            break;
#ifdef BENDER_NATIVE_EXECUTORS
        case PENDING_AOT:
            assert(!def->native_code);
            /* Model the live generation mismatch without publishing code
             * or leaving a lazy attach pending in the surrounding VM. */
            bender_vm.native_gate = 1;
            def->native_attach_gen = bender_native_registry_generation() ^ 1u;
            break;
#endif
        case TAGGED_SOURCE:
        case INFINITE_DESTINATION: break; /* Installed in the input arrays. */
        default: assert(0);
    }
    assert_unchanged(head, distance, slots, frame);
    if (refusal == PENDING_ARGUMENT) assert(fiber->data[top].u64 == pending.u64);
    fiber->stacktop = top;
    fiber->maxstack = maxstack;
    fiber->flags = flags;
    bender_vm.quantum = quantum;
    bender_vm.quantum_remaining = credits;
    def->bytecode[PUT_PC] = put;
    bender_vm.sandbox_flags = sandbox;
    bender_vm.next_collection = pressure;
#ifdef BENDER_NATIVE_EXECUTORS
    bender_vm.native_gate = gate;
    def->native_attach_gen = generation;
#endif
}

/* Zero completed copies leave the entry counters unchanged. Check the native
 * poll exit itself as well, so a VM fallback cannot satisfy those cases. */
static int observe_loop(const uint32_t *head, unsigned distance, unsigned slots, Bender *frame) {
    ++loop_calls;
    if (refusal != NO_REFUSAL) {
        probe_refusal(head, distance, slots, frame);
        return 0;
    }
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

static void copy_result(BenderFunction *fn, Refusal kind, Bender out[END + 1]) {
    BenderFiber *fiber = fresh(fn, END);
    Bender *slots = fiber->data + fiber->frame;
    Bender src = slots[SOURCE], dst = slots[DESTINATION];
    /* Poison the last candidate, so a prefix-only check would retire
     * an earlier copy before seeing the value that requires VM fallback. */
    if (kind == TAGGED_SOURCE) bender_putindex(src, END - 1, bender_wrap_true());
    if (kind == INFINITE_DESTINATION)
        bender_putindex(dst, END - 1, (Bender){.u64 = UINT64_C(0x7ff0000000000000)});
    bender_collect();

    Bender result, nil = bender_wrap_nil();
    uint32_t sandbox = bender_vm.sandbox_flags;
    if (kind == VM_SANDBOX) bender_vm.sandbox_flags |= BENDER_SANDBOX_FS_WRITE;
    if (kind == VM_BREAKPOINT) {
        bender_debug_break(fn->def, PUT_PC);
        for (int i = FIRST; i < END; ++i) {
            assert(bender_continue(fiber, nil, &result) == BENDER_SIGNAL_DEBUG);
            assert(result.u64 == nil.u64);
            assert(bender_fiber_frame(fiber)->pc == fn->def->bytecode + PUT_PC);
            assert(fiber->data[fiber->frame + INDEX].u64 == bender_wrap_integer(i).u64);
            assert(bender_unwrap_array(dst)->data[i].u64 == destination_value(i).u64);
        }
    }
    assert(bender_continue(fiber, nil, &result) == BENDER_SIGNAL_OK);
    if (kind == VM_BREAKPOINT) bender_debug_unbreak(fn->def, PUT_PC);
    bender_vm.sandbox_flags = sandbox;

    assert(result.u64 == dst.u64 && bender_unwrap_array(result)->count == END + 1);
    memcpy(out, bender_unwrap_array(result)->data, (END + 1) * sizeof(*out));
    bender_gcunroot(bender_wrap_fiber(fiber));
}

#ifdef BENDER_NATIVE_EXECUTORS
static unsigned aot_entries;
static int linked_witness;

/* AI-authored: leave the first iteration to the VM, then exercise exactly
 * the same interrupt, parked-frame, GC and post-resume oracle as the VM
 * backedge test. Leave the final latch to ordinary dispatch. */
static BenderNativeStep linked_batch(BenderFiber *fiber, BenderFuncDef *def, uint32_t **pc) {
    Bender *s = fiber->data + fiber->frame;
    if (!active || active->fiber != fiber || s[INDEX].u64 != bender_wrap_integer(NATIVE_FIRST).u64)
        return BENDER_NATIVE_VM;
    assert(!aj_loop(*pc, LATCH_PC, def->slotcount, s)); /* VM entry still refuses AOT. */
    assert(!bender_native_jit_copy(fiber, def, s, -1));
    assert(!bender_native_jit_copy(fiber, def, s, 1));
    assert(!bender_native_jit_copy(fiber, def, s + 1, 0));
    def->bytecode[PUT_PC] ^= 0x80;
    assert(!bender_native_jit_copy(fiber, def, s, 0));
    def->bytecode[PUT_PC] ^= 0x80;
    assert(!active->injected);
    int advance = bender_native_jit_copy(fiber, def, s, 0);
    assert(advance == LATCH_PC || advance == -CALL_PC || advance == -LATCH_PC);
    active->advance = advance;
    *pc += advance < 0 ? -advance : advance;
    return advance < 0 ? BENDER_NATIVE_INTERRUPT : BENDER_NATIVE_VM;
}

static BenderNativeStep aot_loop_head(BenderFiber *fiber, BenderFuncDef *def, uint32_t **pc) {
    assert(fiber == bender_vm.fiber && *pc == def->bytecode);
    if (linked_witness) return linked_batch(fiber, def, pc);
    assert(fiber->data[fiber->frame + INDEX].u64 == bender_wrap_integer(FIRST + (int)aot_entries).u64);
    ++aot_entries;
    return BENDER_NATIVE_VM;
}

static void attach_aot(BenderFunction *fn) {
    static BenderNativeCode descriptors[2];
    static uint32_t words[2][LATCH_PC + 2];
    static const uint64_t at_head = 1;
    BenderFuncDef *def = fn->def;
    unsigned id = (unsigned)def->slotcount - (CONDITION + 1);
    assert(id < 2 && def->bytecode_length == LATCH_PC + 2);
    memcpy(words[id], def->bytecode, sizeof words[id]);
    descriptors[id] = (BenderNativeCode){
        .execute = aot_loop_head, .words = words[id], .region_mask = &at_head,
        .length = def->bytecode_length, .slotcount = def->slotcount,
        .arity = def->arity, .min_arity = def->min_arity, .max_arity = def->max_arity,
        .flags = def->flags, .region_mask_words = 1,
    };
    aot_entries = 0;
    assert(bender_native_register(fn, &descriptors[id]));
}
#endif

static void check_refusal(BenderFunction *fn, Refusal kind) {
    Bender expected[END + 1], actual[END + 1];
    bender_vm.auto_jit_loop = NULL;
    copy_result(fn, kind, expected);
    bender_vm.auto_jit_loop = observe_loop;

    unsigned calls = loop_calls;
    uint64_t entries = AJ_READ(aj_array_copy_entries), iterations = AJ_READ(aj_array_copy_iterations);
#ifdef BENDER_NATIVE_EXECUTORS
    int native_possible = bender_vm.native_possible, native_gate = bender_vm.native_gate;
    if (kind == VM_AOT) attach_aot(fn);
#endif
    /* VM policy cases must never reach the observer. The others must call
     * the real JIT hook at every latch of the warmed loop. */
    int live_guard = kind < VM_SANDBOX;
    if (live_guard) refusal = kind;
    copy_result(fn, kind, actual);
    refusal = NO_REFUSAL;
    assert(loop_calls == calls + (live_guard ? END - FIRST : 0));
    assert(AJ_READ(aj_array_copy_entries) == entries && AJ_READ(aj_array_copy_iterations) == iterations);
    assert(!memcmp(actual, expected, sizeof actual));
#ifdef BENDER_NATIVE_EXECUTORS
    if (kind == VM_AOT) {
        assert(aot_entries == END - FIRST + 1);
        bender_vm.native_possible = native_possible;
        bender_vm.native_gate = native_gate;
    }
#endif
}

int main(void) {
    static const Scenario scenarios[] = {
        {1, 0, CALL_PC, 0},                         /* first CALL */
        {2, 0, LATCH_PC, 1},                        /* first latch */
        {3, 0, CALL_PC, 1},                         /* second CALL */
        {3, 1, CALL_PC, 0},                         /* auto_suspend wins over quantum */
        {2 * (END - NATIVE_FIRST), 0, LATCH_PC, END - NATIVE_FIRST},
    };
    static const Refusal refusals[] = {
        PENDING_ARGUMENT, NO_STACK_ROOM, GC_DUE, LIVE_BREAKPOINT, RESUME_NO_USEVAL,
        LIVE_SANDBOX, EXPIRED_CREDIT, TAGGED_SOURCE, INFINITE_DESTINATION,
#ifdef BENDER_NATIVE_EXECUTORS
        PENDING_AOT,
#endif
        VM_SANDBOX, VM_BREAKPOINT,
#ifdef BENDER_NATIVE_EXECUTORS
        VM_AOT, /* Register last; the descriptor stays attached. */
#endif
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
        for (size_t i = 0; i < sizeof refusals / sizeof *refusals; ++i)
            check_refusal(fn, refusals[i]);
#ifdef BENDER_NATIVE_EXECUTORS
        linked_witness = 1;
        int gate = bender_vm.native_gate, possible = bender_vm.native_possible;
        bender_vm.native_gate = bender_vm.native_possible = 1;
        for (size_t i = 0; i < sizeof scenarios / sizeof *scenarios; ++i) {
            uint64_t entries = AJ_READ(aj_linked_copy_entries);
            uint64_t copies = AJ_READ(aj_linked_copy_iterations);
            check_interrupt(fn, temp, &scenarios[i]);
            assert(AJ_READ(aj_linked_copy_entries) == entries + (scenarios[i].completed != 0));
            assert(AJ_READ(aj_linked_copy_iterations) == copies + scenarios[i].completed);
        }
        bender_vm.native_gate = gate;
        bender_vm.native_possible = possible;
        linked_witness = 0;
#endif
        bender_gcunroot(bender_wrap_function(fn));
    }
    bender_deinit();
    puts("array copy JIT interrupt boundary and guards: ok");
    return 0;
}
