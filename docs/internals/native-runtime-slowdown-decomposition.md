# Native runtime slowdown decomposition

**AI-authored measurements and report, at the user's direction.** On this machine, the main slowdown is associated with the **native-enabled image in a native-capable runtime**, not a different runtime selected by the original comparison, and not runtime telemetry alone. A populated native registry can impose work on interpreted code even when no native executor enters. In binary-trees a registry descriptor is published despite an explicit registration refusal, and zero native entries are observed; the native image is 2.30× plain on the same runtime. The sampled interpreter repeatedly reaches lock-taking registry checks. These data strongly implicate registry gating, but **do not isolate the causal cost of its locks** from other image/runtime interactions. Fasta's frequent native transitions are a plausible additional cost, not a measured transition-only penalty. Do not attribute a numerical share of either gap to locks or transitions.

## Build matrix and experimental design

Runtime source is clean `git archive` of `123b55fdd7401f705c6086a097294e3630bc2bd9` in three independent roots under `/private/tmp/bender-decomp.NyZz2v`. Apple M2 Pro, macOS 26.6.2, Apple clang 21.0.0. R1: `make -j4`; R2: `make -j4 NATIVE_EXECUTORS=1`; R3: `make -j4 NATIVE_EXECUTORS=1 CFLAGS='-O2 -g -DBENDER_NATIVE_TELEMETRY=0'`. Make appends `-DBENDER_NATIVE_EXECUTORS` to `BUILD_CFLAGS`, so the command-line CFLAGS do not suppress it. There was no repository build-tree use or runtime source edit.

For each case the archived `build/bender --aot` built plain and `--native --no-auto-pgo` images; `BENDER_TOOLS` was the matching checkout tools and `BENDER_NATIVE_EXECUTORS=1` was set while generating **both**. Each AOT driver statically links its own checkout's `build/libbender.a`. The original `compare-tuples.py` builds both arms using the same `root/checkout/build/bender` and hence the **same archive**, and sets `BENDER_NATIVE_EXECUTORS=1` when running native but not plain. Source inspection shows this environment variable controls executor *generation*, not a runtime off switch for already generated descriptors: native_init publishes them unconditionally. A separate run with the variable unset consequently cannot be used as a native-disable control.

The five primary arms are R1 plain, R2 plain, R3 plain, R2 native, R3 native. The AOT driver compiles generated C separately without forwarding make's CFLAGS; consequently R3 native has runtime telemetry disabled but **generated native telemetry remains enabled**. Two additional controls for fasta and binary-trees use exactly the R2-generated image/native C and the AOT driver's `-O3 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off -w -DBENDER_AOT_NATIVE_INIT`, include paths and libraries: (1) link R1 archive (R1 native-image; native registration is inert); (2) link R3 with `-DBENDER_NATIVE_TELEMETRY=0` also on generated C (full-off). Their comparison against independently generated R3 native is not a perfectly matched C-source/compile pair, and control and matrix runs are separate. R1 native-image changes both runtime and descriptor availability, so cannot isolate a single operation.

Each case had one warmup per arm and seven sequential rounds; round order alternated and rotated, with `sysctl -n vm.loadavg` recorded at the start of each round. Each ratio resamples round indices together 10,000 times (seed 20261125), reporting the ratio of medians and percentile 95% interval. This captures sampling variation, not systematic drift, serial correlation, multiple comparisons, or arm-order confounding; seven rounds are limited. One-minute loads spanned 3.15–8.40 in the matrix, 2.42–5.39 in controls, and other activity was present. During binary-trees warmup and possibly early in its first round a short separate control compilation ran; interpretation is unchanged when considering this contamination, but intervals do not account for it.

All timed and warmup outputs and small-size profile runs passed the exit-status and SHA-256 oracle checks; perf fasta used the committed `.sha256`, binary-trees, k-nucleotide and mandelbrot the byte-hashed `.out` oracles. These `.out` references were absent from the original archived commit because of an ignore rule; the parent committed their existing bytes as `05674f1fd` during the run and the benchmarks used those same files read-only. The 400000 FASTA input, absent from the archive, was copied into each temporary checkout and verified against the archive's `e625b0d3c6a3a83de6a9ba2b38c31010494539375c09096359e4286f56beaee0` reference. Small profiles used `BENDER_NO_PROFILE=1 --work-profile`. Raw runs, generated C, logs and samples remain under the temporary root; [matrix and control JSON](native-runtime-slowdown-evidence/) preserve times, order, load and bootstrap results, with profile, binary and oracle hashes. No commit is made by this investigation.

