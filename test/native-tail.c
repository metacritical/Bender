/* AI-authored native-vs-VM differential for the S1-b call-tree step
 * (tools/native-inline-tree.ben, src/core/native_inline.c): a tail site that
 * evaluates the tail-called callee inline -- with a nested pure callee whose
 * tuple result is discarded and a link-installed Tier-A kernel -- and
 * returns from the executor frame; plus an ordinary site whose body uses the
 * extension's get and len.
 *
 * Built against native.c generated from test/fixtures/native-tail.ben WITH a
 * training profile (test/native-tail-train.ben), in every matrix case of
 * test/suite-native-diff.sh; every case also runs at quantum budgets 11 and
 * 37. Each run is compared with the VM oracle (tail-step's descriptor
 * cleared): result, error text and parked interrupt PC trace.
 *
 * Covered: the tail return into a Bender caller (0 tail-call exits), the
 * kernel before and after link installation (unlinked: the site deopts),
 * a TAILCALL frame and a root frame (no tail return), a traced callee, the
 * breakpoint guard, a rebound callee (other function, keyword), a
 * nil operand in the inlined record predicate, forced deopt,
 * the run-time switch, and a collection. */
#include <stdarg.h>
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-diff-harness.h"

#define NXL_CAT_(a, b, c) a##b##c
#define NXL_CAT(a, b, c) NXL_CAT_(a, b, c)
#define NXLINK_WRAPPER(name) NXL_CAT(n_link_, NXLINK_##name, _wrapper)

static BenderFunction *ts, *caller, *caller_tail, *fn_coord, *fn_lerp2, *fn_rnd, *fn_active;

static uint64_t tail_exits(void) { return bender_native_exit_stat(JOP_TAILCALL); }

/* VM oracle (tail-step without its descriptor) vs native, from `entry`. */
static uint64_t run_at(BenderFunction *entry, int budget, int argc, Bender *argv, NxhRun *vm) {
    NxhRun nat;
    ts->def->native_code = NULL;
    nxh_run_fn(entry, 0, NULL, budget, argc, argv, vm);
    if (entry != ts) assert(bender_native_register(ts, &NX_CODE(tail_step)));
    uint64_t e0 = NX_ENTRIES(tail_step), x0 = tail_exits();
    nxh_run_fn(entry, entry == ts ? 1 : 0, &NX_CODE(tail_step), budget, argc, argv, &nat);
    assert(NX_ENTRIES(tail_step) > e0 && "tail-step descriptor never entered");
    nxh_same(vm, &nat);
    return tail_exits() - x0;
}

