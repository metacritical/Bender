/* AI-authored differential for original conditional and nested loop-array polls. */
#include "state.h"
#include "fiber.h"
#include "native_registry_internal.h"
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <bender-native-poll.h>
static unsigned requests, grants;
static int reject_view;
#if TEST_POLL_VIEW
static int request_view(uint32_t version, uint32_t size, BenderNativePollView *view) {
    assert(!view->auto_suspend && !view->quantum && !view->remaining);
    ++requests;
    if (reject_view) {
        /* A failed accessor can leave partial output. The caller must
         * disable the view even when the first field was already set. */
        view->auto_suspend = &bender_vm.auto_suspend;
        return 0;
    }
    int ok = bender_native_poll_view(version, size, view);
    if (ok) ++grants;
    return ok;
}
#define bender_native_poll_view request_view
#endif
#include "native.c"

#ifdef BENDER_NO_INTERPRETER_INTERRUPT
#error This regression requires interpreter interrupts.
#endif

enum { SCRATCH_SLOT = 9, SCRATCH_COUNT = 3 };

typedef struct {
    Bender vm[SCRATCH_COUNT], native[SCRATCH_COUNT];
} Scratch;

typedef struct {
    const char *name;
    const BenderNativeCode *code;
    const uint64_t *entries, *edges, *fallbacks;
    int arrays;
} Fixture;

typedef struct {
    int limit, split, budget, suspend, polls, pc, opcode, result;
} Scenario;

static BenderTable *load(BenderTable *env) {
    Bender value;
    assert(!bender_dostring(env, "(dofile \"test/wpo-layout-latches.ben\" :env (make-env))",
                            "wpo-layout-latches", &value));
    assert(bender_checktype(value, BENDER_TABLE));
    bender_gcroot(value);
    return bender_unwrap_table(value);
}

static BenderFunction *resolve(BenderTable *env, const char *name) {
    Bender value;
    assert(bender_resolve(env, bender_csymbol(name), &value) == BENDER_BINDING_DEF);
    assert(bender_checktype(value, BENDER_FUNCTION));
    return bender_unwrap_function(value);
}

static BenderFiber *spawn(BenderFunction *fn, const Bender *args) {
    BenderFiber *fiber = bender_fiber(fn, 1024, fn->def->arity, args);
    bender_gcroot(bender_wrap_fiber(fiber));
    return fiber;
}

static BenderSignal step(BenderFiber *fiber, Bender input, int budget, int suspend, Bender *out) {
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = budget;
    __atomic_store_n(&bender_vm.auto_suspend, suspend, __ATOMIC_RELAXED);
    BenderSignal signal = bender_continue(fiber, input, out);
    __atomic_store_n(&bender_vm.auto_suspend, 0, __ATOMIC_RELAXED);
    return signal;
}

static void compare_scalar(Bender a, Bender b) {
    if (bender_checktype(a, BENDER_NUMBER)) {
        assert(bender_checktype(b, BENDER_NUMBER));
        assert(bender_u64(a) == bender_u64(b));
    } else {
        assert(bender_equals(a, b));
    }
}

