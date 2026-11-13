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
 *    same error as without the descriptor);
 *  - with BENDER_NATIVE_TELEMETRY=0 the counters stay zero and results match.
 *
 * Built against the generated native.c/ids.h from test/fixtures/native-op-cost.ben. */
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-op-cost-harness.h"

typedef struct { uint64_t entries, edges, fallbacks, ops, vmexits, conts; } Stats;

#if BENDER_NATIVE_TELEMETRY
#define SNAP(name, st) do { (st).entries = NX_STAT(name, entries); (st).edges = NX_STAT(name, edges); \
    (st).fallbacks = NX_STAT(name, fallbacks); (st).ops = NX_STAT(name, ops); \
    (st).vmexits = NX_STAT(name, vmexits); (st).conts = NX_STAT(name, conts); } while (0)
#define ZERO(name) do { NX_STAT(name, entries) = NX_STAT(name, edges) = NX_STAT(name, fallbacks) = \
    NX_STAT(name, ops) = NX_STAT(name, vmexits) = NX_STAT(name, conts) = 0; } while (0)
#else
#define SNAP(name, st) memset(&(st), 0, sizeof (st))
#define ZERO(name) ((void)0)
#endif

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

int main(int argc, char **argv) {
    assert(argc == 2);
    nxh_init(argv[1]);
    BenderFunction *sum = nxh_lookup("sum-loop");
    const BenderNativeCode *code = &NX_CODE(sum_loop);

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

    /* One failed number guard = one fallback; the VM raises the same error. */
    Stats fb;
    NxhRun f = run_sum(sum, code, 0, bender_wrap_nil(), &fb);
    NxhRun fvm;
    Bender nilarg[1] = { bender_wrap_nil() };
    nxh_run_fn(sum, 0, code, 0, 1, nilarg, &fvm);
    nxh_same(&fvm, &f);
    assert(f.signal == BENDER_SIGNAL_ERROR);
    assert(fb.fallbacks == 1 && "failed guard counts exactly one fallback");
    puts("telemetry fallback counted once; VM error identical");
#else
    assert(quiet.entries == 0 && quiet.edges == 0 && quiet.ops == 0 && quiet.vmexits == 0);
    assert(noisy.entries == 0 && noisy.edges == 0 && noisy.ops == 0 && noisy.vmexits == 0);
    puts("telemetry off: counters stay zero, results match");
#endif

    bender_deinit();
    return 0;
}