## Median wall time and paired ratios

Times in seconds. Ratio confidence intervals are `[2.5%, 97.5%]`; values >1 mean the numerator is slower. The same-runtime native/plain comparison corresponds to the original campaign's contrast.

| Program (perf) | R1 plain | R2 plain | R3 plain | R2 native | R3 native | R2 native / R2 plain | R2 plain / R3 plain | R2 native / R3 native |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| fasta 700000 | 1.336 | 1.426 | 1.332 | 2.546 | 2.524 | 1.785 [1.716, 1.832] | 1.071 [1.007, 1.080] | 1.009 [0.966, 1.025] |
| binary-trees 16 | 2.169 | 2.331 | 2.278 | 5.368 | 5.344 | 2.302 [2.224, 2.402] | 1.023 [0.978, 1.072] | 1.004 [0.987, 1.019] |
| k-nucleotide input 400000 | 2.116 | 2.301 | 2.277 | 3.401 | 3.314 | 1.478 [1.394, 1.630] | 1.010 [0.950, 1.114] | 1.026 [0.900, 1.103] |
| mandelbrot 1600 | 2.044 | 2.160 | 2.143 | 1.465 | 1.457 | 0.678 [0.665, 0.682] | 1.008 [0.994, 1.024] | 1.006 [0.979, 1.034] |

R2 plain/R1 plain is respectively 1.068 [0.995, 1.090], 1.075 [1.027, 1.118], 1.087 [0.995, 1.134], 1.057 [1.047, 1.068]. Thus the native-capable runtime may have a modest plain-code cost here, but compiler layout and sampling noise also change; it is not the original same-runtime arm difference. The R3 native/R3 plain ratios are 1.895 [1.808, 1.925], 2.346 [2.290, 2.417], 1.455 [1.390, 1.725], 0.680 [0.656, 0.688].

### Additional seven-pair controls

| Program | R1 plain | R1 native-image | R1 native-image / R1 plain | R3 native | Full-off native | Full-off / R3 native |
|---|---:|---:|---:|---:|---:|---:|
| fasta | 1.312 | 1.261 | 0.961 [0.929, 0.990] | 2.386 | 2.216 | 0.929 [0.903, 0.935] |
| binary-trees | 2.051 | 2.018 | 0.984 [0.951, 1.001] | 5.177 | 5.170 | 0.999 [0.969, 1.029] |

For fasta, full-off is ~0.170 s faster than R3 native; this is about 16% of that control run's R3-native minus R2-plain gap (2.386−1.367 s), a descriptive ratio of median differences, **not** a causal attribution or CI, given differing generated inputs and comparison arms. Binary-trees shows no detectable full-off effect. The R1 native-image control is approximately plain speed in both cases; its low values are not evidence that the full native tier is beneficial, since the R1 archive refuses registration.

## Work profile and sampled C activity

Small-input profiles are activation diagnostics, **not** perf-sized work counts:

| Program | Interpreted dispatches | Native entries | VM exits | Native ops |
|---|---:|---:|---:|---:|
| fasta | 286,046 | 59,642 | 59,317 | 432,369 |
| binary-trees | 2,588,848 | 0 | 0 | 0 |
| k-nucleotide | 391,583 | 40,218 | 39,934 | 387,179 |
| mandelbrot | 809,171 | 44,779 | 40,000 | 17,721,946 |

Fasta and k-nucleotide have many entries/exits relative to native ops; mandelbrot does much more native work per entry. This is consistent with amortization but does not measure transition costs. For binary-trees stderr says `available 1 frame executors` followed by `registration refused id=3`: the generated native_init still publishes one descriptor into the lazy registry, separate from failed eager attachment.

