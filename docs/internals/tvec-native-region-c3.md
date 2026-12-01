# Exact count typed-vector strips: commit 3 evidence
AI-authored implementation, experiments and report. User direction authorizes default-off v1 count strips only.
## Design
`BENDER_NATIVE_TVEC_STRIPS=1` is read only by the lazily loaded region emitter; REGION and TVEC remain required. Exact-version-1 poll-view acquisition is the positive count capability. An invocation-local volatile count snapshot chooses `m=min(4096,floor((remaining-1)/p))`; disabled quantum uses 4096. Existing `room(m*p)` remains authoritative, and actual prefix A includes each pre-load callable poll and latch. Every exit consumes A. No-room paths use boxed original-PC polls. No pointer crosses a strip boundary; boundary state is materialized, and receiver guards rederive borrows. No-interrupt/unsupported capability uses boxed execution. Future time mode must reject this capability.
## Post-write-through rebase (HEAD 2c814c346)
AI-authored rebase and validation. HEAD now writes every successful non-receiver raw definition through using the shared conversion (`tools/native-tvec-resident.ben:111–116`). Reviewed c3's strips-only branch publication was a strict subset and is removed rather than duplicated. Unexecuted definitions still leave boxed slots untouched. Revision v2 removes the carried latch/current-map merge: a previous numeric latch type could overwrite a newer path-only boxed boolean. Write-through already preserves these values and their types; leaves retain only the conservative exact current-PC must-map flush (`tools/native-tvec-resident.ben:20–27`). The now-unused `nrdone` is also removed. The AI-authored `changing` fixture attempts precisely this case: numeric initialization, conditional boolean definition and use, then numeric overwrite; census confirms an admitted region PCs4–14. Its slot3 is boolean before PCs10/11, absent at the PC12 join, then numeric at latch14. An isolated v1-merge experiment with this same fixture, STRIPS=1, quantum disabled and forced deopts12/13 matched VM at both PCs (8207 for both kinds): it is a hazard-shape regression attempt, not a demonstrated wrong-output reproducer. At PC12 the numeric load immediately overwrites the clobbered value; PC13 is already numeric. The hazard is removed by construction, without claiming observed wrong output.

The write-through suite now requires a positive nonzero executor-registry diagnostic before accepting each execution, rather than allowing an inert runtime to pass. Strip replay already requires successful registration and positive region/strip telemetry.

The replacement `strip-writethrough-disabled` mutant removes immediate definition writes in resident strip blocks while preserving leave/latch map flushes (`test/native-tvec-strips-mutants.py:15–26`). In v1 it was caught with quantum disabled by branch fixture VM result 1 versus mutant native 99. After removal of the carried merge, v2 catches it even earlier on the s32 one-trip case: VM result 1 versus mutant native 0. The original conditional-definition write-through mutant is also caught with strips enabled.

Post-rebase validation used `NATIVE_EXECUTORS=1`, private `BENDER_AOT_TEST_ROOT=/tmp/tvec-c3-rebase-tests` and `XDG_CACHE_HOME=/tmp/tvec-c3-rebase-cache`: all trips/budgets below, full replay traces, external injection during a strip and already pending, boundary GC, capability refusal/no-interrupt, forced deopt PCs3–9, five strip mutants, three region mutants, planner/census and resident fixtures passed. The write-through fixture under STRIPS=1 passed every resident PC3–13, budgets2/3/7, its mutant, and generated-code ASan/UBSan. Boundary-GC generated-code ASan/UBSan also passed with only the known custom-stack warning. Golden passed. Nine benchmark `native.c` files with STRIPS unset were byte-identical against a separately built full HEAD worktree (REGION=1 and TVEC=1 on both sides). No bench/ files changed.

### Revision v2 validation
Private test/cache roots were `/tmp/tvec-c3-v2-tests` and `/tmp/tvec-c3-v2-cache`. Full strips/resident replay, five strip mutants, three region mutants, deopts3–9, planner and golden492 passed again. The expanded write-through fixture passed every resident PC3–14 under STRIPS=1 at all budgets0/2/3/7/4095/4096/4097/8191/8192/8193/20000, generated ASan/UBSan and its conditional-definition mutant. Budget0 means `BENDER_TIMESLICE=0`, not a zero compile-time budget. An actual default `make` build made the write-through script fail exit1 at its positive-registry assertion; restoring `NATIVE_EXECUTORS=1` restores success. The strip driver linked to a default runtime independently failed registration with exit134, so it was already non-vacuous.

### Revision v2 default count budget200 measurements
AI-authored measurement on the final v2 emitter (carried merge removed), after the validation matrix. Perf inputs fannkuch-tvec10 and nbody-tvec5,000,000; three alternating pairs region/strips, strips/region, region/strips; O2, strict FP and the same executor-enabled runtime. Outputs exact. One-minute load 6.74–9.97; host activity remains uncontrolled, so these are observations rather than broad speedup claims.

| Benchmark | Mode | Runs (seconds) | Median |
|---|---|---|---|
| fannkuch-tvec | region | 4.056, 3.131, 3.140 | 3.140 |
| fannkuch-tvec | region+strips | 3.218, 2.639, 2.506 | 2.639 |
| nbody-tvec | region | 14.872, 12.884, 12.946 | 12.946 |
| nbody-tvec | region+strips | 13.532, 12.125, 12.083 | 12.125 |

Median region/strips ratios: 1.190x and 1.068x. Raw samples and per-run load: `/tmp/tvec-c3-v2-measure/results.json`. Validation logs `/tmp/tvec-c3-v2-{strips,resident,mutants,region-mutants,deopts,writethrough,planner,golden,default-writethrough,default-strips,oldmerge}.log`.

### Current-tree fannkuch pilot (diagnostic only)

AI-authored measurement at `ac3ab662e`, Darwin arm64, Apple Clang 21. Built one executor-enabled checkout and two `--aot --native --no-auto-pgo` images from the unchanged `fannkuch-tvec.ben`. Both set `BENDER_NATIVE_EXECUTORS`, `BENDER_NATIVE_TVEC` and `BENDER_NATIVE_TVEC_REGION` to `1`; bounds, its hoist alias, divide and region-divide were all `0`. Only `BENDER_NATIVE_TVEC_STRIPS` differed at generation. Both images registered two frame executors and contained 33 s32 resident labels; only the strip image emitted the 10 strip room checks. Ran size 10 with `BENDER_TIMESLICE=1` (default count budget 200) and `BENDER_NO_PROFILE=1`, serially with one discarded warmup pair and six alternating pairs. All 14 outputs matched frozen `fannkuch.10.out` byte for byte (SHA-256 `26f4debed9b9f8db7609e17f35756a3f72c1d85d40977a4377a1ef34ffc4d4c8`).