static void compare_parked(BenderFiber *vm, BenderFiber *native, const Scenario *scenario, int arrays,
                           const Scratch *scratch) {
    BenderStackFrame *vf = bender_fiber_frame(vm), *nf = bender_fiber_frame(native);
    assert(vf->pc == vf->func->def->bytecode + scenario->pc);
    assert(nf->pc == nf->func->def->bytecode + scenario->pc);
    assert((*vf->pc & 255u) == (unsigned)scenario->opcode);
    assert(*vf->pc == *nf->pc && vm->flags == native->flags);
    assert(vm->frame == native->frame && vm->stacktop == native->stacktop);
    assert(vm->stackstart == native->stackstart && vm->stackstart == vm->stacktop);
    const Bender *v = vm->data + vm->frame, *n = native->data + native->frame;
    BenderArray *vm_objects[3] = {NULL}, *native_objects[3] = {NULL};
    int aliases[3] = {0};
    for (int i = 0; i < vf->func->def->slotcount; ++i) {
        if (scratch && i >= SCRATCH_SLOT && i < SCRATCH_SLOT + SCRATCH_COUNT) continue;
        if (!bender_checktype(v[i], BENDER_ARRAY)) {
            compare_scalar(v[i], n[i]);
            continue;
        }
        assert(bender_checktype(n[i], BENDER_ARRAY));
        BenderArray *a = bender_unwrap_array(v[i]), *b = bender_unwrap_array(n[i]);
        /* The distinct widths identify each original birth in this fixture. */
        int width = a->count;
        assert(1 <= width && width <= arrays && b->count == width && a != b);
        assert(!vm_objects[width] || vm_objects[width] == a);
        assert(!native_objects[width] || native_objects[width] == b);
        vm_objects[width] = a;
        native_objects[width] = b;
        ++aliases[width];
        for (int j = 0; j < width; ++j)
            compare_scalar(a->data[j], b->data[j]);
    }
    for (int width = 1; width <= arrays; ++width)
        assert(aliases[width] == 2);
    if (scratch) {
        assert(!memcmp(v + SCRATCH_SLOT, scratch->vm, sizeof scratch->vm));
        assert(!memcmp(n + SCRATCH_SLOT, scratch->native, sizeof scratch->native));
        assert(!strcmp((const char *) bender_unwrap_string(v[SCRATCH_SLOT]), "loop-frame-root"));
        assert(!strcmp((const char *) bender_unwrap_string(n[SCRATCH_SLOT]), "loop-frame-root"));
    }
}

static void check(const Fixture *fixture, BenderFunction *oracle, BenderFunction *compiled,
                  const Scenario *scenario) {
    Bender args[] = {bender_wrap_integer(scenario->limit), bender_wrap_integer(10),
                     bender_wrap_integer(scenario->split)};
    BenderFiber *vm = spawn(oracle, args), *native = spawn(compiled, args);
    Bender a, b, nil = bender_wrap_nil();
    Scratch scratch;
    const Scratch *expected_scratch = NULL;
    if (fixture->arrays == 2) {
        assert(oracle->def->slotcount == SCRATCH_SLOT + SCRATCH_COUNT + 1);
        scratch.vm[0] = bender_cstringv("loop-frame-root");
        scratch.vm[1] = bender_wrap_number(-0.0);
#ifdef BENDER_NANBOX_64
        scratch.vm[2] = bender_nanbox_from_bits(UINT64_C(0x7ff0000000000042));
#else
        scratch.vm[2] = nil;
#endif
        memcpy(vm->data + vm->frame + SCRATCH_SLOT, scratch.vm, sizeof scratch.vm);
        memcpy(scratch.native, scratch.vm, sizeof scratch.vm);
        /* A distinct managed object prevents the oracle from rooting this one. */
        scratch.native[0] = bender_cstringv("loop-frame-root");
        memcpy(native->data + native->frame + SCRATCH_SLOT, scratch.native, sizeof scratch.native);
        expected_scratch = &scratch;
    }
    const int interrupted = scenario->pc >= 0;
    const int polls = interrupted ? (scenario->suspend ? 1 : scenario->budget) : scenario->polls;
    const int remaining = scenario->suspend ? scenario->budget : scenario->budget - polls;
    const BenderSignal signal = interrupted ? BENDER_SIGNAL_INTERRUPT : BENDER_SIGNAL_OK;
    const uint64_t entries = *fixture->entries, edges = *fixture->edges, fallbacks = *fixture->fallbacks;
    assert(step(vm, nil, scenario->budget, scenario->suspend, &a) == signal);
    assert(bender_vm.quantum_remaining == remaining && *fixture->entries == entries);
    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    assert(step(native, nil, scenario->budget, scenario->suspend, &b) == signal);
    assert(bender_vm.quantum_remaining == remaining && bender_equals(a, b));
    assert(*fixture->entries == entries + 1 && *fixture->edges == edges + (uint64_t)polls);
    assert(*fixture->fallbacks == fallbacks);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) ==
           allocations + (interrupted ? (uint64_t)fixture->arrays : 0));

    if (interrupted) {
        assert(bender_checktype(a, BENDER_NIL));
        compare_parked(vm, native, scenario, fixture->arrays, expected_scratch);
        if (!strcmp(fixture->name, "alternating") && scenario->pc == 15) {
            double key = polls == 1 ? -0.0 : polls == 4 ? 1.0 : 0.0;
            compare_scalar(bender_wrap_number(key), native->data[native->frame + 1]);
        }
        bender_collect();
        compare_parked(vm, native, scenario, fixture->arrays, expected_scratch);
        /* Resume at the original latch, so its tripped poll executes again.
         * Both runs must consume all of the remaining original polls. */
        const int resume_budget = scenario->polls - polls + 2;
        Bender input = bender_wrap_integer(999);
        assert(step(vm, input, resume_budget, 0, &a) == BENDER_SIGNAL_OK);
        assert(bender_vm.quantum_remaining == 1);
        assert(step(native, input, resume_budget, 0, &b) == BENDER_SIGNAL_OK);
        assert(bender_vm.quantum_remaining == 1);
        assert(*fixture->entries == entries + 1 && *fixture->edges == edges + (uint64_t)polls);
    }
    assert(bender_equals(a, b) && bender_unwrap_number(b) == scenario->result);
    bender_gcunroot(bender_wrap_fiber(vm));
    bender_gcunroot(bender_wrap_fiber(native));
}

