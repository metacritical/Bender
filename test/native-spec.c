/* AI-authored native-vs-VM differential for the S4 whole-function
 * specialized executors (tools/native-spec.ben, src/core/native_spec.c).
 *
 * Built against native.c generated from test/fixtures/native-spec.ben WITH a
 * training profile (test/native-spec-train.ben), in every matrix case of
 * test/suite-native-diff.sh (compile-time quantum budgets 1 and 2, portable
 * dispatch, no interpreter interrupt, default, default-off, ASan+UBSan);
 * every case also runs at run-time quantum budgets 11 and 37
 * (nxh_run_fn_budget). Each run is compared with the VM oracle (every S4
 * descriptor and the calling loop executor cleared): result (a deep-frozen
 * snapshot of everything the leaves mutated), error text and the parked
 * interrupt PC trace.
 *
 * Covered: the S4 bodies of step / synced / motion entered at PC 0 and at
 * their resume entries, continuation sites into them from the loop executor
 * and between them; input shapes that take the slow paths or deopt
 * (prototype records, a struct record, a fractional id, a string operand
 * that makes the VM raise, large tables with displaced keys); a callee that
 * removes, re-inserts and rehashes the record between two body segments;
 * the Tier-A kernel before and after link installation; forced deopt at the
 * entry (FORCE_DEOPT=1) and at rotating points inside the bodies
 * (FORCE_DEOPT=2); the run-time switch (bodies off, continuations off, the
 * executors' direct pure C function calls off); a traced callee; and
 * collections forced during the run. The loop executor's direct calls of a
 * core math function and of the linked kernel's alias shim, and its native
 * division (S4b), are covered by the same comparisons. */
#include <stdarg.h>
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-diff-harness.h"

#define NXL_CAT_(a, b, c) a##b##c
#define NXL_CAT(a, b, c) NXL_CAT_(a, b, c)
#define NXLINK_WRAPPER(name) NXL_CAT(n_link_, NXLINK_##name, _wrapper)

static BenderFunction *f_run, *f_tick, *f_step, *f_synced, *f_motion, *f_rnd;

static void set_native(int on) {
    if (on) {
        assert(bender_native_register(f_tick, &NX_CODE(tick)));
        assert(bender_native_register(f_step, &NX_CODE(step)));
        assert(bender_native_register(f_synced, &NX_CODE(synced)));
        assert(bender_native_register(f_motion, &NX_CODE(motion)));
    } else {
        f_tick->def->native_code = NULL;
        f_step->def->native_code = NULL;
        f_synced->def->native_code = NULL;
        f_motion->def->native_code = NULL;
    }
}

static uint64_t s4_entries(void) {
    return NX_ENTRIES(step) + NX_ENTRIES(synced) + NX_ENTRIES(motion);
}

#define NXH_OPS_(id) NXH_CAT(NXH_CAT(nx_, id), _ops)
#define NX_OPS(name) NXH_OPS_(NXID_##name)

/* Push next_collection to one byte below the major-collection threshold
 * (value mirrors vm.c's BENDER_FULL_SCALE), so the next allocation collects. */
static void gc_arm(void) {
    bender_vm.next_collection = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024 - 1;
}

/* One differential at one budget: budget < 0 is the compile-time budget
 * through nxh_run_fn, otherwise a run-time per-resume budget. */
static uint64_t once(int budget, int gc, Bender *argv, NxhRun *vm) {
    NxhRun nat;
    set_native(0);
    if (gc) gc_arm();
    if (budget < 0) nxh_run_fn(f_run, 0, NULL, TEST_BUDGET, 2, argv, vm);
    else nxh_run_fn_budget(f_run, 0, NULL, budget, 2, argv, vm);
    bender_gcroot(vm->value);
    set_native(1);
    uint64_t e0 = s4_entries();
    if (gc) gc_arm();
    if (budget < 0) nxh_run_fn(f_run, 0, NULL, TEST_BUDGET, 2, argv, &nat);
    else nxh_run_fn_budget(f_run, 0, NULL, budget, 2, argv, &nat);
    nxh_same(vm, &nat);
    bender_gcunroot(vm->value);
    return s4_entries() - e0;
}

static uint64_t check(const char *what, int variant, int n, BenderSignal want, int gc) {
    Bender argv[2] = { bender_wrap_integer(n), bender_wrap_integer(variant) };
    NxhRun vm;
    uint64_t x = once(-1, gc, argv, &vm);
    assert(vm.signal == want);
    once(11, gc, argv, &vm);
    once(37, gc, argv, &vm);
    printf("%s: matches VM (S4 entries=%llu)\n", what, (unsigned long long) x);
    return x;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    bender_init();
    bender_vm.quantum = 0;
    nxh_env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(nxh_env));
    {
        char set[512];
        snprintf(set, sizeof set, "(setdyn :current-file \"%s\")", argv[1]);
        nxh_run(set);
    }
    nxh_load(argv[1]);
    f_run = nxh_lookup("run");
    f_tick = nxh_lookup("L/tick");
    f_step = nxh_lookup("L/step");
    f_synced = nxh_lookup("L/synced");
    f_motion = nxh_lookup("L/motion");
    f_rnd = nxh_lookup("L/rnd");

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(f_step, &NX_CODE(step)));
    assert(!bender_native_register(f_synced, &NX_CODE(synced)));
    puts("default-off: S4 descriptor registration refused");
    bender_deinit();
    return 0;