| Pair | Order | Resident user s | Strips user s | Resident wall s | Strips wall s |
|---|---|---:|---:|---:|---:|
| 1 | resident, strips | 2.73 | 2.32 | 2.796 | 2.382 |
| 2 | strips, resident | 2.76 | 2.33 | 2.862 | 2.405 |
| 3 | resident, strips | 2.75 | 2.29 | 2.825 | 2.329 |
| 4 | strips, resident | 2.73 | 2.27 | 2.778 | 2.315 |
| 5 | resident, strips | 2.73 | 2.28 | 2.782 | 2.323 |
| 6 | strips, resident | 2.74 | 2.31 | 2.793 | 2.391 |

Geometric mean of paired resident/strip ratios: **1.191× user CPU** (95% paired bootstrap percentile interval 1.184–1.199) and **1.190× wall** (1.178–1.202); 10,000 resamples from the six log-ratios. These describe this small sample, not host-controlled promotion evidence. One-minute load was 14.3–17.0 on a 12-logical-CPU host, with other busy processes. This shows a whole-program strip gain on this workload under these conditions. It neither identifies a minimum profitable trip count nor establishes SBCL parity. Raw runs, environment, image hashes and the runner are in `/private/tmp/tvec-strip-study.c3VHOB/`; `pilot.json` SHA-256 is `471dd427cdf1f98d7f59a8062bc73390dada41510c86484017a6f28ca67a3fe6`.

### Fixed-trip sweep on the same revision (diagnostic only)

AI-authored synthetic direct s32 read/store and f64 callable sum kernels, with original poll charges of one and two per completed iteration, respectively. Compared the same native region/strip arms as above, with both default time slicing (count budget 200) and cooperative operation (`BENDER_TIMESLICE=0`). For each shape, mode and trip count (1, 2, 4, 8, 16, 32, 64, 128, 4096, 4097), used `floor(8,000,000 / trips)` calls and four alternating pairs. All 320 measured outputs and two warmups matched the analytical sum and, for direct, the final destination checksum. All images reported three available frame executors. Each arm also emits a resident region for the driver's final checksum walk (once per direct run), so these are whole-process kernel-shape observations, not isolated costs of individual strips.

| Shape and mode | 1 trip | 2 trips | 4 trips | 8 trips | 128 trips | 4097 trips |
|---|---:|---:|---:|---:|---:|---:|
| Direct, count | 0.931 | 1.015 | 1.167 | 1.317 | 2.310 | 2.746 |
| Direct, cooperative | 0.943 | 1.033 | 1.188 | 1.444 | 2.667 | 3.500 |
| Callable, count | 0.960 | 0.962 | 1.110 | 1.727 | 2.494 | 2.579 |
| Callable, cooperative | 0.935 | 0.983 | 1.148 | 2.000 | 3.834 | 5.000 |

Ratios are geometric means of paired user CPU resident/strip time, greater than 1 favors strips. One-trip direct lost in every pair; the two-trip result depended on shape and included ties. Four and more trips favored strips in all measured pairs, but three trips were not tested. Host one-minute load was 14.0–16.3, there were only four pairs per cell, and several longer stripped runs took just 0.01–0.02 s at the timer's reporting resolution. Do not use those ratios as precise speedups. Source, generated image hashes, runner and raw data are under `/private/tmp/tvec-trip-sweep.26DXxl/`; `sweep.json` SHA-256 is `47d460e2810cbb582d9d3e6ee7244960b39fef6d764b473ec1f983b78d32cebe`.

**Decision:** leave the threshold and defaults unchanged. Total trip count amortizes entry/exit and may span multiple strips; neither it nor the cap derived from the remaining quantum is the actual length of a reserved strip. In particular a one-trip loop can be slow with a large cap. Before proposing a gate, collect an untimed joint production census of region and kind, poll charge, requested cap, actual complete iterations and polls consumed, exit reason, refusal and boxed tails. Check whether a cheap predicate predicts savings given that distribution, then measure it uninstrumented on a quiet host with longer samples. No result here establishes SBCL parity.

### Untimed production strip census (same revision)

AI-authored, scratch-only generated-C instrumentation on `ac3ab662e`; no runtime or generator source changes. Keyed observations by executor, region header, kind, requested cap, completed latches, consumed polls and exit class (full cap, forward, partial). The initial cap is read only after successful room reservation, and completed latches are `cap - nrm` at each consume. Per accepted strip, verified `0 ≤ completed ≤ cap ≤ 4096` and `p × completed ≤ polls < p × (completed + 1)`, with full-cap exits consuming exactly `p × cap`. At run end every successful reservation had one final record, and each instrumented header arrival took either an accepted strip or the shared boxed header. Boxed-header counts are entries, not all downstream boxed operations. Partial exits can do useful work even if they never reach the latch. Independent review of the instrumentation seams distinguished those exits and valid zero-latch termination from reservation refusal.

Verified with direct and callable synthetic cases at 1, 4, 4096 and 4097 trips, 31 repetitions each in cooperative mode. Checked exact outputs and expected counts, including a full 4096-latch strip followed by a zero-latch termination check. Production runs used count mode (budget 200), unchanged CLBG perf inputs, strips on and bounds hoist off; all stdout matched the frozen files byte for byte. The N-body shared-division row builds both runtime and generated C with `BENDER_NATIVE_DIVIDE_SHARED=1` and sets `BENDER_NATIVE_DIVIDE=1` at runtime. The unavailable row uses the same emitted region but lacks the compile-time capability; setting the environment flag alone reproduced its exact counts.

| Workload | Accepted | Actual <4 latches | Cap <4 | Cap ≥4 and actual <4 | Boxed-header entries |
|---|---:|---:|---:|---:|---:|
| Fannkuch 10 | 36,561,642 | 26,831,772 | 1,355,247 | 25,476,525 | 1,802,778 |
| N-body 5,000,000, shared division available | 33,190,968 | 25,753,781 | 8,065,329 | 17,688,452 | 8,592,968 |
| N-body 5,000,000, shared division unavailable | 73,140,732 | 68,693,495 | 23,140,708 | 45,552,787 | 8,592,968 |
| Spectralnorm 5500 | 139 | 0 | 0 | 0 | 138 |

