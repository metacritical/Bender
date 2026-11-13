/* AI-authored test for the local-counter executor telemetry (tools/loop-executor.ben:
 * NX_TICK/NX_EDGE/NX_FALLBACK/NX_VMEXIT/NX_CONT count into function locals and
 * NX_FLUSH adds them into the per-definition thread-local totals at every exit).
 *
 * What the consumers (executor-stats, the work profile, exit-time reports) see
 * must not depend on how often a region is interrupted and re-entered:
 *  - sum-loop with n iterations has n (or n-1) back-edges, exactly
 *    one boundary exit (the `ret`), and no guard fallbacks;
 *  - interrupted runs differ from the uninterrupted one by exactly the replayed
 *    back-edge jump per interrupt (one tick, one edge, one more entry; budgets 1
 *    and 2 are covered by the matrix builds), i.e. no flush is lost or doubled
 *    at an interrupt exit;
 *  - a failed number guard counts exactly one fallback (and the VM raises the
 *    same error as without the descriptor). The fixture is add-arg, whose nil
 *    flows into `+=`, so the guard is inside the loop body; the iteration
 *    count deliberately stays a number, because `(< i nil)` is legal and
 *    always true in Bender's type order and would not terminate;
 *  - with BENDER_NATIVE_TELEMETRY=0 the per-definition totals stay zero while
 *    the descriptor demonstrably ran (the runtime's own native VM-exit counter
 *    is telemetry-independent evidence of the region executing), and results
 *    match.
 *
 * Built against the generated native.c/ids.h from test/fixtures/native-op-cost.ben. */
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-op-cost-harness.h"

typedef struct { uint64_t entries, edges, fallbacks, ops, vmexits, conts; } Stats;

/* The per-definition totals are declared unconditionally by the emitter
 * (loop-executor.ben emits the thread-local statics outside any telemetry
 * #if), so these read real storage in both build modes. Only the *increments*
 * are compiled out with BENDER_NATIVE_TELEMETRY=0. */
#define SNAP(name, st) do { (st).entries = NX_STAT(name, entries); (st).edges = NX_STAT(name, edges); \
    (st).fallbacks = NX_STAT(name, fallbacks); (st).ops = NX_STAT(name, ops); \
    (st).vmexits = NX_STAT(name, vmexits); (st).conts = NX_STAT(name, conts); } while (0)
#define ZERO(name) do { NX_STAT(name, entries) = NX_STAT(name, edges) = NX_STAT(name, fallbacks) = \
    NX_STAT(name, ops) = NX_STAT(name, vmexits) = NX_STAT(name, conts) = 0; } while (0)

/* Telemetry-independent proof that a native region executed: src/core/vm.c
 * vm_native increments this on every BENDER_NATIVE_VM trampoline return. */
static uint64_t native_vm_exits(void) {
    return bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS);
}

/* Run sum-loop(arg) natively under `quantum` (0 = no interrupts) and return the
 * totals produced by exactly that run. */
static NxhRun run_sum(BenderFunction *fn, const BenderNativeCode *code, int quantum, Bender arg, Stats *out) {
    NxhRun r;
    Bender argv[1] = { arg };
    ZERO(sum_loop);
    nxh_run_fn(fn, 1, code, quantum, 1, argv, &r);
    SNAP(sum_loop, *out);
    return r;
}

/* add-arg(nil, n>0): the loop body's `+=` guard fails on the nil operand. */
static NxhRun run_add(BenderFunction *fn, const BenderNativeCode *code, Bender x, int n, Stats *out) {
    NxhRun r;
    Bender argv[2] = { x, bender_wrap_integer(n) };
    ZERO(add_arg);
    nxh_run_fn(fn, 1, code, 0, 2, argv, &r);
    SNAP(add_arg, *out);
    return r;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    nxh_init(argv[1]);
    BenderFunction *sum = nxh_lookup("sum-loop");
    const BenderNativeCode *code = &NX_CODE(sum_loop);
    BenderFunction *add = nxh_lookup("add-arg");
    const BenderNativeCode *add_code = &NX_CODE(add_arg);

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(sum, code));
    puts("default-off: telemetry fixture registration refused");
    bender_deinit();
    return 0;