#endif

    uint64_t x;
    /* Before link installation the kernel is a Bender function: the body
     * deopts at the kernel call and the VM performs it. */
    x = check("kernel not installed", 0, 24, BENDER_SIGNAL_OK, 0);
    if (TEST_BUDGET >= 200) assert(x > 0 && "S4 bodies never entered");
    assert(bender_native_link_install(f_rnd, NXLINK_WRAPPER(rnd), 1));
    {
        uint64_t o0 = NX_OPS(step), o1 = NX_OPS(synced), o2 = NX_OPS(motion);
#if BENDER_NATIVE_TELEMETRY
        unsigned long long l0 = NXL_CAT(n_link_, NXLINK_rnd, _calls);
#endif
        x = check("linked kernel called in place", 0, 24, BENDER_SIGNAL_OK, 0);
        /* Every body really ran native operations, not only entries. */
        if (TEST_BUDGET >= 200) {
            assert(x > 0);
            assert(NX_OPS(step) > o0 && NX_OPS(synced) > o1 && NX_OPS(motion) > o2);
#if BENDER_NATIVE_TELEMETRY
            /* The kernel was reached in place (S4 body and S4b ladder), not
             * only through the VM's FFI-alias call. */
            assert(NXL_CAT(n_link_, NXLINK_rnd, _calls) > l0);
#endif
        }
        printf("native ops: step %llu synced %llu motion %llu\n",
               (unsigned long long)(NX_OPS(step) - o0), (unsigned long long)(NX_OPS(synced) - o1),
               (unsigned long long)(NX_OPS(motion) - o2));
    }
    check("records behind a prototype", 1, 16, BENDER_SIGNAL_OK, 0);
    check("a struct record (wrong receiver type)", 2, 8, BENDER_SIGNAL_OK, 0);
    check("a fractional id (wrong index type)", 3, 8, BENDER_SIGNAL_ERROR, 0);
    check("a string operand (the VM raises)", 4, 8, BENDER_SIGNAL_ERROR, 0);
    check("large records (displaced keys)", 5, 16, BENDER_SIGNAL_OK, 0);
    {
        /* Odd budgets, enough ticks that the bodies run between interrupts. */
        Bender dargv[2] = { bender_wrap_integer(30), bender_wrap_integer(0) };
        int budgets[] = { 1, 2, 3, 5, 7, 13, 17, 23, 31, 61, 97 };
        int total = 0;
        for (size_t b = 0; b < sizeof budgets / sizeof budgets[0]; b++) {
            NxhRun vm;
            once(budgets[b], 0, dargv, &vm);
            assert(vm.signal == BENDER_SIGNAL_OK);
            total += vm.interrupts;
        }
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        assert(total > 0 && "budget cases were never interrupted");
#endif
        printf("interrupt PCs match VM at 11 budgets (%d interrupts)\n", total);
    }

    bender_native_force_deopt = 1;
    x = check("forced deopt at entry", 0, 16, BENDER_SIGNAL_OK, 0);
    bender_native_force_deopt = 2;
    for (int r = 0; r < 4; r++) check("forced deopt inside the bodies", r == 3 ? 5 : r == 2 ? 1 : 0, 20, BENDER_SIGNAL_OK, 0);
    bender_native_force_deopt = 0;

    bender_native_s4 = 0;
    check("run-time switch off", 0, 16, BENDER_SIGNAL_OK, 0);
    bender_native_s4 = 1;
    check("continuations and direct C calls off", 0, 16, BENDER_SIGNAL_OK, 0);
    bender_native_s4 = 3;
    check("direct C calls off", 0, 16, BENDER_SIGNAL_OK, 0);
    bender_native_s4 = 5;
    check("continuations off", 0, 16, BENDER_SIGNAL_OK, 0);
    bender_native_s4 = 7;

    f_synced->gc.flags |= BENDER_FUNCFLAG_TRACE;
    /* The trace line goes to stderr in both runs; the call into the traced
     * body must not be entered natively (bender_native_call_enter refuses). */
    check("traced callee", 0, 2, BENDER_SIGNAL_OK, 0);
    f_synced->gc.flags &= ~BENDER_FUNCFLAG_TRACE;

    check("collections forced during the run", 0, 24, BENDER_SIGNAL_OK, 1);
    check("collections forced, large records", 5, 12, BENDER_SIGNAL_OK, 1);
    bender_collect();
    check("after a collection", 0, 24, BENDER_SIGNAL_OK, 0);
    bender_deinit();
    return 0;
}