**Threshold decision:** do not pursue a minimum-cap gate as a proxy for actual work. A `cap ≥ 4` cutoff would still admit 95% of the observed <4-latch Fannkuch strips and 69% of the corresponding shared-division N-body strips at the original boundary states. These percentages are classification evidence, not a simulated post-change trace or a claim that all short strips lose. Spectralnorm's strips cover only the admitted final reduction, not its main matrix work. In N-body the unavailable build had 44,974,873 partial pair-region exits at zero latches and seven charged polls; the shared build had no partial exits and completed 44,974,873 latches at that same region. This makes division capability a required control for future N-body comparisons. Leave runtime and defaults unchanged; only revisit a threshold if an independently justified trip-count predicate predicts realized work without changing exact fallback or polling behavior. No instrumented timings were used.

Raw census, scripts and validated summaries: `/private/tmp/tvec-strip-census.U8WbhP/`; `verified-summary.json` SHA-256 `9e87797038338f3f4b1d245338d1f598a021ee4a7c65d65f7023f2c95ff66f4b`.

### Division capability preflight experiment (not promoted)

AI-authored scratch-only A/B on `ac3ab662e`. Tried bypassing a division-containing strip when shared division is unavailable, before its reservation, jumping to the same boxed header. Only the two actual division bodies in N-body (and one synthetic prefix body) were changed; the original per-division checks and exits remained. Independent source review found the preflight could be tested without adding conceptual polls or skipping boxed prefix effects. It did not certify the complete PC/quantum replay matrix.

Compared compile-time unavailable, shared-build runtime-disabled, and shared-build runtime-enabled variants. Symbol checks confirmed the expected build capability. All 12 synthetic runs (two arms × three capabilities × count/cooperative) matched the VM, including zero trips, receiver faults, stores preceding faults, and exact vector bytes. All six capability/arm N-body checks at 5,000,000 steps and the eight timed runs matched frozen stdout. Both arms registered native executors. No generator or runtime source was changed.

Four alternating pairs on the compile-time-unavailable build yielded baseline/preflight **0.997× user CPU** (descriptive 95% paired bootstrap interval 0.992–1.003) and **0.997× wall** (0.990–1.004). One-minute load was 9.7–12.7 on 12 logical CPUs. This gives no evidence of a worthwhile gain despite the frequent partial exits in the census: earlier fallback also gives up the native strip's executed prefix. Do not promote the check or broaden the experiment; no default change. Raw artifacts: `/private/tmp/tvec-div-entry.vMiZJl/`; `paired.json` SHA-256 `f8d933d724615b61cec2fdcbfe41090577515aba1468c4969f397c1406971a6c`.

### Matched N-body strips with shared division (diagnostic only)

AI-authored comparison at `ac3ab662e`, Darwin arm64, 5,000,000 steps. Both timed executables link the **same** `shared.o` (with `BENDER_NATIVE_DIVIDE_SHARED=1`) and identical launcher C to remove noise from the separately generated registry-name ordering. Both use `-O2 -ffp-contract=off`, exact core `sqrt` and shared division, count budget 200, `BENDER_NATIVE_DIVIDE=1` at execution, and no profiling/PGO. At generation only `BENDER_NATIVE_TVEC_STRIPS` differs; both retain TVEC/REGION/REGION_DIV and turn bounds/hoist off. Executor inventory and linked/protected/continuation/name metadata matched. This compares the whole strip treatment (including different re-entry/code shape) and is not a comparison against the older C3 region admission.

Separate untimed witnesses registered five frame executors in each arm. Without strips the pair, position and offset regions entered 75,000,000, 29,874,371 and 6 times, with zero strip reservations. With strips these counts were 27,512,563, 5,678,392 and 1, with 33,190,968 reservations across all regions. Both witness outputs, both warmups and all 12 uninstrumented timed outputs matched the frozen reference bytes (SHA-256 `a209785651d3f855b56ffcac6bce1eda49dff67124f34418aedd4ddb91c384c8`).

| Pair | Order | Resident user s | Strips user s | Resident wall s | Strips wall s |
|---|---|---:|---:|---:|---:|
| 1 | resident, strips | 8.13 | 6.25 | 8.267 | 6.372 |
| 2 | strips, resident | 8.14 | 6.29 | 8.283 | 6.407 |
| 3 | resident, strips | 8.18 | 6.24 | 8.336 | 6.358 |
| 4 | strips, resident | 8.18 | 6.25 | 8.345 | 6.364 |
| 5 | resident, strips | 8.17 | 6.31 | 8.328 | 6.535 |
| 6 | strips, resident | 8.15 | 6.23 | 8.298 | 6.334 |

Paired geometric mean resident/strip ratios: **1.303× user** (descriptive 95% bootstrap interval 1.298–1.308), **1.299× wall** (1.288–1.309), 10,000 draws from six log-ratios. One-minute load varied from 8.1 to 16.8 on 12 logical CPUs. The repeatable gain in this configuration strengthens the case for retaining opt-in strips; it does not establish an SBCL comparison, a minimum cap or default readiness. Repeat under quiet-host controls for a promotion decision. Raw measurements, coverage witnesses and image hashes: `/private/tmp/tvec-shared-strips.P7eic2/`; `paired.json` SHA-256 `f5740d7fb562739e4dfc723e1510f23b0ea973f4e39fefddcadaa8604a0746f2`.

### N-body SBCL parity checkpoint (diagnostic, frozen campaign size)

AI-authored matrix at `ac3ab662e`, Darwin arm64, SBCL 2.6.11; 5,000,000 steps is the repository's frozen perf case, below the CLBG size. Four serial order-balanced blocks after one warmup block, all **40** outputs byte-identical to `expected/perf/nbody.5000000.out`. Compared the unchanged canonical source, unchanged typed-vector source, and the two existing SBCL translations. Canonical native uses the standard `--native --no-auto-pgo` build; typed native reuses the exact linked strip image above (shared division, exact `sqrt`, bounds off). Canonical and typed VM/plain arms do not use native lowering. The "as-shipped" SBCL translation uses general boxed vectors and safety 3; the best-effort translation uses specialized double arrays and safety 0. This is implementation-level comparison, not representation- or safety-matched compiler timing.

| Arm | Median process wall (s) | Paired wall ratio vs shipped | Paired wall ratio vs best |
|---|---:|---:|---:|
| Bender canonical VM | 11.945 | 1.388 | 42.48 |
| Bender canonical plain AOT | 11.812 | 1.370 | 41.95 |
| Bender canonical native AOT | 10.737 | 1.246 | 38.15 |
| Bender tvec VM | 15.597 | 1.811 | 55.43 |
| Bender tvec plain AOT | 15.546 | 1.816 | 55.58 |
| Bender tvec native AOT, opt-in strips + division | 6.469 | **0.749** | **22.94** |
| SBCL as shipped | 8.623 | — | — |
| SBCL best-effort | 0.281 | — | — |