static BenderFunction *link_fixture(const Fixture *fixture, BenderFunction *oracle, BenderTable *native) {
    BenderFunction *compiled = resolve(native, fixture->name);
    assert(oracle->def != compiled->def && !oracle->def->native_code);
    assert(bender_native_matches(oracle->def, fixture->code));
    assert(bender_native_register(compiled, fixture->code));
    return compiled;
}

static void run(const Fixture *fixture, BenderTable *vm, BenderTable *native,
                const Scenario *scenarios, size_t count) {
    BenderFunction *oracle = resolve(vm, fixture->name);
    BenderFunction *compiled = link_fixture(fixture, oracle, native);
    for (size_t i = 0; i < count; ++i) check(fixture, oracle, compiled, scenarios + i);
}

#ifdef NESTED_COLD_CODE
static void check_cold_slots(BenderFiber *fiber, int overflow) {
    const Bender *slots = fiber->data + fiber->frame;
    for (int i = 3; i <= 6; ++i) assert(bender_checktype(slots[i], BENDER_ARRAY));
    BenderArray *first = bender_unwrap_array(slots[3]), *second = bender_unwrap_array(slots[5]);
    assert(first == bender_unwrap_array(slots[4]) && second == bender_unwrap_array(slots[6]));
    assert(first != second && first->count == 1 && second->count == 2);
    compare_scalar(bender_wrap_integer(18), first->data[0]);
    compare_scalar(bender_wrap_integer(overflow ? 18 : 13), second->data[0]);
    compare_scalar(bender_wrap_integer(10), second->data[1]);
    compare_scalar(bender_wrap_integer(1), slots[7]);
    compare_scalar(bender_wrap_integer(1), slots[8]);
    /* A missed GET must leave its destination untouched. A completed multiply
     * must publish its result while retaining the finite source. */
    compare_scalar(bender_wrap_integer(overflow ? 18 : -1), slots[13]);
    compare_scalar(bender_wrap_number(overflow ? INFINITY : 0.0), slots[14]);
    compare_scalar(bender_wrap_integer(overflow ? 0 : 2), slots[0]);
    compare_scalar(bender_wrap_number(overflow ? DBL_MAX : 1.0), slots[1]);
}

