/* AI-authored native-vs-VM differential for the S1-b call-tree step
 * (tools/native-inline-tree.ben, src/core/native_inline.c): a tail site that
 * evaluates the tail-called callee inline -- with a nested pure callee whose
 * tuple result is discarded and a link-installed Tier-A kernel -- and
 * returns from the executor frame; plus an ordinary site whose body uses the
 * extension's get and len.
 *
 * Built against native.c generated from test/fixtures/native-tail.ben WITH a
 * training profile (test/native-tail-train.ben), in every matrix case of
 * test/suite-native-diff.sh; every case also runs at run-time quantum budgets
 * 11 and 37 (nxh_run_fn_budget). Each run is compared with the VM oracle (tail-step's descriptor
 * cleared): result, error text and parked interrupt PC trace.
 *
 * Covered: the tail return into a Bender caller (0 tail-call exits), the
 * kernel before link installation (the nested original is inlined) and
 * after it (direct kernel call), a linked kernel reached by a tail call
 * inside an inline body (L/px: two VM polls), an allocating ordinary site
 * and a tail site under a forced collection,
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
static BenderFunction *alloc_loop, *fn_px, *fn_pair;

/* Push next_collection to one byte below the major-collection threshold, so
 * the next allocation makes maybe_collect collect (value mirrors vm.c's
 * BENDER_FULL_SCALE). Returns the value set. */
static size_t gc_arm(void) {
    size_t v = bender_vm.gc_interval + bender_vm.gc_major_live_blocks * 1024 - 1;
    bender_vm.next_collection = v;
    return v;
}

static uint64_t tail_exits(void) { return bender_native_exit_stat(JOP_TAILCALL); }