Ratios are geometric means of within-block process-wall ratios; lower is better. For opt-in native tvec the descriptive 95% paired bootstrap intervals were 0.748–0.751 versus shipped and 21.77–24.17 versus best. The standard SBCL harness separately measured 8.582 s and 0.242 s median in process, from after FASL load through `game-main` and output flush; these are **not** denominators of the Bender whole-process ratios. One-minute load 4.1–12.0 on 12 logical CPUs and four blocks do not constitute quiet-host qualification. Raw samples, commands, output checks, and hashes: `/private/tmp/nbody-parity-check.TvFLVn/`; `paired.json` SHA-256 `bc7f6d64085562b61141f5b4cd690298b3ed9844509dc60d272b7f046addee3b`.

**Disposition:** opt-in native tvec beats the shipped arm on this case, but does not approach best-SBCL. The tvec source alone is slower than the ordinary-array source in both VM and plain AOT, so do not replace the canonical benchmark or present that source variant as a general speedup. The large best-arm gap is not evidence that another strip cap change would suffice; use per-body attribution of the qualified image rather than repeating strip-only timing. No ABI, default, or campaign parity claim follows.

### Qualified N-body sample attribution

AI-authored profiling of the exact previously measured strip binary (`arm1` SHA-256 `9d7dbd945cd3668d46b545e279faf37687e83f4455de5dac60f4d461646e7b2d`), with shared division, count time slicing and no auto-profile. Three fresh 5M runs, each observed by macOS `sample` for four seconds at 1 ms intervals; all three outputs matched the frozen reference byte for byte. The table contains exclusive leaf counts recovered from the tree, not call counts or time percentages. The profiler includes waits (notably `kevent`), the sampled windows vary, and a return address can represent descendants of its callsite rather than execution of that instruction. Fiber C-stack switching can also make outer unwound frames misleading.

| Leaf | Run 1 | Run 2 | Run 3 |
|---|---:|---:|---:|
| Main-thread stack samples | 3,411 | 3,403 | 3,468 |
| `nx_3` (`advance` executor) | 1,223 | 1,288 | 975 |
| `kevent` | 517 | 435 | 1,184 |
| `native_structure_matches` | 338 | 362 | 292 |
| `bender_wrap_number_safe` | 308 | 263 | 225 |
| `_tlv_get_addr` | 169 | 172 | 136 |
| Poll/view/room/consume functions combined | 122 | 130 | 95 |
| `bender_sqrt` | 13 | 19 | 16 |
| Shared divide helper and availability getter combined | 14 | 21 | 15 |

Disassembling that image confirms `nx_3` contains real calls to safe normalization directly after f64 loads, frame-slot stores after arithmetic, and real fallback and strip-reservation calls. Sample callsites at `nx_3+2256`, `+3868` and `+9292` follow `poll_room`, `wrap_number_safe` and `native_poll`, respectively; they are evidence for investigating those paths, not instruction-level cost estimates. The independent generated-C review also confirmed remaining per-access index tests, write-through, receiver guards/rederivation and boxed fallback. Structural-compare stacks include both resume revalidation and trampoline re-entry. The compare remains an authority check for parked mutation/debugger behavior: these samples are not a license to remove it. Small exclusive counts on divide and `sqrt` also do not include caller-side boxing, checks or spills.

**Next experiment:** quantify the f64 load-normalization ABI call with a scratch, bit-exact inlining comparison before proposing any runtime change. Keep the generic helper as the oracle (all NaN classes/payloads, signed zero and subnormals) and preserve boxed observations. Separately attribute revalidation by entry/epoch cause if pursuing it; do not relax its safety contract. Raw sample trees and exact-image disassembly: `/private/tmp/nbody-native-profile.W8jdjz/`. No performance promotion or code changes in this round.

### Inline f64 load normalization experiment (scratch only)

AI-authored candidate on the exact N-body strip code above. Replaced 38 resident f64 load expressions in generated C with an inline equivalent of safe box/unbox for ARM64 `BENDER_NANBOX_64`; every other representation retains the existing helper. The two integer masks and the positive canonical result are the same as `src/core/wrap.c`: only exponent-all-ones patterns with a nonzero tag nibble (bits 47–50) canonicalize. Other patterns, including noncolliding quiet/signaling NaNs, retain their bits at the normalization boundary. No raw arithmetic, GC visibility, polling, stores, or write-through policy changed. Independent source review approved this scope for measurement, not general promotion. A mechanical inverse substitution recovered the original generated C exactly. Both images used the same launcher, shared runtime object, strict FP and O2. Disassembly confirmed no out-of-line call to the substitute and a drop from 49 to 25 static external safe-wrap calls in `nx_3`; calls in unchanged paths remain.

The bit oracle compared 2,001,920 inputs against the actual runtime helper and an independent bit predicate in each of plain and ASan/UBSan harness runs (the linked runtime object was unchanged and not instrumented). Inputs cover both signs, exceptional/representative exponents, all tag nibbles, the quiet/signaling bit, low payload boundaries and deterministic random cases. No default-environment FP exceptions were raised by either conversion. This does not prove trap behavior on alternate FP environments or cross-platform arithmetic behavior. All 14 N-body 5M outputs, including both warmups, matched the frozen bytes with native registration active.

Six alternating pairs measured baseline/inline **1.052× user CPU** (descriptive paired 95% bootstrap interval 1.046–1.059) and **1.054× wall** (1.046–1.064). Median user time was 6.24 s versus 5.92 s. Load ranged 4.9–8.4 on 12 logical CPUs; this was not a formal quiet-host qualification. `paired.json`, exact source, helper, bit oracle and disassemblies: `/private/tmp/tvec-normalize.12mLcf/`; summary SHA-256 `96558a42fd8385fe6c02915dc778a018c22a88912537bdbb34600826aa5eb84a`.

**Disposition:** qualify a narrowly opt-in implementation before considering promotion, rather than generalizing a duplicate numeric representation contract. Required evidence includes forced deopt/prefix byte parity, aliasing and strip/poll traces, fallback and off identity, and paired performance on more than N-body. The oracle isolates normalization; it does not replace integrated numerical, GC/fiber and portability tests. No generator, runtime or default change was made.

### Integrated opt-in normalization candidate (not landed)

The AI-authored emitter candidate gates only resident f64 load normalization behind `BENDER_NATIVE_TVEC_REGION_INLINE_NORMALIZE=1`; the emitted C selects the inline integer-mask implementation only for ARM64/NANBOX64. Nonmatching compile targets retain the helper. The first draft failed compilation because physical newlines in its Bender string were stripped; the measured and reviewed qualification artifact uses explicit escaped newlines. The independent reviewer gave **GO for continued qualification**, not promotion. Integrated patch (against `ac3ab662e`): `/private/tmp/tvec-inline-qualify.c0pzFz/integrated.patch`, SHA-256 `68315ab896105295e922a5507afaa43bd9d3b796010fa5352a5dd9564ab8c282`.

