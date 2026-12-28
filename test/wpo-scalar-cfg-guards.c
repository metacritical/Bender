/* AI-authored: exercise the production branched scalar descriptor at entry. */
#include "fiber.h"
#include "state.h"
#include <assert.h>
#include <stdio.h>
#include "native.c"

static void expect_refusal(BenderFiber *f, BenderFuncDef *d) {
    uint32_t *pc = d->bytecode;
    uint32_t *committed_pc = bender_fiber_frame(f)->pc;
    int32_t frame = f->frame, top = f->stacktop, start = f->stackstart;
    Bender *data = f->data;
    int32_t quantum = bender_vm.quantum_remaining;
    Bender before[64];
    assert(d->slotcount <= (int)(sizeof(before) / sizeof(*before)));
    size_t bytes = d->slotcount * sizeof(Bender);
    memcpy(before, data + frame, bytes);
    assert(CFG_POLLS_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    assert(pc == d->bytecode && bender_fiber_frame(f)->pc == committed_pc);
    assert(f->frame == frame && f->stacktop == top && f->stackstart == start && f->data == data);
    assert(bender_vm.quantum_remaining == quantum);
    assert(!memcmp(before, data + frame, bytes));
}

static void check_branch(BenderFunction *fn, int taken) {
    BenderFuncDef *d = fn->def;
    Bender args[] = {bender_wrap_boolean(taken), bender_wrap_integer(8), bender_wrap_integer(1)};
    BenderFiber *f = bender_fiber(fn, 1024, 3, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_vm.fiber = f;
    bender_collect();

    /* With only two credits, the arm containing two calls could suspend.
     * The entry refuses either arm without touching its frame or budget. */
    bender_vm.quantum = 3;
    bender_vm.quantum_remaining = 2;
    expect_refusal(f, d);
    bender_vm.quantum_remaining = 3;

    size_t pressure = bender_vm.next_collection;
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * BENDER_FULL_SCALE;
    assert(bender_native_gc_due());
    expect_refusal(f, d);
    bender_vm.next_collection = pressure;

    bender_vm.profile_table = bender_table(0);
    expect_refusal(f, d);
    bender_vm.profile_table = NULL;

    Bender *slots = f->data + f->frame;
    slots[2] = bender_wrap_integer(5);
    expect_refusal(f, d);
    slots[2] = args[2];

    uint64_t allocations = bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS);
    uint32_t *pc = d->bytecode;
    assert(CFG_POLLS_CODE.execute(f, d, &pc) == BENDER_NATIVE_VM);
    /* Unfused CALLs have a PUSH each and the second needs a literal key. */
    int unfused = d->bytecode_length == 14;
    int commit_pc = (taken ? 5 : 9) + 3 * unfused;
    assert(pc == d->bytecode + commit_pc + (taken ? 2 : 1));
    assert(bender_fiber_frame(f)->pc == d->bytecode + commit_pc);
    assert(bender_vm.quantum_remaining == (taken ? 1 : 3));
    assert(bender_unwrap_number(slots[*pc >> 8]) == (taken ? 13 : 8));
    assert(bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS) == allocations);

    bender_vm.quantum = bender_vm.quantum_remaining = 0;
    bender_vm.fiber = NULL;
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(void) {
    bender_native_work_counters(1);
    assert(!bender_init());
    bender_native_registry_add(&CFG_POLLS_CODE);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fixture;
    assert(!bender_dostring(env,
        "(dofile \"test/fixtures/wpo-scalar-cfg.ben\" :env (make-env))",
        "wpo-scalar-cfg-guards", &fixture));
    assert(bender_checktype(fixture, BENDER_TABLE));
    bender_gcroot(fixture);
    Bender func;
    assert(bender_resolve(bender_unwrap_table(fixture), bender_csymbol("wpo-cfg-polls"), &func) ==
           BENDER_BINDING_DEF);
    assert(bender_checktype(func, BENDER_FUNCTION));
    BenderFunction *fn = bender_unwrap_function(func);
    assert(bender_native_matches(fn->def, &CFG_POLLS_CODE));
    check_branch(fn, 0);
    check_branch(fn, 1);
    bender_deinit();
    puts("WPO scalar CFG: exact return and commit PCs, poll charges, and entry refusal");
    return 0;
}
