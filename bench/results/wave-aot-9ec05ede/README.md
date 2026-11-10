# Same-source million-actor wave: interpreter versus AOT image

AI-authored benchmark experiment, agent-implemented at the user's request. Existing runtime/compiler/source retain their original authorship. No runtime/compiler changes or source rewriting. Isolated branch `bench/wave-aot-comparison`, worktree `tmp/wt-wave-aot`, current-master base `9ec05ede34affb0b596de49840788e690a311367`. Held streaming and experimental proc/map branches are not imported; the paused API fixture and gate configuration were untouched.

## Result

**Both arms returned exactly `procs=1000000 result=1000000`, exit0 in all12 measured runs.** Same unchanged `bench/cross-runtime/wave.ben`, one million increments plus sink, `BENDER_LANES=0`. This is a dependent actor chain, not parallelizable numeric work.

|Metric|Interpreter median (min–max)|Default AOT image median (min–max)|
|---|---:|---:|
|Spawn phase, ms|1522 (1496–1654)|1462 (1412–1493)|
|Wave phase, ms|359.5 (323–437)|381 (338–408)|
|Script total, ms|1881.5 (1819–2092)|1848 (1780–1895)|
|Whole-process real, s|2.210 (2.13–2.43)|2.150 (2.08–2.24)|
|Whole-process user CPU, s|1.990 (1.92–2.05)|1.930 (1.88–1.95)|
|Whole-process system CPU, s|0.190 (0.18–0.30)|0.195 (0.17–0.23)|
|Maximum RSS, MiB|1759.86 (1759.00–1761.75)|1770.35 (1766.58–1773.58)|

Independent median whole-process wall difference is about **2.7% lower** for the AOT image, not a large/native-code speedup. Pairwise image/interpreter wall ratios: **0.8683,0.9369,1.0323,1.0329,0.9955,0.9330**; median0.9662, range0.8683–1.0329. Some pairs regress. Script total ratios:0.8690,0.9463,1.0108,1.0418,1.0021,0.9238; median0.9742. Spawn paired median0.9504; wave paired median1.0748, range0.8627–1.2632. **No no-regression or universal performance claim** from six noisy pairs. RSS is slightly higher in all image pairs (paired median1.0060).

Important: **this default AOT executable still executes wave bytecode in the VM**. A supported native compilation probe emitted **zero native kernels** for this exact source; see below. These results do not show native actor/message-hop lowering, nor imply native kernels elsewhere are ineffective.

## Exact source, invocation and timing

Source SHA256 `55086e879f6f4b437d2779bc49332bd857d135e6e0691031a3a5ddcd2da07cfe`, identical to master. No AOT-specific hints/helper functions/argument rewrites. Source reads `(get (dyn :args) 1)`. Smoke checks confirmed image invocation `./build/wave-image 1000000` passes that argument correctly; interpreter uses `./build/bender bench/cross-runtime/wave.ben 1000000`.

Run policy: six paired repetitions, alternately AB/BA = **ABBA ABBA ABBA**, twelve runs total. Single process/measurement at a time, all builds complete beforehand. No load wait/retry-until-pass, excluded outliers or warmup-in-measured-results. Separate preliminary smokes64(interpreter/image/native-fallback) and1M(interpreter/image) are retained but excluded from table.

Source phase definitions are unchanged:
- `spawn_ms`: before sink/chain construction through final spawn; includes any work/runtime scheduling triggered during spawning, not a claim all actors are parked at endpoint.
- `wave_ms`: token submission through terminal result channel receipt.
- `total_ms`: both above; assertion/report/global lane-stop branch are later. Source emits integer-rounded ms, so independent phase rounding can differ from total by1ms.
- `/usr/bin/time -l` real/user/sys/RSS includes interpreter/image startup, complete program, result assertion/report, runtime cleanup and process exit. This captures teardown beyond script `t2`; these are not interchangeable timing boundaries. With lanes0 no global worker pool is started and source's lane-stop conditional is false.
- External timing parser anchors the exact `N.N real N.N user N.N sys` line. macOS maximumRSS is **bytes**, divided by1048576 for MiB. CPU time is not immune to page faults/memory pressure.

Inherited `BENDER*`/`JANET*` controls cleared. Both runtime arms set **BENDER_LANES=0, BENDER_NO_PROFILE=1**, same worktree-private `XDG_CACHE_HOME` and supported `BENDER_AOT_TEST_ROOT`. No native switch, batch/stream tuning, quantum override, custom GC or shared-stack settings. `BENDER_NO_PROFILE` is runtime-only and suppresses profile output, not AOT generation. Compilation did NOT set it. Native probe uses documented explicit `--no-auto-pgo` to avoid unrelated cached profile specialization; fresh private cache has no training evidence. Raw argv/env recorded in buildJSON/provenance and runner. No PGO kernel automatically installed into measured default image.

## Builds and compilation cost (separate from runs)

Supported commands:

```sh
make -j4
/usr/bin/time -l ./build/bender --aot bench/cross-runtime/wave.ben -o build/wave-image
/usr/bin/time -l ./build/bender --aot bench/cross-runtime/wave.ben --native --no-auto-pgo -o build/wave-native
```