* **Off identity:** all 12 emitted-C comparisons against clean base passed (resident fixture, quantum fixture, N-body tvec; strips off/on; normalization unset/zero). All six opt-in emissions had well-formed helper directives and actual use sites. An ARM64/NANBOX64 O2 assembly check showed 31→25 external safe-wrap sites in `advance` on the strips-on image without shared division; the substitute had no out-of-line body or call.
* **Focused correctness:** `suite-native-tvec-resident.sh` and `suite-native-tvec-strips.sh` passed on the integrated patch. Replay compared original interrupt PC, scalar bits and vector bytes and included raw-sign/tag patterns, both normalization settings, boxed/refusal/no-interrupt controls, and the boundary-GC sanitizer mode for generated code. In the count-mode runs, both arms recorded 32,196 accepted strips and matching region entry/exit counts. Baseline callgraph golden was green before application; that is not a whole-corpus candidate gate.
* **Limitations:** the long raw branch case carries one loaded value across boundaries; it does not repeatedly normalize varied payloads in a strip. Aliasing and failure-prefix cases are separate from the raw-bit corpus, and error replay does not compare the error PC or every reachable receiver. The sanitizer strip mode does not instrument the entire runtime object. Add a nonvacuous repeated raw-load regression, cross-layout fallback evidence, and paired output-checked runs beyond N-body before considering landing. No candidate timing or parity claim in this round.

### Integrated normalization: repeated-load/fallback and two-workload panel

AI-authored follow-up at `ac3ab662e` on the identical emitter. A new `raw-copy` native executor loads and writes back into the same vector 8,200 times per case over a rotating exceptional-value and boundary corpus. Both normalization arms passed per-element runtime-helper bit oracles, VM/native vector and interrupt-PC/scalar checks, an explicit interrupt witness at budget 4097, and an assertion of at least two accepted strips with quantum disabled. A generated-C mutant changing only the `raw-copy` normalization site to erase signed zero failed the byte comparison in `varied_copy`, proving the loaded bits affect the observed native store. The same replay passed on true ARM64 `BENDER_NO_NANBOX` (runtime and replay units rebuilt consistently, both NANBOX macros absent), exercising the helper fallback. This does not cover NANBOX32 or distinct aliased views. Raw logs under `/private/tmp/tvec-inline-qualify.c0pzFz/`; expanded test+emitter patch SHA-256 `a16ea7daefbe6e875f2d51ed72b03dc1c361c37626559c54ee6ee66dc8f427d6`.

Matched `-O2 -ffp-contract=off` off/on binaries shared the launcher and runtime object per workload, with count polling, strips and shared division enabled; bounds off. An inverse transformation recovered the baseline native C exactly (38 resident accesses for N-body, four for Spectralnorm). Assembly showed safe-wrap call sites in `advance` falling from 49 to 25 and in Spectralnorm `main` from 18 to 14. Four alternating pairs per workload, 24 exact outputs total including witnesses and warmups. Ratios below are baseline/inline paired geometric means with descriptive 95% bootstrap intervals. Timed builds include common generated telemetry, but no added strip counters or work profile. This is not a quiet-host qualification (one-minute load 2.3–4.8 on 12 logical CPUs).

| Frozen perf case | Untimed strips, each arm | User CPU ratio | Process wall ratio |
|---|---:|---:|---:|
| N-body 5,000,000 | 33,190,968 | 1.041 [1.031, 1.052] | 1.038 [1.021, 1.055] |
| Spectralnorm 5,500 | 139 | 1.002 [0.998, 1.008] | 1.005 [0.999, 1.013] |

N-body replicated the scratch gain on the integrated emitter. Spectralnorm showed no resolved whole-program gain: its four changed resident accesses are in the final dot product, not its quadratic matrix kernels. Equal witness counts and exact bytes support unchanged work, not a claim of equal timing. Logs and manifests in `breadth/{nbody,spectralnorm}/` below the same scratch root; SHA-256 `a9515b15dc0878d938e601b4277f0b8883195a4844ce78583a03ad51ea23beaa` and `f79a1e59bbf714e04982b02969b097404456907c3b4e185851e73f3683748739` respectively. This supports retaining a narrowly opt-in candidate for full promotion gates, not a default flip, VM/plain improvement, or an SBCL parity claim. The expanded raw-copy gate is not a substitute for rerunning full suites against the exact final patch.

### Final-patch verification ledger (round 29)

Independent review of expanded patch `a16ea7daefbe6e875f2d51ed72b03dc1c361c37626559c54ee6ee66dc8f427d6` gave **GO for default-off integration conditional on all exact-patch gates passing**, not default promotion. The reviewed suite asserts actual interrupt parity for the varied copy, and capability refusal / no-interrupt modes avoid claiming resident activation. The local compiler macro capture confirms ARM64 and `BENDER_NANBOX_64` for the primary run; the plain-layout fallback run above is a separate build.

Recorded passes on the final patch: focused resident differential (including boxed control and malformed metadata refusal); strip differential (both normalization arms, count/refusal/no-interrupt/boundary-GC paths); whole golden corpus, **492 comparisons** byte-identical to pristine tools with normalization unset; serial `make -j1 NATIVE_EXECUTORS=1 test`; and the subsequent, isolated `make -j1 NATIVE_EXECUTORS=1 test-executors` with `BENDER_TOOLS` unset. The final executor suite also passed all 53 fast-exit AOT checks. The 12 region-enabled base/off comparisons supplement the golden corpus; full terminal status and logs are under `/private/tmp/tvec-inline-qualify.c0pzFz/round29/`.

**Round 30 disposition:** Applied the five reviewed paths to the local working tree, with `BENDER_NATIVE_TVEC_REGION_INLINE_NORMALIZE` still default-off. The binary diff of just those paths hashes to the exact qualified patch above. The suite results cover `ac3ab662e` plus that patch in isolation, not the combination with unrelated scalar-strip edits in the shared checkout. No commit, push, or default change. The next separate attribution question is how often structural validation is redone after resume versus callback epoch bumps; use count-only observations and keep both invalidation and exact comparison intact.

### N-body structural revalidation: count-only cause attribution

