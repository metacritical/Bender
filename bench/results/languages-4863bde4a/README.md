# Bender vs. other languages, 16 December 2026

AI-run comparison requested by the user, with an AI-authored report and
supplemental tooling. Measured local `master` **`4863bde4a`** after C6.
[All language tables and gaps](tables.md) · [697 five-sample series, in ms](milliseconds.csv)

**Native Bender was close to Julia on seven comparable Game programs, but
behind on the eight microbenchmarks and six comparable extended workloads.**
C and Rust were substantially faster on the larger programs. This is a
busy-machine snapshot. The [scope checks](../../micro/panel/README.md)
cover differences in what the ports actually do.

## Milliseconds first

Each number below sums one median per program. It answers “how long for one
of each?” rather than timing a single combined invocation. The micro rows
use the minimum reported within each process; the other suites time whole
processes, **including Julia startup and compilation**. Don't add the suites.

| Suite | Bender native | Julia | C | Rust | Bender VM |
|---|---:|---:|---:|---:|---:|
| 8 warm micros | 109.83 | 56.87 | 59.56 | 54.20 | 150.96 |
| 11 extended | 12,532.49 | 41,712.41 | 2,698.38 | 2,999.79 | 94,483.49 |
| Extended excluding coroutine sieve | 12,335.58 | 9,510.56 | 2,683.82 | 2,775.08 | 94,275.61 |
| 9 Benchmarks Game | 8,200.25 | 7,385.75 | 3,968.59 | 2,830.02 | 85,512.57 |

The [detailed tables](tables.md) give absolute milliseconds, differences,
Julia minima, and geometric means of Bender/comparator time (below 1 is
better for Bender). A geometric mean treats a tiny workload as equally
important as a long one. For instance, excluding the sieve Bender took
**2,825 ms more** than Julia in total despite a 0.949× geometric mean.

| Reviewed subset | Rows | Bender ms | Peer ms | Bender minus peer ms | Geometric mean |
|---|---:|---:|---:|---:|---:|
| Extended / Julia | 6 | 9,430.73 | 5,879.95 | +3,550.78 | 1.129× |
| Extended / C | 8 | 10,677.61 | 2,051.51 | +8,626.10 | 3.742× |
| Extended / Rust | 6 | 5,318.24 | 1,666.21 | +3,652.03 | 2.946× |
| Extended / SBCL | 8 | 11,330.16 | 4,486.69 | +6,843.47 | 2.039× |
| Game / Julia | 7 | 6,310.39 | 6,268.64 | +41.75 | 0.989× |
| Game / C | 4 | 2,686.17 | 793.96 | +1,892.21 | 3.213× |
| Game / Rust | 8 | 7,090.26 | 2,486.69 | +4,603.57 | 3.821× |
| Game / SBCL best | 8 | 7,090.26 | 4,588.40 | +2,501.86 | 2.519× |

Each peer has its own subset. The [extended policy](../../micro/extended/panel-work-policy.json)
and [Game policy](../../benchmarksgame/game_work_policy.py) source pins
verified. These are source-level comparisons, not proof of identical
machine work. For Julia the extended subset is binary trees, Merkle trees,
LRU, JSON, SHA-256 and OpenSimplex. The Game comparison drops immutable
leaf reuse in binary trees and overlapping versus consumed regex matches.
The C Game subset also drops the custom hash table and three FP variants.

## What accounts for the gaps?

- **Matrix multiplication:** 95.375 vs Julia 42.601 ms, a 52.774 ms
  difference out of a 52.952 ms micro total gap. This was the only
  micro over 1.5× Julia by unrounded medians. The separate prebuilt f64
  CPU test still took Bender 87.854 ms. Bender's ordered CPU evaluation
  and Julia BLAS have different rounding contracts, and the stock inputs
  differ. [Prior shared-input investigation](../../../docs/internals/milestone-2026-12-15.md).
  Printing went the other way: 5.231 vs 6.021 ms. The extra Bender-only
  matrix loop took 61.461 ms native and 712.208 ms interpreted.
- **LRU:** 5,167.2 vs Julia 1,207.5 ms. Its 3,959.7 ms gap alone exceeds
  the entire matched extended gap. The array-based Bender implementation
  allocates fresh nodes and splits the LCG arithmetic; Rust reuses evicted
  nodes. The paired record port still took 4,934.6 ms. These measurements
  identify where to investigate, not the cost of each operation.