Default master interpreter build `make -j4` exited0, harness elapsed9.566s; compile output retained. No compile wall cost folded into runtime table.

|AOT build|External real s|User CPU s|System CPU s|PeakRSS MiB|Outcome|
|---|---:|---:|---:|---:|---|
|Default image|0.11|0.12|0.05|54.16|exit0,1167-byte embedded VM image|
|Native-coverage probe|0.17|0.17|0.07|54.17|exit0,0native kernels, VM fallback|

These single compile samples are not robust compile-time distributions. C compiler/linker subprocess CPU can exceed elapsed due concurrency/accounting. Default AOT artifact2,080,520bytes versus interpreter2,084,664bytes; probe2,080,856bytes. Same default-O2 runtime archive linked into both AOT executables; native driver additionally supplies its documented `-fwrapv -fno-math-errno -fno-trapping-math` flags for its empty generated unit. No make build-mode flip between arms. Generated C is preserved; optimization/invocation trace in rawbuildlogs.

### Actual AOT coverage

Supported CLI describes `--aot` as “plain VM image or --native hybrid” (`src/boot/boot.ben:7137`). Default branch invokes `tools/mkimage.ben`: compile forms ahead of time, embed marshalled image and generated `main`, initialize same runtime/core registry, unmarshal and execute per-form chunks through `bender_loop_fiber`/VM. No runtime source parsing/macroexpansion is required for wave, but closure/spawn/send/receive are not transformed into dedicated native C kernels. The tools/mkimage header's old one-thunk prose is historical; generated image/main show current per-form execution (image-generated.c around1065–1145).

One justified supported `--native --no-auto-pgo` probe, same source, produced these exact compiler diagnostics:

```text
native-skip 0 thunk zero-arity: no ABI inputs (a thunk's inputs live in its captured env): params [] ret nil
native-skip 1  zero-arity: no ABI inputs (a thunk's inputs live in its captured env): params [] ret ?
native-skip 2 while zero-arity: no ABI inputs (a thunk's inputs live in its captured env): params [] ret nil
native-skip 3  zero-arity: no ABI inputs (a thunk's inputs live in its captured env): params [] ret ?
native-lib 0 kernels build/wave-native-native
```

`native-names.txt` and `native-executors.txt` empty; `native_init` contains only sentinel registration and telemetry/predicate setup, no wave kernel. These are compiler eligibility diagnostics for zero-argument captured-environment wave thunks, not proof all closures or all native workloads are unoptimizable. A small native-fallback smoke returned64exit0; **no third timed arm**, because it would not test meaningful native wave coverage.

Default Makefile native-executor build stamp **disabled** (TierB not compiled/enabled); no runtime `BENDER_NATIVE_EXECUTORS` switch set. TierA `--native` probe requested explicitly but0eligiblekernels. No guessed flag or profile training/source rewrite used to manufacture native coverage.

## Host/noise and limitations

Measured host1min load2.30–2.56; swap occupancy4231.50MiB throughout. Summed per-trial hostwide active deltas:Pageins8693,Pageouts56,Swapins152,Swapouts0 (16KiB pages). Active paging occurred despite flat swap occupancy; counters shared host, not wholly attributable to benchmark. Individual snapshots retained before/after every run. All outliers retained; six pairs are exploratory. Source phase timings and external CPU are affected by scheduler/cache/page behavior. Do not infer exact GC causality or universal2.7%speedup.

This comparison answers the user's same-program AOT question on current master, not compiler implementation/tuning. It confirms correctness and little measured difference for a workload whose supported compiler falls back to bytecode. It does not measure lane-parallel speedup, native numeric kernels or a new compiler path.

## Provenance / files

- `provenance.json`: base revision, source/binary/archive/generated-artifact SHA256, environment/matrix/units.
- `trials.jsonl`, `pair*.stdout/.stderr`: exact commands, result markers, phases, external timing and exits.
- `pair*.host-before/.host-after`, `host-summary.json`: host snapshots and deltas.
- `summary.json`: every sample, min/max/medians, all paired ratios.
- `*build.stdout/.stderr/.json`: compiler/build logs, flags and separate cost.
- `image-generated.c`, `native-generated-image.c`, `native-coverage.c` and empty native metadata: actual code generation evidence.
- `smoke-*`: preliminary argument/correctness/clean-exit validation, excluded from measured table.
- `run.py`: AI-authored reproducible balanced serial runner; no dependencies installed.

Frozen artifact hashes:

```text
7ae42f614132800d2ef16660a1b28d8c6f07d1fe3f54846730f7af4b6cdfc86b build/bender
9d5a669b2edc410e3023beb5de59bfa64642cfc1ca3c927bdd1a5781533c186b build/libbender.a
df9c2f1be950f6ec74b822f0004235527e6f663fd6b7677c29e327745936b3f7 build/wave-image
5713d8fa04acda37939be34c5877862c6c315ac33ada4296e74121cfbfe77b44 build/wave-native
```

No runtime/compiler/source changes, no merge/push/rebase, no changes to paused API worktree or deploy-gate. Stop for parent review of benchmark-only evidence.
