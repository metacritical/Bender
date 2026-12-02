# Next compiler experiments: Julia microbenchmarks

AI-authored engineering plan, following the user's direction to keep offline
AOT first-class, preserve workload semantics, and integrate verified gains.
The [eight-workload panel](../../bench/micro/matrix-index/suite-results.md)
and [matched VM/JIT/Julia reduction](../../bench/micro/desktop-jit/matched-reduction.json)
are the baselines. Do not splice results from different panels to score a win.

1. **Attribute the reduction gap.** The measured warm gap for 100,000 terms
   was ~98 µs (188 µs JIT vs 90 µs Julia). In one installed native unit,
   measure how much elapsed time scales with physical re-entry count. Count
   selections and native entries, and separately sample scheduler handoff,
   revalidation and strip re-entry. Alternative budgets/no-timeslice are
   sensitivity controls, never a faster production result. Pursue register
   carry only with the real 200-credit schedule, original unretired latch
   retry, complete published slot state, normal interrupt priority and a
   demonstrated uncontested selection.
2. **Reduce matrix preparation and temporary storage.** Match the existing
   RNG values and stream position. Compare generating, filling and zeroing
   separately from DGEMM. For small matrices, preserve both Gram-product
   trace vectors, test contiguous scalar storage and views for block assembly,
   and check every trial. A lazy compiler must measure full demand for the
   scored port; selected-cell and shape-only demands belong in separate
   tests. Share lowering between AOT and JIT.
3. **Measure profitability, not just hotness.** On the measured arm64 host,
   ~350 ms of tiering cost divided by ~1.23 ms saved per long reduction call
   suggests ~285 *subsequent* calls as a starting estimate. A short leaf that
   is slower warm has no time-based crossover. Measure realized cold and
   warm costs across shapes and repeated invocations; prioritize installed
   AOT code. Validate any automatic policy on held-out inputs before changing
   defaults.

For each candidate report warm kernel, compile/load costs, whole process,
correctness evidence, scheduling behavior and regressions. Keep the nine
Benchmarks Game workloads separate.