static void check_cold(const Fixture *fixture, BenderFunction *oracle, BenderFunction *compiled,
                       int overflow, const char *sites) {
    enum { INNER_STORE = 13, INDEX_READ = 18, SECOND_STORE = 21, MULTIPLY = 22,
           INNER_INCREMENT = 23, BUDGET = 8, PREFIX_POLLS = 3 };
    Bender args[] = {bender_wrap_integer(overflow ? 0 : 2),
                     bender_wrap_number(overflow ? DBL_MAX : 1.0)};
    BenderFiber *vm = spawn(oracle, args);
    BenderFiber *linked = spawn(compiled, args), *direct = spawn(compiled, args);
    Bender nil = bender_wrap_nil(), expected, actual;
    BenderFuncDef *d = compiled->def;
    uint32_t *pc = d->bytecode;
    assert(d->bytecode_length > INNER_INCREMENT);
    assert((pc[INNER_STORE] & 255u) == JOP_PUT_INDEX && (pc[INDEX_READ] & 255u) == JOP_GET);
    assert((pc[SECOND_STORE] & 255u) == JOP_PUT_INDEX && (pc[MULTIPLY] & 255u) == JOP_MULTIPLY_IMMEDIATE);
    assert((pc[INNER_INCREMENT] & 255u) == JOP_ADD_IMMEDIATE);
    uint32_t *commit_pc = d->bytecode + (overflow ? SECOND_STORE : INNER_STORE);
    const uint64_t entries = *fixture->entries, edges = *fixture->edges, fallbacks = *fixture->fallbacks;
    const int sticky = FE_DIVBYZERO | (overflow ? FE_OVERFLOW : 0);
    fenv_t saved;
    assert(!fegetenv(&saved) && !feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    assert(step(vm, nil, BUDGET, 0, &expected) == BENDER_SIGNAL_OK);
    assert(fetestexcept(FE_DIVBYZERO | FE_OVERFLOW) == sticky);
    compare_scalar(bender_wrap_integer(overflow ? 40 : 34), expected);
    assert(bender_vm.quantum_remaining == BUDGET - PREFIX_POLLS && *fixture->entries == entries);

    /* Inspect the generated executor's dispatch PC separately from the
     * last committed array access stored in the frame. */
    bender_vm.fiber = direct;
    bender_vm.quantum_remaining = BUDGET;
    const uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    assert(fixture->code->execute(direct, d, &pc) == BENDER_NATIVE_VM);
    assert(fetestexcept(FE_ALL_EXCEPT) == (sticky | (overflow ? FE_INEXACT : 0)));
    assert(pc == d->bytecode + (overflow ? INNER_INCREMENT : INDEX_READ));
    assert(bender_fiber_frame(direct)->pc == commit_pc);
    assert(direct->stacktop == direct->stackstart);
    assert(bender_vm.quantum_remaining == BUDGET - PREFIX_POLLS);
    assert(*fixture->entries == entries + 1 && *fixture->edges == edges + PREFIX_POLLS);
    assert(*fixture->fallbacks == fallbacks + 1);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations + fixture->arrays);
    bender_vm.fiber = NULL;
    check_cold_slots(direct, overflow);
    bender_collect();
    assert(bender_fiber_frame(direct)->pc == commit_pc);
    check_cold_slots(direct, overflow);

    /* Resume at the dispatch word. Clearing the flags here makes any replay
     * of the already-executed overflow distinguishable from normal suffix work. */
    bender_fiber_frame(direct)->pc = pc;
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    assert(step(direct, nil, BUDGET, 0, &actual) == BENDER_SIGNAL_OK);
    assert(fetestexcept(FE_DIVBYZERO | FE_OVERFLOW) == FE_DIVBYZERO);
    assert(bender_vm.quantum_remaining == BUDGET && *fixture->entries == entries + 1);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations + fixture->arrays);
    compare_scalar(expected, actual);

    /* Exercise the registered handoff as well, without moving its saved PC. */
    const int exit_opcode = overflow ? JOP_ADD_IMMEDIATE : JOP_GET;
    const uint64_t exits = bender_native_exit_stat(exit_opcode);
    /* Count only the registered handoff. The oracle shares its source
     * locations and would otherwise mask a replay of the multiply. */
    assert(bender_native_work_sites(sites));
    assert(!feclearexcept(FE_ALL_EXCEPT) && !feraiseexcept(FE_DIVBYZERO));
    assert(step(linked, nil, BUDGET, 0, &actual) == BENDER_SIGNAL_OK);
    assert(fetestexcept(FE_DIVBYZERO | FE_OVERFLOW) == sticky);
    assert(!fesetenv(&saved));
    bender_work_site_finish();
    assert(bender_native_exit_stat(exit_opcode) == exits + 1);
    assert(bender_vm.quantum_remaining == BUDGET - PREFIX_POLLS);
    assert(*fixture->entries == entries + 2 && *fixture->edges == edges + 2 * PREFIX_POLLS);
    assert(*fixture->fallbacks == fallbacks + 2);
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations + 2 * fixture->arrays);
    compare_scalar(expected, actual);
    bender_gcunroot(bender_wrap_fiber(vm));
    bender_gcunroot(bender_wrap_fiber(direct));
    bender_gcunroot(bender_wrap_fiber(linked));
}
#endif

