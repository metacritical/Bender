# AI-authored census regression investigation

Baseline: 3b703c9e5. Both baseline and corrected diagnostic builds use
`-DBENDER_GC_PRESSURE_ORACLE=1 -DBENDER_NURSERY_COUNT=1`, and runs set both
corresponding environment variables to 1, BENDER_LANES=0, BENDER_HEAP_VERIFY=1,
and BENDER_GC_VERIFY=1. Each suite was run in arenas 0 and 1.

All twelve baseline suites pass. All twelve corrected suites pass. Therefore
none require an RSS/size-overhead exclusion or a pre-existing-failure exemption.
The failures reported against the original census are category (b), introduced
by the census: arena-rss, arena-trim, arena, barrier-pages,
deep-compile-overflow, env-queue, minor, queued-fiber-mark, shallow-mark-order,
slab-pages, stress, and strict-slot-reuse.

The census omitted `bender_vm.sweep_pending[3]`: live death-migration chains
retained after a fiber dies. See gc_sweep.c's migration into sweep_pending and
the independent physical recount in gc_sweep_heaps.c:279-302. Omitting these
identities undercounts both physical occupancy and marked headers relative to
the first-stamp ledger. The correction enumerates those chains and blocks
reclamation of their pages as debt, just like quarantine. No invariant was
weakened and no collection mode was exempted.

The cap fixture now computes its budget from sizeof(BNState), permitting only
control storage and deliberately rejecting dynamic tables. The real integration
fixture runs four actual procs under the event loop, exports tuple/string arrays
through a channel, retains them across collection, and checks that physically
occupied owner-attributed and mixed pages really exist without changing flags.

Focused nursery recorder, walk, ledger mutations, narrow-global, synthetic census
and real census fixtures pass in both arenas. PAGE_DROP, PAGE_DUP, OWNER_FILTER,
and IGNORE_WEAK census mutants all abort with their intended diagnostics in both
arenas. The synthetic census fixture passes AddressSanitizer in both arenas.
Default executable __text is byte-identical to baseline (709612 bytes; SHA256
fce1c7b599d51625967d3c7460ecc76469a3888f48c6b4e59e39e4f60df442e6).
The separate runner owns final full gates.