/* VM oracle (tail-step without its descriptor) vs native, from `entry`. */
static uint64_t run_at(BenderFunction *entry, int budget, int argc, Bender *argv, NxhRun *vm) {
    NxhRun nat;
    ts->def->native_code = NULL;
    nxh_run_fn_budget(entry, 0, NULL, budget, argc, argv, vm);
    if (entry != ts) assert(bender_native_register(ts, &NX_CODE(tail_step)));
    uint64_t e0 = NX_ENTRIES(tail_step), x0 = tail_exits();
    nxh_run_fn_budget(entry, entry == ts ? 1 : 0, &NX_CODE(tail_step), budget, argc, argv, &nat);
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

/* Polls the VM makes running fn(args) from a fresh fiber: a run with k polls
 * of quantum completes iff k exceeds them. -1 without interpreter interrupts. */
static int vm_polls(BenderFunction *fn, int argc, const Bender *argv) {
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    (void) fn; (void) argc; (void) argv;
    return -1;
#else
    BenderFunction *saved = fn;
    const BenderNativeCode *nc = saved->def->native_code;
    saved->def->native_code = NULL;
    int polls = -1;
    for (int k = 1; k < 64 && polls < 0; k++) {
        BenderFiber *f = bender_fiber(fn, 64, argc, argv);
        bender_gcroot(bender_wrap_fiber(f));
        Bender x;
        bender_vm.quantum = 1;
        bender_vm.quantum_inherit = k;
        BenderSignal sg = bender_continue(f, bender_wrap_nil(), &x);
        bender_vm.quantum = 0;
        bender_vm.quantum_inherit = 0;
        if (sg == BENDER_SIGNAL_OK) polls = k - 1;
        bender_gcunroot(bender_wrap_fiber(f));
    }
    saved->def->native_code = nc;
    return polls;
#endif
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
    alloc_loop = nxh_lookup("alloc-loop");
    fn_px = nxh_lookup("L/px");
    fn_pair = nxh_lookup("L/pair");

#ifdef TEST_NATIVE_DISABLED
    /* Generated code must link to the light-frame ABI even when the runtime
     * cannot enter a frame. The disabled helpers must not use frame state. */
    assert(bender_native_frame_version() == 0);
    assert(!bender_native_frame_enter(NULL, NULL, BENDER_NATIVE_FRAME_VERSION, sizeof(NfCtx)));
    assert(!bender_native_frame_grow(NULL, 32));
    assert(bender_native_frame_trip(NULL, NULL));
    bender_native_gc_gate_vm(NULL, NULL);
    assert(!bender_native_register(ts, &NX_CODE(tail_step)));
    assert(!bender_native_register(fn_coord, &NX_CODE(coord)));
    puts("default-off: tail-site caller and callee shape registration refused");
    bender_deinit();
    return 0;
#endif

    assert(bender_native_register(fn_coord, &NX_CODE(coord)));
    assert(bender_native_register(fn_lerp2, &NX_CODE(lerp2)));
    assert(bender_native_register(fn_active, &NX_CODE(active)));
    assert(bender_native_register(fn_px, &NX_CODE(px)));
    assert(bender_native_register(fn_pair, &NX_CODE(pair)));
    assert(bender_native_register(fn_rnd, &NX_CODE(rnd)));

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

    {
        /* The nested-original path's poll charge (rnd not linked yet). */
        Bender a1[1] = { bender_wrap_number(1.7) };
        int want = vm_polls(fn_px, 1, a1);
        int32_t got = 0;
        Bender out = bender_wrap_nil();
        assert(NXINL_px(fn_px->def, a1, &out, &got) && "px body deopted on the nested original");
        if (want >= 0) assert(got == want && "nested-original poll charge differs from the VM's");
        printf("unlinked kernel tail-called in an inline body: %d polls, VM %d\n", got, want);
    }
    /* rnd is a kernel the image links (NX_LINKED_rnd is 1), but it is not
     * installed yet -- as when the image prelude's install is refused: the
     * shim check fails and the nested original body is inlined instead. */
    x = check("kernel not installed: nested original inlined", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x == 0 && "nested original was not inlined");

    /* Link-install rnd exactly as the image prelude does. */
    assert(bender_native_link_install(fn_rnd, NXLINK_WRAPPER(rnd), 1));
    x = check("linked kernel: tail returned natively", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x == 0 && "tail site left the executor");

    /* D1: with rnd linked, tail-step's inlined L/px body tail-calls the
     * linked kernel. The VM pays two polls there (JOP_TAILCALL has no
     * FFI-alias fast path: the tail call polls, then the shim's own
     * `tcall wrapper` polls again); a one-poll charge shifts every later
     * interrupt. Enough iterations and odd budgets that the runs really
     * are interrupted, with the inline bodies running between interrupts. */
    {
        Bender dargv[3] = { p, ctx, bender_wrap_integer(48) };
        int budgets[] = { 1, 2, 5, 7, 11, 13, 17, 23, 37, 61 };
        int total = 0;
        for (size_t b = 0; b < sizeof budgets / sizeof budgets[0]; b++) {
            NxhRun vm;
            run_at(caller, budgets[b], 3, dargv, &vm);
            assert(vm.signal == BENDER_SIGNAL_OK);
            total += vm.interrupts;
        }
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        assert(total > 0 && "D1 case was never interrupted");
#endif
        printf("linked kernel tail-called inside an inline body: interrupt PCs match VM (%d interrupts)\n", total);
    }

    /* D1: L/px tail-calls the linked kernel. The VM pays two polls inside
     * px (JOP_TAILCALL has no FFI-alias fast path: the tail call polls,
     * then the shim's own `tcall wrapper` polls again); the generated px
     * body must charge exactly that. Also checked before link-install
     * (the nested original's polls) at the top of the next block. */
    {
        Bender a1[1] = { bender_wrap_number(1.7) };
        int want = vm_polls(fn_px, 1, a1);
        int32_t got = 0;
        Bender out = bender_wrap_nil();
        assert(NXINL_px(fn_px->def, a1, &out, &got) && "px body deopted on a linked kernel");
        Bender ref = nxh_run("(L/px 1.7)");
        assert(bender_equals(out, ref));
        if (want >= 0) assert(got == want && "inline body's poll charge differs from the VM's");
        printf("linked kernel tail-called in an inline body: %d polls, VM %d\n", got, want);
    }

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
    bender_native_s1a = 0;
    x = check("S1-a run-time switch off", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x > 0 && "S1-a run-time switch did not disable the tail site");
    bender_native_s1a = 1;

    /* A collection forced inside the run: next_collection is armed just
     * below the major threshold, so the first allocation -- in the native
     * run the inlined lerp2/coord tuples, collected at the tail return's GC
     * check -- triggers a collection while the result is live. */
    {
        Bender gargv[3] = { p, ctx, bender_wrap_integer(n) };
        NxhRun vm, nat;
        ts->def->native_code = NULL;
        size_t armed = gc_arm();
        nxh_run_fn(caller, 0, NULL, TEST_BUDGET, 3, gargv, &vm);
        assert(bender_vm.next_collection < armed && "VM run did not collect");
        /* The oracle's result must survive the collection the native run
         * forces (otherwise its tuple is freed and the block reused). */
        bender_gcroot(vm.value);
        assert(bender_native_register(ts, &NX_CODE(tail_step)));
        armed = gc_arm();
        nxh_run_fn(caller, 0, NULL, TEST_BUDGET, 3, gargv, &nat);
        assert(bender_vm.next_collection < armed && "native run did not collect");
        nxh_same(&vm, &nat);
        bender_gcunroot(vm.value);
        puts("collection forced during the run: matches VM");
    }

    /* An ordinary site whose inlined body allocates (alloc-loop -> pair):
     * with a collection armed, the executor must still run JOP_CALL's GC
     * check (bender_native_gc_due) and collect. */
    {
        Bender aargv[1] = { bender_wrap_integer(64) };
        NxhRun vm, nat;
        /* The collection must happen at the same call boundary as in the
         * VM: the allocation count accumulated after it (next_collection at
         * the end) is then the same up to the one tuple allocated between
         * the VM's check point and the site's. Without the site's GC check
         * the loop never collects at all. */
        size_t armed = gc_arm();
        nxh_run_fn(alloc_loop, 0, &NX_CODE(alloc_loop), TEST_BUDGET, 1, aargv, &vm);
        assert(bender_vm.next_collection < armed && "VM run did not collect");
        size_t vm_after = bender_vm.next_collection;
        uint64_t e0 = NX_ENTRIES(alloc_loop);
        armed = gc_arm();
        nxh_run_fn(alloc_loop, 1, &NX_CODE(alloc_loop), TEST_BUDGET, 1, aargv, &nat);
        assert(NX_ENTRIES(alloc_loop) > e0);
        assert(bender_vm.next_collection < armed && "allocating inline site never collected");
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
        if (TEST_BUDGET >= 200)
            /* The VM collects at the call's entry, the native site right
             * after the inline body's allocation: one tuple apart. */
            assert(bender_vm.next_collection <= vm_after && vm_after - bender_vm.next_collection <= 64 &&
                   "collection not at the VM's call boundary");
#endif
        nxh_same(&vm, &nat);
        for (int b = 0; b < 3; b++) {
            int budget = b == 0 ? 11 : (b == 1 ? 37 : TEST_BUDGET);
            nxh_run_fn_budget(alloc_loop, 0, &NX_CODE(alloc_loop), budget, 1, aargv, &vm);
            nxh_run_fn_budget(alloc_loop, 1, &NX_CODE(alloc_loop), budget, 1, aargv, &nat);
            nxh_same(&vm, &nat);
        }
        puts("allocating inline site: collects when due, matches VM");
    }

    bender_collect();
    x = check("after a collection", caller, p, ctx, n, BENDER_SIGNAL_OK);
    if (TEST_BUDGET >= 200) assert(x == 0);
    bender_deinit();
    return 0;
}
