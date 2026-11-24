# Native registry dispatch fast-path results

**AI-authored measurement and report**, at user direction. Lower time ratios are faster.

Baseline: HEAD `988f45e9e1723fd0409d56b8afe7640fb4165db8`; patched checkout differs only in native_registry.c, native_registry_internal.h and vm.c. Both runtimes built separately with `make -j4 NATIVE_EXECUTORS=1`. Apple M2 Pro, macOS 26.6.2 (25G83), Apple clang 21.0.0. Runs on the requested idle machine; no CPU affinity or thermal controls.

Build and preflight: `python3 bench/benchmarksgame/compare-tuples.py build ROOT --arms plain,native --programs fasta,binary-trees,k-nucleotide,mandelbrot,spectralnorm,nbody,fannkuch,revcomp,regex-redux --size perf`, then identical `check`, separately for baseline and patched roots. Generated input `expected/input.400000.fa` copied into each archived checkout. Preflight validated both arms for all cases.

Measurement: `python3 docs/internals/native-registry-fastpath-benchmark.py ROOT fasta,binary-trees,k-nucleotide,mandelbrot,spectralnorm,nbody,fannkuch,revcomp,regex-redux`. Three arms (baseline native, patched native, patched plain), one warmup and seven measured pairs per workload, rotating arm order each pair. Every run checked exit status and SHA-256 against independent `expected/perf` reference; pair load averages and raw nanosecond times are in the accompanying JSON. Bootstrap: 10,000 resamples of paired log ratios, deterministic seed 20261130, 2.5th–97.5th percentile; ratios are geometric means of paired ratios, not ratios of the median columns. Timings include process launch and I/O; the confidence intervals reflect within-run sample variation, not systematic errors, scheduling, or thermal drift.

| Workload | Baseline native median s | Patched native median s | Patched plain median s | Patched/native baseline (95% CI) | Patched native/plain (95% CI) |
|---|---:|---:|---:|---:|---:|
| fasta | 2.473 | 1.688 | 1.370 | 0.685 [0.680, 0.691] | 1.206 [1.150, 1.247] |
| binary-trees | 5.407 | 2.363 | 2.272 | 0.434 [0.424, 0.445] | 1.035 [1.007, 1.062] |
| k-nucleotide | 3.825 | 2.771 | 2.372 | 0.726 [0.682, 0.768] | 1.156 [1.090, 1.226] |
| mandelbrot | 1.450 | 0.907 | 2.157 | 0.619 [0.610, 0.629] | 0.419 [0.412, 0.427] |
| spectralnorm | 23.827 | 23.946 | 72.552 | 1.001 [0.992, 1.010] | 0.330 [0.328, 0.333] |
| nbody | 10.824 | 10.839 | 12.172 | 0.990 [0.959, 1.016] | 0.896 [0.889, 0.903] |
| fannkuch | 3.913 | 3.439 | 4.578 | 0.882 [0.769, 0.976] | 0.715 [0.596, 0.799] |
| revcomp | 0.355 | 0.354 | 0.335 | 0.950 [0.911, 0.990] | 1.028 [0.966, 1.077] |
| regex-redux | 1.097 | 1.098 | 1.105 | 1.006 [0.986, 1.034] | 0.993 [0.963, 1.029] |

The initial hotspot workloads show lower candidate native wall times; spectralnorm, nbody and regex-redux intervals include parity. The measured effects should not be generalized beyond this host and run. Revcomp and fannkuch exhibit substantial sample variation; see raw evidence. The hint intentionally weakens unsynchronized dispatch observation, does not grant descriptor access, and does not repair the pre-existing saturated-generation poison/cache limitation or cross-VM late-first-publication TLS limitation.

Artifact root: `/private/tmp/bender-fastpath-bench.QAXyGEW0` (build/preflight logs and images). The saved evidence is the adjacent AI-authored JSON and driver; no code or result was committed during this task.

## Tests and waivers

AI-authored focused tests now cover interpreted misses followed by synchronized publication and native entry; publication from a C callback within an active loop; a fiber parked at a backward conditional jump and resumed after publication; and a deterministic publication in the gap after the hint mismatch and before the locked count recheck. The gap uses a one-shot hook compiled only with `BENDER_NATIVE_REGISTRY_TEST`. Tests also cover fixed-generation attempt bounds, duplicate ambiguity, capacity refusal, local invalidation and restore, and the pre-existing saturated cached-miss poison limitation. The attempt counter does not count every locked getter or known lookup.

The user waived new warmed known-call cache characterization because known-call logic and its locked getters are unchanged by this patch. This waiver does not assert that the pre-existing saturated poison/known-cache limitation is fixed.

On Apple clang, the normal focused target and expanded TSAN target passed. The full focused suite also passed with `REGISTRY_TEST_CFLAGS='-O1 -g -U__GCC_ATOMIC_INT_LOCK_FREE'`; preprocessing `src/core/native_registry.c` with that flag confirmed the hint returns `bender_native_registry_generation()` (the locked fallback). With the test macro off, `otool -s __TEXT __text` of the registry object was byte-identical to an otherwise identical source with the hook removed. The focused tests are prerequisites of `test-executors`; TSAN remains a separate target. No new benchmark measurements were made for these tests.