macOS `sample <pid> 5 -mayDie` captured the directly launched perf native-R2 binaries, after a 0.2 s delay; both stdout hashes matched the oracle. Fasta ended before 5 s (1,669 main-thread stacks); binary-trees supplied 4,248. Shares below are top-of-stack self counts divided by those stack totals, not causal time or mutually exclusive categories of inclusive stack activity; the system can sample waiting and instrumentation overhead. `vm_native` is a macro within `run_vm`, not a separate symbol, and telemetry increments are likewise not separately symbolized. The call trees show registry count/generation under `run_vm`, and pthread mutex calls under those paths.

| Top-of-stack symbol | fasta count (% of 1,669) | binary-trees count (% of 4,248) |
|---|---:|---:|
| `run_vm` | 346 (20.7%) | 941 (22.2%) |
| `pthread_mutex_lock` | 236 (14.1%) | 887 (20.9%) |
| `pthread_mutex_unlock` | 102 (6.1%) | 536 (12.6%) |
| registry count / generation | 45 / 36 (2.7% / 2.2%) | 179 / 151 (4.2% / 3.6%) |
| lock / unlock dynamic stubs | 35 / 29 (2.1% / 1.7%) | 174 / 131 (4.1% / 3.1%) |
| `nx_3` / `nx_8` executors | 156 / 54 (9.3% / 3.2%) | below reporting threshold |
| `bender_native_trampoline` | 55 (3.3%) | below threshold |
| `native_ret_pop_impl` | 47 (2.8%) | below threshold |
| `bender_gcalloc` / `bender_sweep_list` / `bender_gc_barrier` | each below threshold | 115 / 53 / 41 (2.7% / 1.2% / 1.0%) |
| `bender_slab_page_for` | below threshold | 162 (3.8%) |

These are selected symbols, not an exhaustive partition. For example `kevent` is 103/1,669 and 184/4,248, and TLS lookup is 102 and 74; GC includes additional functions and allocation helpers. The native samples include runtime initialization/other paths, so do not sum generic mutex samples into a precise registry-lock share.

## Hypotheses and campaign baseline

- **H1, native runtime universally slower due to telemetry:** not supported as an explanation of the native/plain gap. R2 versus R3 runtime-telemetry-off changes are small or uncertain in these samples while the large native penalty persists. Full generated-code telemetry removal reduces fasta in the control comparison but leaves a large gap; no detectable binary effect. R2 plain can be modestly slower than R1 plain, but not enough to explain the same-R2 binary gap.
- **H2, arms link different runtimes:** false for the original harness: they statically link the same archive from the same checkout. Distinct R1/R2 builds here are deliberate controls.
- **H3, transition overhead dominates:** unproven. Entry/exit churn and executor/trampoline samples show real transitions for fasta and k-nucleotide, but do not price them or isolate them from registry checks and other changed execution. Binary-trees' zero entries rules this explanation out for that case.
- **H4, native image/registry/guard behavior:** supported as a combined effect. R2 native versus plain is 2.30× for binary despite no entries, and R1 native-image is approximately R1 plain; source shows that when the registry is nonempty and a function lacks native code, `vm_native()` checks `bender_native_registry_count()` and `bender_native_registry_generation()` at each interpreted dispatch, each taking/releasing a registry mutex. Per-generation attachment attempts themselves are gated. Samples show the registry and mutex activity; they are not an intervention proving what fraction of the 3.04 s median R2 binary gap those checks cause. No claim is made about refusal-scan cost separately. Measure a correct future change in a fresh paired benchmark to establish causal shares.

For the four measured programs, use **R2 plain** as the existing native-capable-runtime baseline for fasta, binary-trees and k-nucleotide, and **R2 native** for mandelbrot. R1 plain is an additional default-runtime reference, not the original harness's plain arm. Across the other programs in the prior baseline, use their *observed faster arm* provisionally: plain for revcomp, native for nbody, spectralnorm and fannkuch; regex-redux is effectively tied (1.0993 vs 1.0983 s), so report both rather than asserting a winner. These are campaign choices, not remeasurements of those five cases, and the prior baseline's source and SBCL algorithms have the fairness limitations documented there. Do not use R1 native-image or full-off as the normal shipping baseline without separately deciding the intended build configuration.