static uint64_t check(const char *what, BenderFunction *entry, Bender p, Bender ctx, int n, BenderSignal want) {
    Bender argv[3] = { p, ctx, bender_wrap_integer(n) };
    NxhRun vm;
    uint64_t x = run_at(entry, TEST_BUDGET, 3, argv, &vm);
    assert(vm.signal == want);
    run_at(entry, 11, 3, argv, &vm);
    run_at(entry, 37, 3, argv, &vm);
    printf("%s: matches VM (tail-call exits=%llu)\n", what, (unsigned long long)x);
    return x;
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

static Bender rec(int on, Bender s) {
    BenderTable *t = bender_table(2);
    bender_table_put(t, bender_ckeywordv("on"), bender_wrap_boolean(on));
    bender_table_put(t, bender_ckeywordv("s"), s);
    return bender_wrap_table(t);
}

static int32_t const_index(BenderFunction *f, Bender v) {
    for (int32_t i = 0; i < f->def->constants_length; i++)
        if (bender_equals(f->def->constants[i], v)) return i;
    assert(!"constant not found");
    return -1;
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
    ts = nxh_lookup("tail-step");
    caller = nxh_lookup("caller");
    caller_tail = nxh_lookup("caller-tail");
    fn_coord = nxh_lookup("L/coord");
    fn_lerp2 = nxh_lookup("L/lerp2");
    fn_rnd = nxh_lookup("L/rnd");
    fn_active = nxh_lookup("L/active");

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(ts, &NX_CODE(tail_step)));
    assert(!bender_native_register(fn_coord, &NX_CODE(coord)));
    puts("default-off: tail-site caller and callee shape registration refused");
    bender_deinit();
    return 0;
#endif

    assert(bender_native_register(fn_coord, &NX_CODE(coord)));
    assert(bender_native_register(fn_lerp2, &NX_CODE(lerp2)));
    assert(bender_native_register(fn_active, &NX_CODE(active)));

    Bender p = arr(4, bender_wrap_number(0.5), bender_wrap_number(2.25), bender_wrap_number(3.5),
                   bender_wrap_number(4.75));
    BenderArray *scenes = bender_array(2);
    bender_array_push(scenes, bender_wrap_integer(1));
    bender_array_push(scenes, bender_wrap_integer(5));
    BenderTable *ctxt = bender_table(2);
    bender_table_put(ctxt, bender_ckeywordv("chars"), arr(2, rec(0, bender_wrap_integer(0)), rec(1, bender_wrap_integer(1))));
    bender_table_put(ctxt, bender_ckeywordv("scenes"), bender_wrap_array(scenes));
    Bender ctx = bender_wrap_table(ctxt);
    bender_gcroot(ctx);
    int n = 4;
    uint64_t x;

    /* rnd not linked yet: the live definition is the boxed body, which the
     * tree does not inline here, so the site deopts to the VM tail call. */
    x = check("unlinked kernel: tail site deopts", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "inlined a call to an unlinked kernel");

    /* Link-install rnd exactly as the image prelude does. */
    assert(bender_native_link_install(fn_rnd, NXLINK_WRAPPER(rnd), 1));
    x = check("linked kernel: tail returned natively", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x == 0 && "tail site left the executor");

    x = check("TAILCALL frame: no tail return", caller_tail, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "tail-returned from a TAILCALL frame");
    x = check("root frame: no tail return", ts, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "tail-returned from the root frame");

    fn_coord->gc.flags |= BENDER_FUNCFLAG_TRACE;
    x = check("traced callee", caller, p, ctx, 1, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "inlined a traced tail callee");
    fn_coord->gc.flags &= ~BENDER_FUNCFLAG_TRACE;

    /* A breakpoint in the callee: the identity proof (bender_native_inline_ok,
     * exercised for breakpoints by test/native-inline.c) refuses. Running it
     * would stop at the breakpoint (a debug signal), which the run harness
     * does not drive, so check the guard directly. */
    {
        Bender fargs[3] = { p, ctx, bender_wrap_integer(n) };
        BenderFiber *fb = bender_fiber(caller, 64, 3, fargs);
        assert(fb);
        bender_gcroot(bender_wrap_fiber(fb));
        fb->stackstart = fb->stacktop;
        Bender cal = bender_wrap_function(fn_coord);
        assert(bender_native_inline_ok(fb, cal, &NX_CODE(coord), 5));
        bender_debug_break(fn_coord->def, 1);
        assert(!bender_native_inline_ok(fb, cal, &NX_CODE(coord), 5) && "breakpoint not seen");
        bender_debug_unbreak(fn_coord->def, 1);
        assert(bender_native_inline_ok(fb, cal, &NX_CODE(coord), 5));
        bender_gcunroot(bender_wrap_fiber(fb));
        puts("breakpoint in tail callee: identity proof refused, then restored");
    }

    {
        int32_t ic = const_index(ts, bender_wrap_function(fn_coord));
        Bender other = nxh_run("(fn other-coord [a b c d e] [a e])");
        bender_gcroot(other);
        ts->def->constants[ic] = other;
        bender_native_invalidate();
        x = check("rebound callee (other function)", caller, p, ctx, n, BENDER_SIGNAL_OK);
        if (TEST_BUDGET >= 200) assert(x > 0 && "inlined a rebound tail callee");
        ts->def->constants[ic] = bender_ckeywordv("nope");
        bender_native_invalidate();
        check("rebound callee (keyword)", caller, p, ctx, n, BENDER_SIGNAL_ERROR);
        ts->def->constants[ic] = bender_wrap_function(fn_coord);
        bender_native_invalidate();
    }

    /* The inlined record predicate with a missing scene: (get scenes 9) is
     * nil and (< nil 2) is a cross-type comparison the inline body does not
     * do natively; it deopts and the VM computes it. */
    {
        BenderTable *bad = bender_table(2);
        bender_table_put(bad, bender_ckeywordv("chars"), arr(2, rec(0, bender_wrap_integer(9)), rec(0, bender_wrap_integer(9))));
        bender_table_put(bad, bender_ckeywordv("scenes"), bender_wrap_array(scenes));
        Bender badv = bender_wrap_table(bad);
        bender_gcroot(badv);
        check("record predicate with a nil operand", caller, p, badv, n, BENDER_SIGNAL_OK);
    }

    bender_native_force_deopt = 1;
    x = check("forced deopt", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "force-deopt did not deopt the tail site");
    bender_native_force_deopt = 0;

    bender_native_s1b = 0;
    x = check("run-time switch off", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "run-time switch did not disable the tail site");
    bender_native_s1b = 3;

    bender_collect();
    x = check("after a collection", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x == 0);
    bender_deinit();
    return 0;
}