AI-authored scratch probe at `ac3ab662e`, with the retained qualified 5M image's native C and launcher, shared divide, exact `sqrt`, strips, and count polling. Both the unmodified rebuild and count-only arm registered five frame executors and matched the frozen result byte for byte. The probe starts after initial image registration, before top-level execution, and reports at process exit; this is not an interval restricted to the `advance` function. `BENDER_LANES=0` limits the observation to one VM thread. The current common-path validation predicates and cache updates were not relaxed. Independent review checked the branch preservation and attribution method.

| Observable in the instrumented window | Count |
|---|---:|
| Epoch bumps from `run_vm` resume | 6,080,405 |
| Epoch bumps from alias-after-call, registry publication, or explicit invalidation | 0 in each bucket |
| Calls to `bender_native_revalidate` | 11,105,534 |
| Calls classified as same descriptor, stale epoch, with only resume bumps since cached epoch | 11,105,534 |
| Structural compare success/failure within revalidation | 11,105,534 / 0 |
| Other structural compares through full-match/proven-words wrappers | 5 / 0 |

Every revalidation call in this window was an epoch-only miss. **Zero hits inside the helper is not a zero cache-hit rate across native entries**: callers commonly test the cache before invoking it. A resume can stale multiple definitions, so these are not per-resume misses. The last observed epoch of each bump kind was compared with the definition's cached epoch, and all miss masks were resume-only. Epoch delta and structural compare totals reconciled; code epoch stayed at 5 throughout the window. There were no descriptor misses, repeat verifier calls, or failed proofs. These are counts, not timing or inspected-word totals, and no instrumented runtime was timed. Raw probe, isolated diff and verified manifest: `/private/tmp/nbody-revalidation.gt7mNt/`, `verified-summary.json` SHA-256 `bd9d3830b3975a4fbb099a5bd9a650f377b06635c41e1214467f5122d2aca573`.

**Disposition:** attribute the repeated compares in this workload to the resume path, not to callback/GC-induced epoch bumps. If pursuing this gap, first count resume reasons and validation callers; do not drop revalidation across resumes or assume that the absence of explicit invalidation rules out parked edits. No production code or default was changed.

### N-body resume and revalidation callsites

AI-authored extension of the count-only probe above, with the same exact-output 5M fixture and window. The poll probe preserves one condition evaluation, one relaxed `auto_suspend` read, and the original conditional decrement. It counts the branch that actually tripped, not a later read of scheduler state. It also counts the original scheduler requeue branch, actual `run_vm` entry callers/normal returns, and all seven revalidation helper callsites. Both builds had five native executors and exact frozen output; the 200-credit build reproduced every original revalidation counter. The 400-credit runtime was a scratch compile-time sensitivity control, not a policy change. No timings were taken.

| Observable | 200 credits | 400 credits |
|---|---:|---:|
| Count-expiry interrupts, native poll | 6,055,279 | 3,020,050 |
| Count-expiry interrupts, interpreter poll | 25,125 | 12,532 |
| `auto_suspend` trips, both paths | 0 | 0 |
| Scheduler requeues | 6,080,404 | 3,032,582 |
| `run_vm` entries, all from fiber trampoline | 6,080,405 | 3,032,583 |
| Revalidations from VM dispatch | 6,130,658 | 3,057,645 |
| Revalidations from native trampoline re-gating | 4,974,876 | 3,007,520 |
| Total revalidations | 11,105,534 | 6,065,165 |

Both runs had one initial/final unmatched entry relative to interrupts (the process exits from the final entry); the native/interpreter interrupt total equals scheduler requeues and observed interrupt returns. All other validation callsites were zero, and all repeated checks were successful same-descriptor epoch misses caused by resume. At 200 credits, 99.6% of count-expiry interrupts came through the native poll. Doubling the scratch budget roughly halved requeues and reduced structural comparisons by **45.4%** on this workload, but changes scheduling frequency and potentially strip grouping. This is not evidence of a 45.4% speedup or authorization to raise the default quantum. A useful next experiment is a paired exact-output timing panel with separate scheduling responsiveness measurements; neither the resume check nor the full structural comparison should be weakened on the strength of these counts. Probe and logs: `/private/tmp/nbody-resume-sites.j3K9mH/`; verified summary SHA-256 `3fef83184ff1d1837084ba1e7811cec77946d382bb19de29662f92a270c0ed56`.

### Scratch 200/400-credit throughput and timer witness

AI-authored diagnostic on `ac3ab662e`, using the uninstrumented amalgamation and the retained qualified N-body native code. One launcher object and one native object were linked into both arms. Only the runtime compile-time `BENDER_QUANTUM_BUDGET` differs; the 200-credit runtime object matches the preceding uninstrumented control byte for byte. No normalization, validation, GC, polling-policy, or default changes. Six alternating timed pairs and two warmups at the frozen 5M case all matched the reference bytes. Median wall time was **6.210 s → 4.831 s**; paired 200/400 geometric means were **1.286× wall** (descriptive 95% bootstrap interval 1.278–1.293) and **1.285× user CPU** (1.280–1.291). One-minute load 4.1–5.1 on 12 logical CPUs is not a quiet-host qualification. This measures the whole budget treatment (fewer scheduler turns, fewer rechecks and possible strip regrouping), not the isolated cost of revalidation.

Separately, a same-thread timer peer requested eighty 1 ms sleeps alongside 1M N-body steps. The peer finished before N-body in all 14 runs, and each N-body result matched the standalone 1M control; both response arms used the **identical compiled native object** from the throughput comparison. Measurements were taken at wake before reporting. Both budgets had a 1,000 µs median across 480 wakes each; sampled maxima were 1,056 µs and 1,013 µs respectively. **Do not treat the 1 µs p95 difference as deadline-latency proof:** the kqueue event timer floors its monotonic timestamp to milliseconds before adding the requested delay, so measured intervals below 1 ms are expected and neither interval-minus-request nor sampled maximum is a precise deadline-to-dispatch metric. This is a non-starvation witness and a description of observed sleep intervals, not a responsiveness bound or equivalence guarantee.

**Disposition:** a real throughput lever for this N-body variant, but no reason to change the default count budget without representative mixed-workload fairness and scheduler-service latency evidence. Prefer measuring ready-to-run handoff latency independently of timer deadline rounding. Keep all revalidation checks intact. Binary/object hashes, fixture, all outputs and paired manifests: `/private/tmp/nbody-quantum-panel.V3E6dH/`; throughput and timer JSON SHA-256 `a79710e8a05adac40761b859cf6f05bb627f9f2f41aab727c819189715c21e93` and `e3bb4b664e0859320f6819359d9ba0740b0364b09d062f4421a33c051c9983cd`.

### Same-thread native peer handoff diagnostic

