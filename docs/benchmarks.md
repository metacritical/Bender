# Benchmarks across languages

These AI-run measurements use the integrated Stage 1 compiler at
[`688345da3`](https://github.com/metacritical/Bender/commit/688345da3d96a766d8da785e6621cdeee978c6bb)
on an Apple M2 Pro with 12 CPU cores, macOS 26.6.2 ARM64 and Apple Clang 21.
They cover one host under load. Use the times to identify differences worth
investigating. Small gaps can change sign on a rerun.

## Current comparison panels

| Question | Evidence |
| --- | --- |
| How fast is a prebuilt application? | [Production WPO, C and Spinel](#production-wpo-c-and-spinel), [Go](#go), [seven runtimes](#seven-runtime-comparison) |
| What does a fixed bytecode template change? | [Permutation experiment](#permutation-experiment) |
| How do Lisp implementations compare inside a process? | [Bender and SBCL](#bender-and-sbcl) |
| How much does generated testing cost? | [Spec tester](#spec-tester) |
| How expensive are launch, local installation, SQLite and loopback requests? | [Runtime comparison](#runtime-tasks) |
| What code actually ran? | [Compiler measurements and limitations](benchmark-performance.md) |

Times are **median milliseconds** unless specified otherwise. Lower is
better. A ratio of 1.25× means Bender took 25% longer than the named
comparison. Each aggregate gives equal weight to each input. Keep the
panels separate: input sets, compiler options, reference ports, process
launch and measurement order differ.

## Production WPO, C and Spinel

[Nine inputs and all launches](../bench/results/stage1-688345da3/paired.json) ·
[Runner](../bench/wpo_spinel_paired.py) · [Ports and reference outputs](../bench/benchmarksgame)

Each row measures a fresh process including startup, input and output.
The runner discards one warm-up per implementation and then runs all six
orders once. It computes ratios from each implementation's median.
`FASTA 400000` means standard input generated with that parameter:
4,000,000 sequence characters across three records.

| Program | Input | Bender | C | Spinel | Bender / C | Bender / Spinel |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| fasta | 700000 | 808.973 | 84.968 | 171.485 | 9.521× | 4.717× |
| binary-trees | 16 | 181.160 | 242.580 | 311.203 | 0.747× | 0.582× |
| mandelbrot | 1600 | 188.822 | 172.494 | 170.640 | 1.095× | 1.107× |
| revcomp | FASTA 400000 | 148.810 | 162.325 | 32.701 | 0.917× | 4.551× |
| k-nucleotide | FASTA 400000 | 1930.230 | 221.218 | 612.711 | 8.725× | 3.150× |
| regex-redux | FASTA 400000 | 1117.500 | 1400.103 | 892.630 | 0.798× | 1.252× |
| nbody | 5000000 | 258.510 | 246.933 | 540.102 | 1.047× | 0.479× |
| spectralnorm | 5500 | 1217.196 | 1160.588 | 1365.546 | 1.049× | 0.891× |
| fannkuch | 10 | 631.446 | 173.273 | 224.558 | 3.644× | 2.812× |

The geometric mean was **1.800× C** and **1.591× Spinel**. Bender had
the lowest median on binary trees. It took within 5% of C time on N-body
and spectral norm. The two largest gaps against C were FASTA and
K-nucleotide. The one-minute load average ranged from 5.50 to 6.79
across measured blocks.

- **Bender:** `build --production --no-jit --no-pgo --no-incremental`.
  This enables the [ten WPO families](architecture.md#what-each-wpo-pass-needs)
  and permits VM fallback. The runner rejects the experimental permutation
  executor in any of these nine builds.
- **C:** Clang, C11, `-O2 -fno-fast-math -ffp-contract=off`.
- **Spinel:** the Ruby ports compiled with
  [Spinel `c8adb1c6`](https://github.com/matz/spinel/tree/c8adb1c62cf702d16df37a083071464df8c105fa).
  In temporary copies of FASTA, reverse complement and K-nucleotide
  the runner uses `String.new`
  for mutable empty strings. The JSON records both source hashes.
- **Validation:** compare bytes through SHA-256 against pinned outputs.
  Check all three implementations on small inputs. Also check the VM
  and forced native fallback on small and performance inputs. Every
  measured launch must exit successfully and match the reference.

## Permutation experiment

This extra comparison changes one option: `BENDER_WPO_I32_PERMUTATION=1`.
After a warm-up, six alternating pairs compare ordinary production WPO
against a [prewritten C executor selected by bytecode](architecture.md#how-bytecode-patterns-become-c).
The runner checks for its generated symbol and verifies small input with
and without forced fallback. The two medians below come from that separate
run. The experiment contributes to none of the aggregate results.

| Program | Input | Production | Template enabled | Enabled / production |
| --- | ---: | ---: | ---: | ---: |
| fannkuch | 10 | 635.494 | 163.144 | 0.257× |

The template reduced median elapsed time by 74.3% for this exact
instruction sequence. All six paired comparisons favored the template.

The [negative test](../test/suite-wpo-call-abi.ben) changes the initial
checksum to 7. For input 7 this changes the checksum from 228 to 235,
while the maximum flip count stays 16. The recognizer must decline the
changed program even when the experiment is enabled.

## Go

[Paired samples](../bench/results/stage1-688345da3/go.json) ·
[Runner](../bench/wpo_go_paired.py) · [Go ports](../bench/benchmarksgame/ports/go)

The Go comparison reuses five production executables from the nine-input
run and verifies their hashes. The runner builds each Go file separately
and sets `GOMAXPROCS=1`. It verifies small outputs, discards one warm-up
pair and alternates order over six measured pairs. Each ratio divides the
median Bender time by the median Go time in this run.

| Program | Input | Bender | Go | Bender / Go |
| --- | ---: | ---: | ---: | ---: |
| mandelbrot | 1600 | 187.483 | 236.183 | 0.794× |
| spectralnorm | 5500 | 1217.579 | 1521.667 | 0.800× |
| fannkuch | 10 | 631.512 | 171.462 | 3.683× |
| binary-trees | 16 | 179.105 | 348.032 | 0.515× |
| nbody | 5000000 | 258.541 | 232.684 | 1.111× |

The geometric mean was **1.060× Go** with Go 1.27.5. Bender finished
ahead on three inputs. Fannkuch was the largest gap in the other direction.
The one-minute load average ranged from 5.30 to 6.12.

## Seven-runtime comparison

[All attempts and load flags](../bench/results/stage1-688345da3/languages.json) ·
[Runner](../bench/benchmarksgame/compare-languages.py)

These are the same five input sizes as the Go table. This harness uses
the lower-level `--aot --native --no-auto-pgo` route with ten explicit
WPO switches. It omits the production profile's budget policy and leaves
runtime JIT at its default. `sbcl-best` uses the optimized Common Lisp port
where supplied. C uses `-O2`; Rust uses `-C opt-level=3 -C target-cpu=native`.
Each implementation must match the same output pin.

| Program | Bender | C | Rust | SBCL-best | Chez Scheme | Bun | LuaJIT |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| mandelbrot | 231.847 | 183.946 | 181.641 | 235.415 | 287.928 | 231.703 | 503.256 |
| spectralnorm | 1289.790 | 1195.215 | 1192.355 | 1635.094 | 7847.816 | 1955.786 | 1300.438 |
| fannkuch | 663.554 | 180.555 | 230.735 | 238.150 | 503.161 | 181.197 | 342.042 |
| binary-trees | 232.635 | 288.232 | 286.283 | 173.809 | 235.893 | 283.668 | 865.929 |
| nbody | 288.307 | 235.694 | 234.418 | 288.947 | 2242.396 | 395.664 | 501.083 |
| Bender / peer | 1.000× | 1.370× | 1.278× | 1.228× | 0.464× | 1.080× | 0.668× |

One warm-up precedes five measured groups with rotated order. The last
row takes the geometric mean of the five **median paired ratios**. Each
ratio uses times from the same group. Dividing the two displayed medians
can give a different answer. The runner retries a group once when an
unrelated, non-exempt process uses more than 15% CPU in a sample.
**All 25 original groups and all 25 retries triggered the load warning.**
Statistics retain the first attempt. All 420 launches, counting warm-ups
and retries, produced the expected output.

The largest gap against C was Fannkuch. Bender finished ahead of C and
Rust on binary trees, while SBCL-best had the lowest median on that input.
The comparison used Rust 1.100.1, SBCL 2.6.11, Chez Scheme 10.4.1,
Bun 1.4.3 and LuaJIT 2.1.1795877850.

## Bender and SBCL

[Numeric samples](../bench/results/stage1-688345da3/spec-lisp-loops.json) ·
[Application samples](../bench/results/stage1-688345da3/spec-lisp-panel.json)

Both panels compare **warm batches** in ten balanced blocks with SBCL
2.6.11, excluding compilation and startup. Source uses the normal Bender
runtime. AOT and
WPO use `--release --no-pgo --no-incremental` with `--no-wpo` or `--wpo`.
Both can fall back to bytecode. SBCL compiles the algorithms with default
settings and again with explicit declarations. The last column counts
blocks where WPO took less time than declared SBCL, out of ten.

### Numeric loops

Each [binary64 kernel](../bench/aot-loops/README.md) gets 64 warm-up calls
and 512 timed calls, cycling lengths 32,768 through 32,705. Every checksum
must match the Bender source result. These programs use no Spec contracts.

| Kernel | Source | AOT | WPO | SBCL default | SBCL declared | WPO wins |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| reduction | 91.688 | 15.639 | 15.903 | 105.065 | 15.668 | 4 |
| midpoint | 405.093 | 15.721 | 15.729 | 242.423 | 20.798 | 10 |
| swap | 106.020 | 15.588 | 15.711 | 97.860 | 15.780 | 6 |

The reduction and swap medians were close for the two native builds and
declared SBCL. On midpoint both native builds took about 15.7 ms. WPO
finished ahead of declared SBCL in all ten blocks. These three rows give
little evidence of an incremental improvement from WPO over ordinary AOT.

### Application kernels

The [application panel](../bench/spec-lisp-panel/README.md) checks each
kernel against an independent Python calculation. Each batch follows a
warm-up and an explicit GC. The ports differ in representation and
allocation. For example, the closure test stores functions and invokes
them through an array; the symbol test builds and interprets a list.

| Kernel | Source | AOT | WPO | SBCL default | SBCL declared | WPO wins |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| fib | 54.383 | 3.907 | 3.907 | 15.245 | 5.090 | 10 |
| tak | 40.941 | 17.669 | 17.703 | 16.268 | 3.194 | 0 |
| binary-trees | 75.785 | 39.981 | 27.751 | 10.416 | 5.183 | 0 |
| hash-lookup | 25.268 | 17.702 | 17.536 | 14.867 | 7.926 | 0 |
| closures | 21.140 | 31.463 | 32.022 | 3.829 | 2.991 | 0 |
| symbols | 33.016 | 28.744 | 28.547 | 8.001 | 4.076 | 0 |
| sorting | 20.607 | 15.518 | 15.592 | 11.790 | 6.781 | 0 |
| matrix | 71.977 | 5.055 | 5.079 | 31.065 | 5.134 | 6 |

WPO finished ahead on Fibonacci in all ten blocks. The matrix medians
were within 2%. Declared SBCL led in every block for the other six
kernels. Binary trees improved from 39.981 ms under AOT to 27.751 ms
under WPO, while the Bender source mode beat both builds on closures.
This binary-trees kernel uses depth 12 and 128 repetitions. The process
panels use a different program at depth 16.

## Spec tester

[Raw samples and rates](../bench/results/stage1-688345da3/spec-tester.json) ·
[Method](../bench/spec-tester/README.md) · [Testing guide](clj-spec.md)

Three fresh processes per mode, rotating order, JIT disabled, seed 12345.
VM runs the source; AOT uses release without WPO; WPO uses production.
Timers exclude launch, build, preparation and result checks. Peak RSS
is the largest process footprint across the three runs, including setup.

| Operation | VM | AOT | WPO |
| --- | ---: | ---: | ---: |
| fixtures | 11.718 | 11.026 | 11.231 |
| validation | 8.112 | 8.761 | 8.454 |
| permutations | 3.749 | 3.823 | 3.663 |
| property | 9.551 | 11.018 | 10.644 |
| detect_failure | 5.541 | 6.162 | 6.335 |
| shrinking | 6.636 | 7.672 | 7.113 |
| serialize | 3.716 | 3.021 | 2.992 |
| deserialize | 5.037 | 4.667 | 4.655 |
| replay | 16.846 | 15.974 | 16.692 |
| reference | 14.449 | 14.304 | 16.196 |
| Peak RSS (MiB) | 36.641 | 34.516 | 34.547 |

Generation, property checking, replay and reference comparison each use
4,096 int32 pairs. Validation includes another 4,096 invalid variants.
The permutation batch contains all 720 orderings of six values. Detection
stops at row 3,072. Shrinking runs 64 failures, each reducing 1,000,000
to 37 in 28 probes. Each serialization operation handles 73,758 bytes.
Structured generators, state-machine checks and coordinating three
executables have separate costs outside these timers.

## Runtime tasks

[Samples](../bench/results/stage1-688345da3/runtime.json) ·
[Harness](../bench/runtime-m2/run.py)

`vm` runs a source file under the normal runtime policy. `aot` and `wpo`
are release builds with `--no-wpo` and `--wpo`, respectively. Startup
includes launch through exit on warm filesystem caches. Local installation
uses a dependency-free package in a fresh directory with no registry
access. The Bender driver uses `bundle/install`; Node uses npm. The
managers can perform different linking, manifest and lockfile work.

| Runtime | CLI startup | Local install | SQLite 10k | CPU 100M |
| --- | ---: | ---: | ---: | ---: |
| vm | 9.531 | 11.022 | 3.898 | 1881.109 |
| aot | 9.296 | 10.847 | 3.963 | 1379.438 |
| wpo | 9.240 | 10.326 | 3.985 | 1373.599 |
| bun | 12.979 | 8.121 | 3.029 | 3460.584 |
| deno | 16.318 | 11.563 | 5.319 | 752.980 |
| node | 51.310 | 223.692 | 2.998 | 3270.148 |

Startup and install use 20 and five samples after one discarded attempt.
SQLite uses seven processes, timing one in-memory transaction with 10,000
prepared inserts. The CPU column times 100 million dependent modular
updates in each of three processes. These last two columns exclude startup.
The harness checks the installed file, row count and final numeric value.
The Bender builds and Bun used SQLite 3.51.0; Deno and Node used 3.55.0.
The fastest median in each column came from a different runtime: Bender
WPO for startup, Bun for local install, Node for SQLite and Deno for CPU.
This run used Bun 1.4.3, Deno 2.9.9, Node 26.15.1 and npm 11.21.3.

### Loopback requests

These numbers are **requests per second**; higher is better. Bender and
`node-tcp` recognize a fixed GET request over TCP and send a prebuilt
reply. Bun, Deno and `node` use their HTTP servers and perform additional
protocol work. Compare the minimal handlers separately.

| Server | Median | Minimum | Maximum |
| --- | ---: | ---: | ---: |
| vm | 132330 | 126180 | 132951 |
| aot | 131279 | 131221 | 132191 |
| wpo | 128284 | 112468 | 131166 |
| bun | 112646 | 111646 | 112800 |
| deno | 107965 | 106666 | 109809 |
| node | 95111 | 94529 | 96871 |
| node-tcp | 128434 | 123590 | 129689 |

Three trials per server, one second of warm-up and four timed seconds.
A four-thread client on the same host uses 64 keep-alive connections with
one outstanding request per connection. It checks status, length and body.
TLS, pipelining, request bodies and latency percentiles are outside the
test. The client competes for CPU. These short runs cannot establish
production capacity.

## Reproduce the measurements

To check the tables offline from the current checkout, run
`make test-stage1-report` with Python 3.10 or newer. The
[report script](../bench/stage1_report.py) reads the published JSON,
checks inputs, ordering and sample counts, and recalculates the table rows.

For fresh timings, use the [reproduction instructions](../bench/results/stage1-688345da3/README.md)
with a clean checkout of the measured revision and new output directories.
Run one panel at a time on an idle host. Record the platform, compiler
versions and all overrides when comparing results.

## First session with an older Spinel

The first [nine-program comparison](../bench/results/stage1-688345da3/paired-october.json)
used Spinel `50efd5577` from October. Bender took **1.829× C** and
**0.713× Spinel** by geometric mean. The one-minute load average ranged
from 11.13 to 25.69. N-body and regex-redux took 6,152.736 and 9,108.477 ms
respectively under that Spinel build. The [corresponding Go comparison](../bench/results/stage1-688345da3/go-october.json)
gave **1.071× Go**. The large differences from the earlier December
Spinel measurements prompted a second session using the December compiler
revision. The host load also changed. Treat the two sessions separately.

## Historical evidence

The [benchmark archive](benchmark-archive.md) preserves experiments with
earlier compilers, such as JIT startup, Apple GPU transfers, recursion,
worker counts and specific WPO passes. The [December 28 assessment](benchmark-history.md)
uses the older 80-case catalog with missing and rejected cells. For current
optimization opportunities see [Compiler measurements](benchmark-performance.md).
