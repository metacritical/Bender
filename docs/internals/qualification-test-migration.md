# Reproducible qualification tests (AI-authored)

A diagnostic counts as reusable coverage only when its code and required small fixtures are in the repository, the invocation is documented, and it passes from a clean checkout on the claimed platform. Generated inputs, executables, disassembly, and raw logs may go into fresh temporary or build directories. The test must not require old receipts, ignored files, or a pre-existing worktree. A platform-specific path test must state its prerequisites and distinguish an unsupported platform from a failed expected path. Output-only diagnostics do not qualify performance or bypass quiet-run gates.

## Rerun now

- `make test-benchmarksgame`: checked-in small stock oracle suite.
- `make test-mandelbrot-pbm`: 100-width PBM packing and capacity check, including a temporary capacity-only alternative. See [Benchmarks Game instructions](../../bench/benchmarksgame/README.md) for the native AOT variant. This migrates the bounded Round 129 regression, not the historical comparison receipts or a stock source change.
- `make test-extended-regressions`: adversarial LRU and binary SHA-256 output checks. See [extended benchmark instructions](../../bench/micro/extended/README.md) for the native AOT variant.
- `make test-linalg-vjp-gpu`: explicit eager Metal/MPS checks (VM and plain AOT); unsupported backends report `SKIP`. Use `make test-linalg-vjp-gpu REQUIRE_VJP_GPU=1` to require both backends. Add `NATIVE_EXECUTORS=1 VJP_AOT_FLAGS=--native` for the native-capable AOT variant. These tests do not imply transfer-free execution, GPU graph autodiff, or throughput.
- `make test-native-int-ranges`, `make test-executors`, and the tracked linalg suites remain existing coverage. Do not treat them as substitutes for additional checks below without comparing assertions.

## Remaining migration checklist

These entries are pending unless marked otherwise. Names such as R115 identify historical local evidence, not paths a clone needs to provide. Keep experimental source variants distinct from stock and split portable correctness from architecture/toolchain-specific route assertions.

| Area | Additional coverage to make rerunnable |
|---|---|
| Native integer ranges, R115–116/118 | **Ported:** `make test-native-mixed-range` checks mixed carry, exact state and error prefixes in VM and AOT, with forced, heap/GC and no-refill controls. `make test-native-mixed-range NATIVE_EXECUTORS=1 MIXED_RANGE_AOT_FLAGS=--native` also checks exact guard and ordered generated stores on supported ARM64 builds. Force-deopt does not turn these ordinary paths off; the probe does not count hidden VM writes. |
| Local Game qualification, R13/24/48–49/60/82/83/98/100–101/104/117/123 | **R83/100 format ported:** `make test-game-receipts` replays the current writer and strict reader with synthetic inputs, checking clean-block reconciliation and refusals without starting children. **R98 advisory policy ported:** `make test-game-work-policy` checks source/reference pins and comparison classifications. Independent preparation, runtime enrollment, transfer/seal and two-window checks still pending; neither test is a score gate. |
| Game port semantics, R84–97/99/105–107 | **R89 Bender/reference ported:** `make test-game-fasta` checks the generator cycle, canonical hashes and exact VM/AOT output. The independent generator can reproduce pinned FASTA stdin; six-arm FASTA revalidation and the other Game port semantics checks still pending (regex, k-nucleotide, revcomp, fannkuch, spectral/nbody FP, tree identity, PBM strict FP). |
| Mandelbrot capacity, R129 | **Ported:** 100-width candidate VM/AOT sweep with independent pixels/row padding and exact stock rejections. |
| Warm micros, R18–23/29–30/37–48/62–69/71–72/79–80/108–114/119 | **R119 ported:** `make test-quicksort-signed-zero` checks numeric and signed-token order in Bender; optional strict four-port comparison. Other normalized inputs, full outputs, route witnesses and synthetic timing/parser checks still pending. Keep whole-process measurements distinct from in-process clocks. |
| Nbody, R53/81/94/121–122 | **R121/122 ported:** `make test-nbody-alias` validates same-array partitions and exact state vectors. The [opt-in ARM64 probe](../../bench/benchmarksgame/README.md) covers pair and drift completions with a strip-off control. Full-size comparative and A/B checks still pending. |
| LRU, R31–35/120 | **R120 ported:** adversarial action-by-action cache states, evictions, and list/map invariants in stock and live-count variant. Exact LCG and A/B controls still pending. |
| SHA-256, R16/54–57/60/124–126 | **R124–126 ported:** raw byte padding and exact digests, plus opt-in ARM64 schedule/compression route census and budget-vs-numeric-guard controls. Other candidate variants and A/B controls still pending. |
| GPU/linalg, R25/61/67–68/127–128 | **R61/127/128 ported:** empty dims, stepped/overlapping views, separate owners after GC, fractional outputs and adjoint identities with backend routing. Shared GEMM/linalg route comparisons still pending. |
| GC, compact arrays, trees, R10–11/17/26/36/50–52/58–59/70/73–78/95–97/102–103 | **R74–75/102 correctness ported:** `make test-game-tree-lifetime` and `make test-extended-tree-roots` verify Game and extended root lifetimes and full output. Native mode guards the weak probe caller shape; extended stretch now uses wrappers instead of inserting collection into main. Memory attribution, other tree controls, compact representation/GC capacity transitions and the pure allocator model still pending. No new live allocation observers without separate review. |
| Extended panel, R14–15/27–28/82 | Build-from-source correctness and comparable-vs-missing comparator evidence for all rows, distinct from scored measurement. |

Raw historical measurements are not regression fixtures. When retiring a historical-only result, retain its reproducible procedure or source transformation and say explicitly which machine-specific observation is not portable; never omit a reusable check solely because an old output file was large.