AI-authored no-timer test with the same 200/400 runtime objects, one shared launcher and generated translation for the two arms, one VM thread, and `BENDER_SCHED_RUNNEXT=0`. Each peer initializes private vectors, acknowledges once on a buffered channel, then computes 10,000 N-body steps without a sleep, park or handoff in the hot loop. The coordinator waits for all acknowledgments, records monotonic time just before submitting an `ev/go` sentinel and waits immediately for the result. The sentinel reads the clock as its first action. All peers assert they did not finish before that first read. Idle controls use the same submission and receive path with no peers. This measures **submission-to-first-execution**, including enqueue and coordinator suspension, not an internal queue timestamp or a strict scheduler FIFO guarantee.

Six alternating process pairs per depth, 60 timed waves per process. All 48 launches (including controls, warmups and separately instrumented coverage runs) had exact per-peer output against the standalone 10,000-step control; each wave asserted unique peer IDs and completion. The untimed one-wave witnesses observed 66,393/63,193 accepted strips with one peer and 265,572/252,772 with four (200/400 credits); idle witnesses had none. The timing arms did not contain strip counters.

| Runnable peer workload | Pooled median 200 / 400 (µs) | Paired mean median delta, 400 − 200 (µs; descriptive 95% interval) | Paired mean p95 delta (µs; descriptive 95% interval) |
|---|---:|---:|---:|
| Idle | 0.5 / 0 | −0.33 [−0.75, 0.08] | −0.17 [−0.50, 0] |
| One N-body peer | 2 / 3 | +0.50 [+0.17, +0.83] | +0.17 [−0.50, +1.00] |
| Four N-body peers | 4 / 6 | **+2.42 [+2.08, +2.75]** | **+1.50 [+0.67, +2.33]** |

The four-peer median increased in every pair. The clock values are quantized to microseconds on this run, and the idle control sits near the resolution floor. One-minute load was 6.5–9.2 on 12 logical CPUs; this diagnostic does not qualify mixed I/O workloads, default run-next behavior, multiple lanes, tail bounds, or a default budget change. It does establish a throughput/responsiveness trade-off worth checking with representative work rather than assuming the timer test demonstrated equivalence. Keep 200 as the default and prioritize workload-specific profiling rather than more repetitions of this synthetic wave. Artifacts: `/private/tmp/nbody-handoff.KvYBDx/`; `paired.json` SHA-256 `712c16d2a5150c04d8426373999f80cd067382e0ef438b1f1f0bab439f37e2c7`.

### Bounds opt-in: dynamic predicate coverage at 200 credits

AI-authored matched N-body/Spectralnorm arms using the existing bounds option, strict FP and the same 200-credit runtime and per-program launcher. Strips and shared division enabled; normalization and bounds alias disabled. Native executor and linked/protected/continuation manifests matched. The untimed C witness counts each actual resident index predicate reached, whether the original bounds expression was bypassed by the proof, and whether its failure branch ran; it does not count predictions at strip entry as actual bypasses. Removing the counters recovered the original generated C exactly. All four witness outputs matched the frozen references; per-site reach and failure totals matched off/on, and no resident predicate failures occurred in these workloads.

| Workload/region | Resident index predicates reached | Bypassed with proof |
|---|---:|---:|
| N-body 5M, all | 1,295,578,026 | 684,045,347 (52.8%) |
| N-body `advance`, pair header 7 | 1,079,396,952 | 660,301,512 (61.2%) |
| N-body `advance`, position header 69 | 216,180,900 | 23,743,755 (11.0%) |
| Spectralnorm 5500, final reduction | 21,336 | 21,308 (99.9%) |

These are avoided source predicates, not net instructions saved: the proof itself has a cost, a reserved strip cap is not clipped to realized trips, and the compiler may already simplify some predicates. Spectralnorm's quadratic kernels are unchanged. N-body has material dynamic scope; preflight **withheld paired timing** on this host (load had exceeded 27 during preparation; at preflight the busiest process was 80.6% against an 80% cutoff, with 3.81/10.04/7.72 load). No pairs were taken, and there is no profitability or default recommendation from this census. Retain the exact-output witnesses and matched timing arms for a guarded rerun rather than substituting unguarded timings. Artifact root `/private/tmp/tvec-bounds-panel.zNdyFl/`; `verified-summary.json` SHA-256 `13c3049616201af4d312122f0b9a2b60dff1f186f8beb2099123311a18262622`.

### Bounds code size and identical-proof sharing check

The same N-body arms failed a second guarded timing preflight (one-minute load 4.23 against ≤4, busiest process 180.7% against <80%); neither attempt took a timing pair. The AI-authored static audit found repeated full proof tuples within a single region entry. For example, the N-body pair region's 24 proofs have 14 unique tuples, and the position region's nine have six. A scratch generated-C diagnostic shared the result only when receiver, base, offset, step, margin and proof text were identical **within the same contiguous proof block**. It replaced 20 of 62 proof computations with assignments from a preceding identical proof, leaving every original access predicate intact. The diagnostic registered five executors and matched the frozen 5M output; this is not a broad differential certification.

| Exact ARM64 image | `advance` static instructions | `frintm` sites | Conditional branch sites |
|---|---:|---:|---:|
| Bounds off | 18,762 | 4 | 1,400 |
| Bounds on | 19,522 | 34 | 1,505 |
| Bounds on, share identical full proof | 19,405 | 34 | 1,499 |

Full-proof sharing reduced the bounds-on executor by 117 instructions (0.6%) but did not remove rounding sites. Counts span the whole executor, including cold paths and compiler code duplication; they do not estimate per-strip execution or cycles. Do not propose a new emitter flag for sharing on this evidence alone. The next decision still needs measured whole-treatment profitability on a quiet host, not a third counter run. Exact binaries, disassemblies and both preflights remain under `/private/tmp/tvec-bounds-panel.zNdyFl/nbody/`; `r36-machine-summary.json` SHA-256 `670006bc3fe07a32282afc6ccbedcc16b4d7cac1726e6494899c58b64e521da5`.

### Post-write-through v1 default count budget200 measurements (superseded by v2 above)
Perf inputs fannkuch-tvec 10 and nbody-tvec 5,000,000; three alternating pairs in order region/strips, strips/region, region/strips. Same executor-enabled runtime, O2 and `-ffp-contract=off`; outputs exact across all runs. AI-agent correctness/golden activity overlapped initial measurements; load is not controlled. One-minute load ranged 6.96–9.58. No broad speedup claim is warranted.

| Benchmark | Mode | Runs (seconds) | Median |
|---|---|---|---|
| fannkuch-tvec | region | 3.514, 3.036, 3.061 | 3.061 |
| fannkuch-tvec | region+strips | 3.326, 2.531, 2.548 | 2.548 |
| nbody-tvec | region | 13.994, 12.665, 12.559 | 12.665 |
| nbody-tvec | region+strips | 13.527, 11.886, 11.896 | 11.896 |

