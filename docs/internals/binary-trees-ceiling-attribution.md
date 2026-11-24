# Binary-trees frame-fill ceiling attribution

AI-authored investigation under user direction; scratch experiments only, not a production patch. Date: 2026-11-24, macOS 26.6.2 arm64. Checkout HEAD `f5c784c9f56397c1ec41d2daaaf2269b7dc99c9e`. Important provenance: the existing `build/c/bender.c` amalgamation identifies itself as `1.43.0-dev-bbb3b9fbc`; it is not established to be a rebuild of HEAD. The control and treatment use that **same** existing amalgamation. Thus these are measurements of the existing build artifact, not a claim about a freshly built HEAD. Load average after runs was 3.42/3.54/3.68; host was not proven isolated.

## Oracle and workload

The scratch AOT build of `bench/benchmarksgame/binary-trees.ben` at depth 16 succeeded and produced exactly the bytes below, SHA-256 `3b9e63e2b3523d282d08c35b889a2343c0ee7a24a2540ce6a41bc58f782cd7ff` (tabs as shown, newline after last line). This agrees with the independently stored language-standing output hash, but is not an independent reference implementation test.

```text
stretch tree of depth 17	 check: 262143
65536	 trees of depth 4	 check: 2031616
16384	 trees of depth 6	 check: 2080768
4096	 trees of depth 8	 check: 2093056
1024	 trees of depth 10	 check: 2096128
256	 trees of depth 12	 check: 2096896
64	 trees of depth 14	 check: 2097088
16	 trees of depth 16	 check: 2097136
long lived tree of depth 16	 check: 131071
```

The exact workload formula is `(2^18-1)+(2^17-1)+sum(2^(20-d)*(2^(d+1)-1), d=4,6,...,16) = 14,985,902` nodes. This is a derived count, not an allocation instrument. Despite the benchmark comment's 'one allocation' description, `bender_array` creates a GC-managed header and `bender_array_impl` separately allocates the positive-capacity backing store. `array/new-filled` sets both values and then count. This is one **logical array/GC object**, not necessarily one allocator request.

## Isolated ceiling experiment

Scratch directory `/private/tmp/binary-trees-phase-e.mPvNCf` contains generated code, images, commands in `pairs.py`, raw timings and profiles; it is ephemeral. No production runtime or compiler files changed. The AOT generator used the existing `build/bender`, `--native --no-auto-pgo`, `BENDER_NATIVE_EXECUTORS=1`, `BENDER_NO_PROFILE=1`, and a scratch XDG cache. For each arm the same generated image and native C were linked with an independently compiled copy of the same existing amalgamation, using Clang `-O2 -g -std=c99 -Isrc/include -Isrc/conf -fvisibility=hidden -fPIC -DBENDER_NATIVE_EXECUTORS` for the runtime and `-O3 -g -DBENDER_NATIVE_EXECUTORS -DBENDER_AOT_NATIVE_INIT -Ibuild` for the generated image/native C, linking `-lm -lpthread`. Exact inputs and timing harness remain in scratch. The treatment removes only the entire `bender_fiber_funcframe` loop filling unset arguments and locals through `nextstacktop` with nil; it does **not** remove the separate tail-frame fill. This global removal is intentionally unsafe, changes potential GC roots, initialization, exception/debug/observer behavior, and is not a proposed implementation. It is a ceiling for only that loop under this build and workload, not a bound for all frame or recursive optimizations. Output match does not validate safety.

Both arms got an untimed execution before seven timed paired blocks. Each pair alternated order AB/BA; a fresh process ran `16` with `BENDER_NO_PROFILE=1`, `BENDER_NATIVE_EXECUTORS=1`, `LC_ALL=C`, and other BENDER_/DYLD_ variables stripped; wall time includes startup and output capture. Every exit was zero and every stdout matched the oracle hash. Logs report `native executor registration refused id=3` for both arms.

| Pair | Control seconds | Omit-fill seconds | Control / omit-fill |
|---:|---:|---:|---:|
| 0 | 5.119063 | 5.176005 | 0.9890 |
| 1 | 5.148215 | 5.138723 | 1.0018 |
| 2 | 5.228816 | 5.171326 | 1.0111 |
| 3 | 5.215244 | 5.238554 | 0.9956 |
| 4 | 5.263992 | 5.232987 | 1.0059 |
| 5 | 5.102392 | 5.096199 | 1.0012 |
| 6 | 5.113949 | 5.364748 | 0.9533 |

Median control 5.1482 s, median treatment 5.1760 s, median paired control/treatment 1.0012x; pair range 0.9533–1.0111. Small, noisy sample, no confidence interval: no persuasive speedup. The sample is not directly comparable to earlier language-standing 2.5 s measurements: runtime artifact, flags, environment and host conditions differ. Do not extrapolate this result into a shipping optimization or claim a statistically established zero.

## Profiling and boundaries

