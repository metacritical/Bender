/* AI-authored native-vs-VM differential for the S1-a call-tree inliner
 * (tools/native-inline.ben): value-specialized pure inline bodies at executor
 * call sites, guarded by callee identity (bender_native_inline_ok) and exact
 * poll accounting (bender_native_poll_room / _consume).
 *
 * Built against native.c generated from test/fixtures/native-inline.ben WITH a
 * training profile (test/native-inline-train.ben: names "sq" and "half"), in
 * every matrix case of test/suite-native-diff.sh. Each run compares result,
 * error text and parked interrupt PC trace with the VM oracle; besides the
 * matrix budget every case also runs at quantum budgets 11 and 37, where the
 * inline body does run and interrupts land on both sides of it.
 *
 * Covered: specialized hits (zero call exits), two structurally identical
 * callees (math/sin, math/cos) sharing one shape descriptor, names the training never saw,
 * a non-string name, a non-number argument (the VM's error), tuple, keyword
 * and symbol receivers for the container callee, a traced callee, an active
 * profile, a detached callee descriptor, a breakpoint and a failed
 * revalidation, rebound callees (a different function, and a same-shape one
 * whose live constant must be used), auto_suspend before the first poll,
 * forced deopt at every site, the run-time kill switch, and a collection. */
#include <stdarg.h>
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-diff-harness.h"

static BenderFunction *caller, *fn_ease2, *fn_seg, *fn_s1, *fn_c1;

static uint64_t call_exits(void) {
    /* AI-authored (bytecode increment 2): callk/calli/call1 are calls. */
    return bender_native_exit_stat(JOP_CALL) + bender_native_exit_stat(JOP_TAILCALL) + bender_native_exit_stat(JOP_CALL_K) + bender_native_exit_stat(JOP_CALL_I) + bender_native_exit_stat(JOP_CALL_1);
}

/* VM oracle vs native at `budget`; returns the native run's call exits. */
static uint64_t run_at(int budget, Bender names, Bender ps, int n, NxhRun *vm) {
    Bender argv[3] = { names, ps, bender_wrap_integer(n) };
    NxhRun nat;
    nxh_run_fn_budget(caller, 0, &NX_CODE(inline_sum), budget, 3, argv, vm);
    uint64_t e0 = NX_ENTRIES(inline_sum), x0 = call_exits();
    nxh_run_fn_budget(caller, 1, &NX_CODE(inline_sum), budget, 3, argv, &nat);
    assert(NX_ENTRIES(inline_sum) > e0 && "native descriptor never entered");
    nxh_same(vm, &nat);
    return call_exits() - x0;
}

/* Every case at the matrix budget plus two budgets that let inline bodies
 * run between interrupts. Returns the exits at the matrix budget. */
static uint64_t check(const char *what, Bender names, Bender ps, int n, BenderSignal want) {
    NxhRun vm;
    uint64_t x = run_at(TEST_BUDGET, names, ps, n, &vm);
    assert(vm.signal == want);
    run_at(11, names, ps, n, &vm);
    run_at(37, names, ps, n, &vm);
    printf("%s: matches VM (call exits=%llu)\n", what, (unsigned long long)x);
    return x;
}

/* Index of `v` in the caller's constant pool (the call site's callee). */
static int32_t const_index(BenderFunction *f, Bender v) {
    for (int32_t i = 0; i < f->def->constants_length; i++)
        if (bender_equals(f->def->constants[i], v)) return i;
    assert(!"callee constant not found");
    return -1;
}

/* Run with auto_suspend raised before the first poll and dropped at the
 * first interrupt: returns that interrupt's PC (-1 if none) and the final
 * result. */
static int run_suspended(int native, int argc, const Bender *argv, Bender *res) {
    BenderFiber *f = bender_fiber(caller, 64, argc, argv);
    bender_gcroot(bender_wrap_fiber(f));
    if (native) assert(bender_native_register(caller, &NX_CODE(inline_sum)));
    else caller->def->native_code = NULL;
    bender_vm.quantum = 0;
    bender_atomic_inc(&bender_vm.auto_suspend);
    int first = -1;
    for (int i = 0; i < 64; i++) {
        Bender x = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &x);
        if (s == BENDER_SIGNAL_INTERRUPT) {
            if (first < 0) { first = nxh_pc_of(f); bender_atomic_dec(&bender_vm.auto_suspend); }
            continue;
        }
        assert(s == BENDER_SIGNAL_OK);
        *res = x;
        break;
    }
    if (first < 0) bender_atomic_dec(&bender_vm.auto_suspend);
    bender_gcunroot(bender_wrap_fiber(f));
    return first;
}