- **Coroutine prime sieve:** 196.9 vs Julia 32,201.8 ms. Different
  coroutine mechanisms make this an inappropriate basis for a general
  speed claim. On the reviewed extended rows Bender was faster than Julia
  on JSON (844.7 vs 1,237.1 ms) and OpenSimplex (353.1 vs 1,128.2 ms).
- **Game:** k-nucleotide cost 869.6 ms more than Julia; spectral norm
  saved 573.3 ms. The 41.75 ms reviewed aggregate difference is smaller
  than the observed run-to-run noise. Julia's separate warm kernel times
  exclude process startup; no Bender whole-process ratio uses them.
- **Representation:** in the separate 8-million-step N-body pass, native
  stock/records/idiomatic took 1,263.6 / 1,432.3 / 198,547.4 ms. The
  records improvement does not extend to the idiomatic port. See all
  [11 paired workloads](tables.md#variants-medians). PGO replay succeeded
  for all 11 extended entries; the trained images took 13,481.1 ms in
  total vs 12,532.5 for untrained native. No training time is included.

## Other workloads

- [Million-hop dependency chain](tables.md#million-medians), five valid
  totals each: Rust/Tokio 641, Go 1,193, Erlang 1,694, Bender fibers 2,253,
  local Bender processes 2,549, routed Bender processes 6,032, Ruby lazy
  fibers 6,818 and Python asyncio 23,394 ms. All returned 1,000,000.
  Spawn and handoff medians are separate and need not sum to the median
  total. Routing requested 11 lanes; affinity may co-locate the chain.
  Stateful processes, lazy fibers and tasks use different scheduling and
  mailbox models. This is serial latency, not parallel throughput.
  A separate live-set probe reported 1,621 MiB Bender peak RSS and 2,639
  MiB Erlang marginal VM memory; the counters are not directly comparable.
- [P1](tables.md#p1-medians): 10,000 iterations, nine words checked.
  Bender native 13.398 ms wall / 2.015 ms kernel vs SBCL 25.824 / 1.009.
  Separate single offline builds: 566 ms plain, 324 ms native; no inference
  about build speed from one run. No startup-only time inferred by subtraction.
- [Internal](tables.md#internal-medians) totals convert the printed rounded
  ns/op rates to ms for all operations. [Diagnostics](tables.md#diagnostics-medians)
  use process wall times, including startup, sleeps and teardown. Rows use
  their scripts' own checks; they are not common-work comparisons.
  The Apple GPU, pi-sum, record and smaller wave panels are separate.

## Scope and exclusions

Apple M2 Pro, 12 CPUs, 16 GiB, macOS 26.6.2 arm64. Another workload was
active; the Game quiet preflight failed. The full-size exploratory run kept
the pair sampler and one retry. All 45 original timed rounds were flagged.
Only originals enter the table. No quiet-host qualification or upstream
Benchmarks Game rankings. Example spread: Julia extended binary trees
385–1,162 ms. The extended wait4 runner checks completion about every 10 ms;
small differences and short rows have limited resolution.

- Fixed reference: native AOT without PGO, hard JIT off for micro/extended;
  Game uses its own `--native --no-auto-pgo` launcher with automatic JIT
  allowed. Source VM uses `--no-jit`. A mode label does not prove that
  every hot loop compiled. Setup, profiling, builds and retries are separate.
- Five blocks of 20 micro configurations, plus Numba separately. Swift
  Fibonacci and Fortran pi were below the harness floor and omitted.
  The stock micro ports differ in input generation, repetition, arithmetic
  and output handling. Startup and compilation are outside their timers.
- Extended: 229 successful five-sample cells in the original panel, all
  timed outputs accepted. The command returned nonzero. Go LRU lacked
  `go.mod`; staging `orderedmap` v1.8.0 with tracked `go.sum` recovered it.
  Stock SBCL spectral norm failed preflight; its serial reader branch
  passed, as did serial fannkuch. The four-worker fannkuch result stays
  separate. Both Haxe JSON ports are disabled for mismatching formatting.
  Fortran has two extended ports. No substitutes for missing ports.
- Game: 19 preliminary checks, then 124 available program/arm combinations
  at small and perf size, including warm Julia. All 1,488 full-size runs
  including warmups and retries passed output checks. Supplemental source VM
  covered nine programs, with native and VM tvec variants for three.
  Python, Chez, Lua, LuaJIT and Ruby have five ports each.
- C#, Scala, R, Octave, Mathematica and Stalin had no runnable local
  toolchains. No verified Julia MPS or private ANE image. Historical
  compiler experiment replays and hardware feasibility tests are outside
  the language panels. `lane-rt` and parked/captured `proc-footprint`
  printed measurements but did not terminate within 120 s; smaller reruns
  reproduced the problem. Excluded. The isolated desktop-JIT pi adapter
  failed its byte comparison (nanbox helper block and mask differ); no
  compile/map times reported from that probe.

## Recover or rerun

Local private receipts: `~/Bender-Recovery/2026-12-16/languages-4863bde4a/`.
281 entries, including manifests, checked profiles, logs, input hashes,
load readings and the adapter diff. SHA-256 of `SHA256SUMS`:
`a13bf8c64ed730fb95cc7783866d3a49b09b21d9a6249a8e4392cbc345782f64`.
The CSV and tables are also tracked. From the repository root:

```sh
r=bench/results/languages-4863bde4a
p="$HOME/Bender-Recovery/2026-12-16/languages-4863bde4a"
(cd "$p" && shasum -a 256 --quiet -c SHA256SUMS)
python3 -B "$r/report.py" "$p" build/regenerated
diff "$r/tables.md" build/regenerated/tables.md
diff "$r/milliseconds.csv" build/regenerated/milliseconds.csv
```

For new measurements use a clean checkout containing this report, an
unused output directory, no inherited Bender flags, and the toolchains
in the [panel guide](../../micro/panel/README.md). This run used Julia
1.13.5, Apple Clang 21, Rust 1.100.1, SBCL 2.6.11, Go 1.27.5, Zig 0.17.1,
Swift 6.4.4, GNU Fortran 16.2, JDK 27, Node 26.15, Python 3.14.2,
Ruby 4.0.10, Haxe 4.3.7, Lua 5.5.1, LuaJIT 2.1, Bun 1.4.3, Deno 2.9.9
and Chez 10.4.1. The wave supplement needs Erlang and Cargo with Tokio.
Fetch dependencies per the panel guide or use the pinned caches. Run
serially on a quiet host; inspect failures before reducing. The Game perf
command below requests the full preflight. The archived busy run explicitly
used `--skip-quiet-check` after a separate failed preflight.

```sh
exec </dev/null
r=bench/results/languages-4863bde4a
p="$PWD/build/comparison"
export NATIVE_EXECUTORS=1 OPENBLAS_PREFIX=/opt/homebrew/opt/openblas JAVA_HOME=/opt/homebrew/opt/openjdk
make -j5
make test-benchmarksgame test-benchmark-build-cleanup
sh bench/micro/bench-all --no-build-bender --blocks 5 --all-langs --suites eight-row --out "$p/micro"
sh bench/micro/bench-all --no-build-bender --blocks 5 --langs julia,c,rust,zig,go,swift,sbcl,javascript,luajit,lua,python,java,haxe,fortran,bender-all --suites extended --build-hl --include-mt --out "$p/extended"
g=bench/benchmarksgame
python3 -B "$g/game_fasta_reference.py" "$g/expected/input.400000.fa"
python3 -B "$g/compare-languages.py" build "$p/game-small"
python3 -B "$g/compare-languages.py" measure "$p/game-small" --size small --pairs 1 --skip-quiet-check
python3 -B "$g/compare-languages.py" build "$p/game-busy"
python3 -B "$g/compare-languages.py" measure "$p/game-busy" --size perf --pairs 5
/usr/bin/python3 -m venv "$p/numba39"
"$p/numba39/bin/python" -m pip install numba==0.60.0 scipy==1.13.1 numpy==2.0.2 llvmlite==0.43.0
for a in repairs startup variants game wave runtime numba; do
  timeout -k 15s 5200s python3 -Bu "$r/supplement.py" "$p" "$a"
done
export BENDER_NO_PROFILE=1 BENDER_NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools"
python3 -B bench/micro/records/run.py build/bender "$p/records"
python3 -B bench/micro/pi-sum/run.py prepare "$p/pi"
python3 -B bench/micro/pi-sum/run.py panel "$p/pi"
sh bench/cross-runtime/run.sh 1000000
python3 -B "$r/report.py" "$p" build/regenerated
make clean-benchmark-builds BENCHMARK_OUT="$p/micro"
make clean-benchmark-builds BENCHMARK_OUT="$p/extended"
```
