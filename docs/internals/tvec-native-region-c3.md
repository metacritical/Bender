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