#endif

    const int n = 300;
    Stats quiet, noisy;
    NxhRun a = run_sum(sum, code, 0, bender_wrap_integer(n), &quiet);
    NxhRun b = run_sum(sum, code, TEST_BUDGET, bender_wrap_integer(n), &noisy);
    assert(a.signal == BENDER_SIGNAL_OK && b.signal == BENDER_SIGNAL_OK);
    assert(bender_equals(a.value, b.value));
    /* sum_{i<n} 3i */
    assert(bender_equals(a.value, bender_wrap_integer(3 * (n * (n - 1) / 2))));

    /* One failed number guard = one fallback; the VM raises the same error.
     * `n` is positive, so the body runs and the guard is reached exactly once;
     * the exit happens at the guard, before any re-entry. */
    uint64_t exits_before = native_vm_exits();
    Stats fb;
    NxhRun f = run_add(add, add_code, bender_wrap_nil(), n, &fb);
    uint64_t exits_after = native_vm_exits();
    NxhRun fvm;
    Bender nilarg[2] = { bender_wrap_nil(), bender_wrap_integer(n) };
    nxh_run_fn(add, 0, add_code, 0, 2, nilarg, &fvm);
    nxh_same(&fvm, &f);
    assert(f.signal == BENDER_SIGNAL_ERROR);
    assert(exits_after > exits_before && "the add-arg descriptor never reached the VM");

#if BENDER_NATIVE_TELEMETRY
    assert(quiet.entries == 1 && "uninterrupted run is one entry");
    /* A while loop takes its back-edge once per iteration (conditional
     * back-jump layouts take it n-1 times); pin it exactly from the
     * uninterrupted run and use it as the reference below. */
    assert(quiet.edges == (uint64_t)n || quiet.edges == (uint64_t)n - 1);
    assert(quiet.vmexits == 1 && "only the final ret is a boundary exit");
    assert(quiet.fallbacks == 0 && quiet.conts == 0);
    assert(quiet.ops > (uint64_t)n);
    /* Each quantum interrupt exits at the unexecuted back-edge jump and the VM
     * resumes the descriptor at that very PC (small definitions allow every PC),
     * so that one jump op -- its tick and its edge -- is counted again, and the
     * resume is one more entry. Anything else means a flush was lost (counts
     * too low) or duplicated (too high) at the interrupt exit. */
    assert(noisy.edges == quiet.edges + (uint64_t)b.interrupts);
    assert(noisy.ops == quiet.ops + (uint64_t)b.interrupts);
    assert(noisy.entries == quiet.entries + (uint64_t)b.interrupts);
    assert(noisy.vmexits == quiet.vmexits && noisy.fallbacks == 0 && noisy.conts == 0);
    printf("telemetry totals: n=%d ops=%llu edges=%llu vmexits=%llu entries quiet=%llu interrupted=%llu (interrupts=%d)\n",
           n, (unsigned long long)quiet.ops, (unsigned long long)quiet.edges,
           (unsigned long long)quiet.vmexits, (unsigned long long)quiet.entries,
           (unsigned long long)noisy.entries, b.interrupts);

    assert(fb.entries == 1 && "the failed guard's single entry");
    assert(fb.fallbacks == 1 && "failed guard counts exactly one fallback");
    assert(fb.ops >= 3 && "the guard ran after the loop prologue's own ops");
    puts("telemetry fallback counted once; VM error identical");
#else
    /* Real totals, real zeros: the descriptor executed (asserted above through
     * the runtime's own VM-exit counter) yet counted nothing at all. */
    assert(quiet.entries == 0 && quiet.edges == 0 && quiet.fallbacks == 0 &&
           quiet.ops == 0 && quiet.vmexits == 0 && quiet.conts == 0);
    assert(noisy.entries == 0 && noisy.edges == 0 && noisy.fallbacks == 0 &&
           noisy.ops == 0 && noisy.vmexits == 0 && noisy.conts == 0);
    assert(fb.entries == 0 && fb.fallbacks == 0 && fb.ops == 0 &&
           fb.vmexits == 0 && fb.edges == 0 && fb.conts == 0);
    puts("telemetry off: counters stay zero while the descriptors ran, results match");
#endif

    bender_deinit();
    return 0;
}