Observed median ratios region/strips are 1.201x and 1.065x respectively. Raw results with per-run load averages: `/tmp/tvec-c3-rebase-measure/results.json`. Focused gate logs: `/tmp/tvec-c3-rebase-{strips,resident,writethrough,mutants,region-mutants,deopts,planner,census,golden,identity}.log`. Golden: 492 cases byte-identical against HEAD.

The original timing tables below are historical pre-write-through c3 evidence, not post-rebase measurements.
## Focused validation
- Count replay: trips 0/1/4/4095/4096/4097/8200; disabled quantum and budgets 2/3/7/4095/4096/4097/8191/8192/8193/20000. Every expiry PC, counter, scalar bits, vector bytes and final result match VM; original latch remains unretired. Budget1 is excluded because the VM itself livelocks there.
- Callable bounds refusal after four iterations; s32 overflow refusal after an earlier committed store; branch-only temporary retained across 8200 iterations.
- Capability refusal and no-interrupt builds: zero strips and exact boxed traces. Full GC at first32 strip boundaries plus generated resident ASan/UBSan: passed. Runtime object itself was not instrumented; sanitizer instruments generated resident code and driver. The platform emits the known ASan custom-stack no-return warning, without sanitizer errors.
- Deterministic suspend injected immediately after reservation: first4096 iterations finish, next boundary refuses room, original boxed latch fires at PC9 with i=4097; exact bytes and continuation to8200 prove no replay. Already-pending suspend admits no strips. This asserts the approved observation delay, not concurrent quantum-PC parity.
- Forced deopt PCs3–9: all replay traces pass. Existing all-kind/NaN/alias fixtures and metadata refusal pass with strips on and off. Existing NaN/s32-range/store-swap mutants caught. `git diff --check` clean. Post-rebase golden and nine off-mode identities also passed as described above; unrelated full runtime gates remain outside this focused report.
## Mutation controls
| Mutant | Detection |
|---|---|
| Miscount actual A | Counter/signal mismatch |
| Skip consume on exits | Counter/signal mismatch |
| Skip room | Pending-suspend test admits forbidden strip |
| Wrong firing PC | Original-PC mismatch |
| Disable strip-path immediate write-through (retain map flushes) | VM result1 vs native99 with quantum disabled |
## Timing methodology and caveats
Perf inputs: fannkuch10, nbody5,000,000, spectralnorm5500. Three alternating rounds: boxed/region/strips, strips/region/boxed, boxed/region/strips. All outputs exact across modes. O2, strict FP, same executor-enabled runtime per budget; high-budget runtime differs only by count quantum1,000,000 versus default200. Untimed instrumented executables count entries separately. Host load is substantial, varies across runs, and other agents ran checks: these are load-caveated observations, not controlled speedup claims. No benchmark rewrites.

### Default count budget200
| Benchmark | Mode | Runs (seconds) | Median |
|---|---|---|---|
| fannkuch | boxed | 3.957, 3.518, 3.467 | 3.518 |
| fannkuch | region | 3.413, 3.121, 3.331 | 3.331 |
| fannkuch | strips | 2.951, 2.508, 2.489 | 2.508 |
| nbody | boxed | 13.188, 13.040, 12.727 | 13.040 |
| nbody | region | 14.015, 12.778, 12.999 | 12.999 |
| nbody | strips | 12.496, 12.470, 12.231 | 12.470 |
| spectralnorm | boxed | 28.566, 28.228, 29.670 | 28.566 |
| spectralnorm | region | 28.374, 27.645, 28.163 | 28.163 |
| spectralnorm | strips | 29.691, 27.424, 27.070 | 27.424 |

One-minute load range: 5.06–13.25.

| Benchmark | Mode | Entries = exits | Strips |
|---|---|---:|---:|
| fannkuch | boxed | 0 | 0 |
| fannkuch | region | 142,417,158 | 0 |
| fannkuch | strips | 36,561,642 | 36,561,642 |
| nbody | boxed | 0 | 0 |
| nbody | region | 29,874,377 | 0 |
| nbody | strips | 5,678,393 | 5,678,393 |
| spectralnorm | boxed | 0 | 0 |
| spectralnorm | region | 5,473 | 0 |
| spectralnorm | strips | 139 | 139 |

### Count budget1,000,000
| Benchmark | Mode | Runs (seconds) | Median |
|---|---|---|---|
| fannkuch | boxed | 3.222, 2.805, 2.790 | 2.805 |
| fannkuch | region | 2.790, 2.380, 2.325 | 2.380 |
| fannkuch | strips | 2.258, 1.827, 1.794 | 1.827 |
| nbody | boxed | 10.845, 10.319, 10.205 | 10.319 |
| nbody | region | 10.595, 10.268, 10.277 | 10.277 |
| nbody | strips | 11.130, 9.712, 9.451 | 9.712 |
| spectralnorm | boxed | 21.933, 21.493, 21.921 | 21.921 |
| spectralnorm | region | 24.492, 21.598, 21.825 | 21.825 |
| spectralnorm | strips | 22.769, 22.189, 22.004 | 22.189 |

One-minute load range: 5.86–13.90.

| Benchmark | Mode | Entries = exits | Strips |
|---|---|---:|---:|
| fannkuch | boxed | 0 | 0 |
| fannkuch | region | 142,090,712 | 0 |
| fannkuch | strips | 35,592,463 | 35,592,463 |
| nbody | boxed | 0 | 0 |
| nbody | region | 29,999,951 | 0 |
| nbody | strips | 5,000,111 | 5,000,111 |
| spectralnorm | boxed | 0 | 0 |
| spectralnorm | region | 5,501 | 0 |
| spectralnorm | strips | 2 | 2 |

Fannkuch shows the clearest gain with strips actually running (default median2.508s vs region3.331s). Nbody gains are small/load-sensitive; spectralnorm only batches the final dot product and high-budget timing regresses slightly, so no broad performance claim follows. A preliminary fixed4096-cap experiment admitted no production strips under quantum200, motivating exact budget-sized caps; it is superseded by the measurements above.

Generated C bytes (boxed / region / strips): fannkuch85,984 /125,005 /147,681; nbody326,719 /378,502 /404,244; spectralnorm119,042 /135,581 /144,649. Flags remain off by default.

Raw logs and JSON are under `/tmp/tvec-c3-adaptive-measure` and `/tmp/tvec-c3-highmeasure`; focused logs use `/tmp/tvec-c3-*.log`.