A separate `control --work-profile $D/work.json 16` matched the oracle. Its deterministic exit snapshot records 285,370,985 interpreted dispatches, 29,971,806 interpreted calls, zero chained calls, native entries, native ops, VM exits and native-boundary exits. The generated build log explains that bottom-up-tree has unproven return type and item-check an unknown parameter; main's loop requires resumable polls. A main descriptor is emitted but registration is refused at runtime; do not count its existence as execution. Zero boundaries here do not mean no VM/C-function crossings: the metric specifically counts native boundaries, not generic C calls.

The same separately instrumented profile reports advisory GC allocations 14,993,630, requested bytes 480,144,191, barrier calls 14,911,666, major cycles 3, minor cycles 1, fiber minor cycles 7 and process minor cycles 0. These counters cover the entire process and are not just nodes, and requested bytes are GC-object requests, explicitly **excluding external backing storage and slab occupancy** (`gc_barrier.c`); do not add a derived allocation count as if directly measured. Work profiling can perturb execution and is not timing data. No independent malloc count or GC pause time was captured.

Separately, `/usr/bin/sample $PID 3 1 -file $D/sample.txt` on control gave 2,512 samples, peak footprint 429.8 MB as reported by sample. Its self-symbol summary includes `bender_fiber_funcframe` 58 samples, `bender_gcalloc` 45, `bender_slab_page_for` 90, registry count 106, registry generation 85, plus mutex and malloc/free symbols. Samples and attribution may be distorted by asynchronous stack capture and amalgamated line info; the call graph's `bender_mark` apparent root is not a GC-time measurement. These are non-additive observations, not calibrated time percentages or proof of a candidate's expected speedup.

## Candidate decision

* **NO-GO** production frame-fill omission or generalized recursive LDS shortcut on this evidence. `JOP_LOAD_SELF` returns the current **function object**, not merely a definition; a recursive implementation must preserve closure identity, frame and nil initialization, GC visibility, stack limits, arity and error order, tracing/debugging, polling, PC and return behavior. Compiler inlining explicitly rejects LDS (`compile_call.c`), and emitted native coverage is zero here. A recursive eligibility study needs actual supported bytecode/control-flow coverage, descriptor and current-function identity proofs and differential tests before performance is meaningful; this is not evidence that lifting a single check makes recursive trees eligible.
* **GO for a scratch-only, reviewed feasibility study of two-slot array coallocation**, not GO to ship. This workload's calculated nearly 15 million two-slot logical arrays make it a more targeted allocator hypothesis than omitting frame fill, but no coallocation A/B was performed and no speedup is established. The existing `array-inline8-experiment.md` documents relevant ownership/pressure hazards, not eligibility of `array/new-filled 2`. Study separate allocation counts, slab size/occupancy, GC cadence, peak memory and paired timings first. Any implementation must preserve object identity, initial nils, write barriers, exact GC scan/root visibility, allocation failure semantics, external extension/API compatibility, resize/spill/trim/free, weak arrays, marshalling, and pressure accounting; obtain independent GC/runtime review and stress/differential tests before considering production.

## Reproducibility and artifact hashes

Set `D=/private/tmp/binary-trees-phase-e.mPvNCf` and run `python3 "$D/pairs.py"`; it overwrites `pairs.json`, so preserve the recorded file first if retaining evidence. The profile command is `BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 "$D/control" --work-profile "$D/work.json" 16`. Full build output is `$D/build.log`; `$D/control.c` and `$D/ceiling.c` preserve the exact source delta; `$D/image.c`, `$D/image-native/native.c`, `$D/oracle`, `$D/pairs.json`, `$D/work.json` and `$D/sample.txt` contain raw artifacts. Hashes below are SHA-256; scratch is not durable storage.

| Artifact | SHA-256 |
|---|---|
| bench.ben | `96434d1a4bea57a3d37d71416f8fac355f584400bb2f2fdbeb48e7491f9692e5` |
| control.c | `2d7674b251e50d794f8bf5e57b86b6b6e718a89222e79285073c3f1e103ee03e` |
| ceiling.c | `ab8a84292ab941c42ecd6b96e6dcd218f41ada177e615bdb91ec6e9c4d2c6504` |
| image.c | `fc2c4927fb9310d3df31be113597d9571b7cf9e132284a41ffc09b035253a5ed` |
| native.c | `32d70b0ea247f9708681a481c3240eeb49428f274f74174c50fd9fd9b379bcc4` |
| control | `0ccd942591a17e21e48e1f99eb02d00fa7cbf3abf19559a296bb591fe391abec` |
| ceiling | `ef052a89f8b33b0696faed9791579b2b0d911e63a8fc4e4abbb21e06a75ae2d0` |
| pairs.py | `485a5d14eb9d287f055b272d480ef19fe95ee1bf519c59daa566651504ad913e` |
| pairs.json | `12b19b8a4ec8a12609040de581840fb7b5be9f4187a5984c34a158a1d50cd6ed` |
| work.json | `6cff28e09329d5f7d074e49e3b1ee56f4087374780a8a80e9b2916c963c5dbba` |
| sample.txt | `6b99d4a4e99d93dfdb664705be8321d6e33ed9ea0627a81ce8057657f823442a` |