int main(int argc, char **argv) {
    (void)argv;
    assert(argc == 3 || argc == 4);
    reject_view = argc == 4;
    bender_native_work_counters(1);
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderTable *vm = load(env), *native = load(env);

    const Fixture single = {"single", &SINGLE_CODE, &SINGLE_ENTRIES, &SINGLE_EDGES, &SINGLE_FALLBACKS, 1};
    const Fixture multiple = {"multiple", &MULTIPLE_CODE, &MULTIPLE_ENTRIES, &MULTIPLE_EDGES,
                              &MULTIPLE_FALLBACKS, 2};
    const Scenario singles[] = {
        /* limit, split, budget, auto-suspend, total polls, parked PC/op, result */
        {1, 0, 1, 0, 0, -1, 0,            12},
        {1, 0, 1, 1, 0, -1, 0,            12},
        {4, 0, 4, 0, 3, -1, 0,            18},
        {4, 0, 1, 0, 3,  9, JOP_JUMP_IF,  18},
        {4, 0, 3, 0, 3,  9, JOP_JUMP_IF,  18},
        {4, 0, 8, 1, 3,  9, JOP_JUMP_IF,  18},
    };
    const Scenario multiples[] = {
        {1, 1, 1, 1, 0, -1, 0,                35},
        {5, 3, 5, 0, 4, -1, 0,                49},
        {5, 3, 1, 0, 4, 12, JOP_JUMP_IF,      49},
        {5, 3, 2, 0, 4, 12, JOP_JUMP_IF,      49},
        {5, 3, 3, 0, 4, 17, JOP_JUMP_IF_NOT,  49},
        {5, 3, 4, 0, 4, 17, JOP_JUMP_IF_NOT,  49},
        {3, 1, 8, 1, 2, 17, JOP_JUMP_IF_NOT,  45},
    };
    run(&single, vm, native, singles, sizeof singles / sizeof *singles);
    run(&multiple, vm, native, multiples, sizeof multiples / sizeof *multiples);
    size_t expected_requests = sizeof singles / sizeof *singles + sizeof multiples / sizeof *multiples;
#ifdef NESTED_CODE
    const Fixture nested = {"nested", &NESTED_CODE, &NESTED_ENTRIES, &NESTED_EDGES, &NESTED_FALLBACKS, 2};
    enum { OUTER_HEAD = 7, INNER_HEAD = 8, INNER_LATCH = 13, OUTER_LATCH = 19 };
    assert(nested.code->length > OUTER_LATCH);
    assert((nested.code->words[INNER_LATCH] >> 16) == (uint16_t)(INNER_HEAD - INNER_LATCH));
    assert((nested.code->words[OUTER_LATCH] >> 16) == (uint16_t)(OUTER_HEAD - OUTER_LATCH));
    const Scenario nested_cases[] = {
        /* A 3x3 run polls inner, inner, outer, inner, inner, outer, inner, inner. */
        {1, 1, 1, 1, 0, -1,          0,                35},
        {3, 3, 9, 0, 8, -1,          0,                57},
        {3, 3, 1, 0, 8, INNER_LATCH, JOP_JUMP_IF,      57},
        {3, 3, 3, 0, 8, OUTER_LATCH, JOP_JUMP_IF_NOT,  57},
        {3, 3, 4, 0, 8, INNER_LATCH, JOP_JUMP_IF,      57},
        {3, 3, 6, 0, 8, OUTER_LATCH, JOP_JUMP_IF_NOT,  57},
        {3, 3, 8, 0, 8, INNER_LATCH, JOP_JUMP_IF,      57},
        {3, 3, 9, 1, 8, INNER_LATCH, JOP_JUMP_IF,      57},
        {3, 1, 9, 1, 2, OUTER_LATCH, JOP_JUMP_IF_NOT,  45},
    };
    run(&nested, vm, native, nested_cases, sizeof nested_cases / sizeof *nested_cases);
    expected_requests += sizeof nested_cases / sizeof *nested_cases;
    const Fixture wide = {"wide", &WIDE_CODE, &WIDE_ENTRIES, &WIDE_EDGES, &WIDE_FALLBACKS, 2};
    assert(wide.code->length == 128 && wide.code->region_mask_words == 2);
    assert(wide.code->region_mask[0] == 1 && wide.code->region_mask[1] == 0);
    Scenario wide_cases[sizeof nested_cases / sizeof *nested_cases];
    memcpy(wide_cases, nested_cases, sizeof nested_cases);
    for (size_t i = 0; i < sizeof wide_cases / sizeof *wide_cases; ++i) {
        if (wide_cases[i].pc >= 0) wide_cases[i].pc += 102;
    }
    run(&wide, vm, native, wide_cases, sizeof wide_cases / sizeof *wide_cases);
    expected_requests += sizeof wide_cases / sizeof *wide_cases;
    const Fixture alternating = {"alternating", &ALTERNATING_CODE, &ALTERNATING_ENTRIES,
                                 &ALTERNATING_EDGES, &ALTERNATING_FALLBACKS, 2};
    Scenario alternating_cases[sizeof nested_cases / sizeof *nested_cases];
    memcpy(alternating_cases, nested_cases, sizeof nested_cases);
    for (size_t i = 0; i < sizeof alternating_cases / sizeof *alternating_cases; ++i) {
        if (alternating_cases[i].pc == INNER_LATCH) alternating_cases[i].pc = 15;
        if (alternating_cases[i].pc == OUTER_LATCH) alternating_cases[i].pc = 23;
    }
    run(&alternating, vm, native, alternating_cases, sizeof alternating_cases / sizeof *alternating_cases);
    expected_requests += sizeof alternating_cases / sizeof *alternating_cases;
#endif
#ifdef NESTED_COLD_CODE
    const Fixture cold = {"nested-cold", &NESTED_COLD_CODE, &NESTED_COLD_ENTRIES, &NESTED_COLD_EDGES,
                          &NESTED_COLD_FALLBACKS, 2};
    BenderFunction *oracle = resolve(vm, cold.name);
    BenderFunction *compiled = link_fixture(&cold, oracle, native);
    check_cold(&cold, oracle, compiled, 0, argv[1]);
    check_cold(&cold, oracle, compiled, 1, argv[2]);
    expected_requests += 4; /* Direct and registered entries for each cold exit. */
#endif
    assert(requests == (TEST_POLL_VIEW ? expected_requests : 0u));
#if (defined(__GNUC__) || defined(__clang__)) && !defined(_MSC_VER) && !defined(BENDER_PLAN9) && !defined(BENDER_USE_STDATOMIC)
    assert(grants == (reject_view ? 0u : requests));
#endif
    bender_deinit();
    puts("loop-array latches: original polls, budgets, parked PCs, aliases and resume agree with the VM");
    return 0;
}