static Bender arr(int n, ...) {
    va_list ap;
    va_start(ap, n);
    BenderArray *a = bender_array(n);
    for (int i = 0; i < n; i++) bender_array_push(a, va_arg(ap, Bender));
    va_end(ap);
    Bender v = bender_wrap_array(a);
    bender_gcroot(v);
    return v;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    /* The fixture imports ./native-inline-lib relative to its own file. */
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
    caller = nxh_lookup("inline-sum");
    fn_ease2 = nxh_lookup("L/ease2");
    fn_seg = nxh_lookup("L/seg");
    fn_s1 = nxh_lookup("L/s1");
    fn_c1 = nxh_lookup("L/c1");

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(caller, &NX_CODE(inline_sum)));
    assert(!bender_native_register(fn_ease2, &NX_CODE(ease2)));
    puts("default-off: inline caller and callee shape registration refused");
    bender_deinit();
    return 0;
#endif

    /* Callee shape-only descriptors: identity proofs, never entered. */
    assert(bender_native_register(fn_ease2, &NX_CODE(ease2)));
    assert(bender_native_register(fn_seg, &NX_CODE(seg)));
    assert(fn_ease2->def->native_code == &NX_CODE(ease2));
    /* (math/sin x) and (math/cos x) are structurally identical: the plan
     * emits ONE shape (s1's) and both call sites name it, so both
     * definitions attach to it (a duplicate would make lazy attach
     * ambiguous and stop both inlines). Each body calls its own live
     * constant -- the results below prove sin and cos are not confused. */
    assert(bender_native_register(fn_s1, &NX_CODE(s1)));
    assert(bender_native_register(fn_c1, &NX_CODE(s1)));
    assert(fn_c1->def->native_code == &NX_CODE(s1));

    Bender sq = bender_cstringv("sq"), half = bender_cstringv("half");
    Bender lin = bender_cstringv("lin"), other = bender_cstringv("other");
    Bender ps = arr(3, bender_wrap_number(0.25), bender_wrap_number(0.75), bender_wrap_number(0.5));
    Bender trained = arr(2, sq, half);

    /* 16 iterations stay inside one 200-poll quantum (about 9 polls per
     * iteration), so at the default budget every call is inlined. */
    uint64_t x = check("specialized names sq/half", trained, ps, 16, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x == 0 && "trained call sites left the executor");

    x = check("untrained names lin/other mixed with sq", arr(3, lin, other, sq), ps, 40, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "untrained name did not take the ordinary call");

    check("keyword name", arr(1, bender_ckeywordv("sq")), ps, 10, BENDER_SIGNAL_OK);

    /* A string where math/pow needs a number: the VM's error, natively too. */
    check("non-number argument", trained, arr(2, bender_wrap_number(0.5), bender_cstringv("x")), 4,
          BENDER_SIGNAL_ERROR);

    /* Container callee with other receiver kinds. */
    Bender *tu = bender_tuple_begin(2);
    tu[0] = bender_wrap_number(0.5);
    tu[1] = bender_wrap_number(0.25);
    Bender tup = bender_wrap_tuple(bender_tuple_end(tu));
    bender_gcroot(tup);
    check("tuple receiver", trained, tup, 12, BENDER_SIGNAL_OK);

    /* Keyword and symbol receivers for the container callee (seg's (p 0)):
     * the VM treats (:ab 0) / ('ab 0) as method calls and raises; the inline
     * body must deopt so the VM raises the same error. */
    check("keyword receiver :ab", trained, bender_ckeywordv("ab"), 4, BENDER_SIGNAL_ERROR);
    check("symbol receiver ab", trained, bender_csymbolv("ab"), 4, BENDER_SIGNAL_ERROR);

    /* Traced callee: the VM prints a trace line for each call, so the inline
     * body must stand aside. */
    fn_ease2->gc.flags |= BENDER_FUNCFLAG_TRACE;
    x = check("traced callee", trained, ps, 6, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "traced callee was inlined");
    fn_ease2->gc.flags &= ~BENDER_FUNCFLAG_TRACE;

    /* Profile recording: every call must reach the profiler. */
    bender_profile_start();
    x = check("profile active", trained, ps, 6, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "inlined while profiling");
    bender_vm.profile_table = NULL;

    /* Detached callee descriptor: identity unproven, ordinary calls. */
    fn_ease2->def->native_code = NULL;
    x = check("detached callee descriptor", trained, ps, 6, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "inlined an unproven callee");
    assert(bender_native_register(fn_ease2, &NX_CODE(ease2)));

    /* A breakpoint write in the callee invalidates its cached identity
     * proof (code-mutation epoch): the next inline_ok refuses, and accepts
     * again once the breakpoint is cleared. */
    {
        Bender fargs[3] = { trained, ps, bender_wrap_integer(0) };
        BenderFiber *fb = bender_fiber(caller, 64, 3, fargs);
        assert(fb);
        bender_gcroot(bender_wrap_fiber(fb));
        fb->stackstart = fb->stacktop;
        Bender cal = bender_wrap_function(fn_ease2);
        assert(bender_native_inline_ok(fb, cal, &NX_CODE(ease2), 2));
        bender_debug_break(fn_ease2->def, 1);
        assert(!bender_native_inline_ok(fb, cal, &NX_CODE(ease2), 2) && "breakpoint not seen by inline proof");
        bender_debug_unbreak(fn_ease2->def, 1);
        assert(bender_native_inline_ok(fb, cal, &NX_CODE(ease2), 2));
        bender_gcunroot(bender_wrap_fiber(fb));
        puts("breakpoint in callee: inline identity proof refused, then restored");
        /* A failed structural proof (a raw edit seen by revalidation) must
         * also drop the inline cache, even without an invalidation. */
        uint32_t saved = fn_ease2->def->bytecode[1];
        fn_ease2->def->bytecode[1] ^= 0x80;
        bender_vm.native_epoch++; /* a resume: region entry would re-prove */
        assert(!bender_native_revalidate(fn_ease2->def));
        assert(fn_ease2->def->native_inline_epoch == 0 && "failed proof kept the inline cache");
        assert(!bender_native_inline_ok(fb, cal, &NX_CODE(ease2), 2));
        fn_ease2->def->bytecode[1] = saved;
        assert(bender_native_inline_ok(fb, cal, &NX_CODE(ease2), 2));
        puts("failed revalidation clears the inline identity cache");
    }

    /* Rebound callees. The call sites load their callee from the caller's
     * constant pool, which the caller's descriptor treats as opaque, so a
     * raw rebind is live at once. (1) ease2's site rebound to a different
     * function: no proven identity, ordinary call to the new function.
     * (2) c1's site rebound to s1, which has the SAME shape: identity holds,
     * and the inline body must call s1's live constant (sin), as the VM
     * does. Both are compared with the VM. */
    {
        int32_t ie = const_index(caller, bender_wrap_function(fn_ease2));
        int32_t ic = const_index(caller, bender_wrap_function(fn_c1));
        Bender other = nxh_run("(fn other-ease [name p] (* p 7))");
        bender_gcroot(other);
        caller->def->constants[ie] = other;
        bender_native_invalidate();
        x = check("rebound callee (different function)", trained, ps, 16, BENDER_SIGNAL_OK);
        if (TEST_BUDGET >= 200) assert(x > 0 && "inlined a rebound, unproven callee");
        caller->def->constants[ie] = bender_wrap_function(fn_ease2);
        caller->def->constants[ic] = bender_wrap_function(fn_s1);
        bender_native_invalidate();
        check("rebound callee (same shape, other constant)", trained, ps, 16, BENDER_SIGNAL_OK);
        caller->def->constants[ic] = bender_wrap_function(fn_c1);
        bender_native_invalidate();
    }

    /* auto_suspend raised before the run: no inline body may run past the
     * first poll; the first interrupt PC and the result match the VM. */
    {
        Bender sargs[3] = { trained, ps, bender_wrap_integer(16) };
        Bender rv = bender_wrap_nil(), rn = bender_wrap_nil();
        int pv = run_suspended(0, 3, sargs, &rv);
        int pn = run_suspended(1, 3, sargs, &rn);
        assert(pv == pn && "auto_suspend interrupt PC differs");
        assert(bender_equals(rv, rn));
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        bender_atomic_inc(&bender_vm.auto_suspend);
        assert(!bender_native_poll_room(1) && "poll room ignored auto_suspend");
        bender_atomic_dec(&bender_vm.auto_suspend);
#endif
        printf("auto_suspend: first interrupt at pc %d natively and in the VM\n", pn);
    }

    /* Forced deopt (test-only BENDER_NATIVE_FORCE_DEOPT): every inline guard
     * fails, every site takes the ordinary call, and results, errors and PC
     * traces still match the VM. */
    bender_native_force_deopt = 1;
    x = check("forced deopt: trained names", trained, ps, 16, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "force-deopt did not deopt");
    check("forced deopt: untrained names", arr(3, lin, other, sq), ps, 16, BENDER_SIGNAL_OK);
    check("forced deopt: non-number argument", trained, arr(2, bender_wrap_number(0.5), bender_cstringv("x")), 4,
          BENDER_SIGNAL_ERROR);
    bender_native_force_deopt = 0;

    /* Run-time kill switch. */
    bender_native_s1a = 0;
    x = check("run-time switch off", trained, ps, 6, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "run-time switch did not disable inlining");
    bender_native_s1a = 1;

    bender_collect();
    x = check("after a collection", trained, ps, 16, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x == 0);
    bender_deinit();
    return 0;
}
