# Historical comparisons across languages

Archived README summary for the seven-runtime check at `4c22f9112`:
1.128× C · 1.122× Rust · 1.018× SBCL-best · 0.377× Chez Scheme · 0.951× Bun · 0.567× LuaJIT.

The original process comparisons use Stage 1
[`4c22f9112`](https://github.com/metacritical/Bender/commit/4c22f9112b4c9d0e415284564f711fbd49560853).
The Lisp, Spec and runtime task panels use
[`688345da3`](https://github.com/metacritical/Bender/commit/688345da3d96a766d8da785e6621cdeee978c6bb).
These AI-run measurements cover one shared Apple M2 Pro with 12 CPU cores,
macOS 26.6.2 ARM64 and Apple Clang 21. Small gaps can change sign on a rerun.

## Current comparison panels

| Question | Evidence |
| --- | --- |
| Which backend runs a warm numerical loop fastest? | [ARM64 code generation](#arm64-code-generation) |
| How fast is a prebuilt application? | [Production WPO and C](#production-wpo-and-c), [Go](#go), [seven runtimes](#seven-runtime-comparison) |
| How much does FASTA's source layout matter? | [FASTA source comparison](#fasta-source-comparison) |
| What does a fixed bytecode template change? | [Permutation experiment](#permutation-experiment) |
| Why did production time change? | [Initial regression](benchmark-performance.md#what-changed-in-production), [guarded updates and array fills](benchmark-performance.md#guarded-updates-and-array-fills), [matched subsets](benchmark-performance.md#matched-results-by-program-set) |
| What remains for Stage 1 and the runtime? | [Calls, buffers, tables, allocation and fibers](benchmark-performance.md#where-application-time-goes) |
| How do Lisp implementations compare inside a process? | [Bender and SBCL](#bender-and-sbcl) |
| How much does generated testing cost? | [Spec tester](#spec-tester) |
| How expensive are launch, local installation, SQLite and loopback requests? | [Runtime comparison](#runtime-tasks) |
| What code actually ran? | [Compiler measurements and limitations](benchmark-performance.md) |

Times are **median milliseconds** unless specified otherwise. Lower is
better. A ratio of 1.25× means Bender took 25% longer than the named
comparison. Each aggregate gives equal weight to each input. Keep the
panels separate: input sets, compiler options, reference ports, process
launch and measurement order differ.

## ARM64 code generation

The AI-run comparison at `9b0f2b94d` uses the same Apple M2 Pro for
three loops: add successive integers, integrate by the midpoint rule
and exchange two values repeatedly. Each process warms up with 64 calls
per kernel, then times 512 calls over 16,761,088 loop iterations per
kernel. The timer excludes startup and compilation. Lower is better.

Median milliseconds per batch across 26 balanced rounds:

| Configuration | Reduction | Midpoint | Swap |
|---|---:|---:|---:|
| C reference, Apple Clang 21 | 15.84 | 19.53 | 16.01 |
| Optimized SBCL 2.6.11 | 16.08 | 21.22 | 15.93 |
| Bender VM | 92.45 | 409.27 | 106.77 |
| Bender generated C, Apple Clang 21 | 15.97 | 16.10 | 15.95 |
| Direct ARM64 | 51.40 | 79.22 | 48.65 |
| Direct with three passes | 26.66 | 30.16 | 26.41 |
| Direct with five passes | 26.85 | 31.40 | 26.50 |

All 1,014 timed checksums matched across 13 configurations, including
the individual experiments omitted from the table. LLDB confirmed entry
into all 27 direct bodies in separate probes. The three-pass build had
the lowest direct medians here. Small differences can vary on a shared
machine. Generated C retained a clear lead over every direct variant.

The three experimental switches combine interval analysis (`RANGES`),
branch facts (`EDGE_FACTS`), moves that preserve recovery state
(`RECOVERY_COPIES`). The five-pass variant adds compact instructions (`ARM64_FAST`) and
deferred NaN checks (`NAN_CHAIN`). Each name takes the prefix
`BENDER_WPO_MACHINE_`. The runner also measures individual passes and
exact doubling separately. All native Bender builds use `--production
--no-pgo --no-jit --no-incremental`.

To repeat on Apple Silicon with Apple Clang, LLDB, Python 3.10+ and
SBCL, use a clean checkout and a fresh output directory:

```sh
export CC=clang NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 BENDER_NO_PROFILE=1
make clean
make -j6 all build/bender.h
build/bender -v
out=$(mktemp -d)
make bench-wpo-arm64-math ARGS="--out $out/loops"
```

The [runner](../bench/wpo_arm64_math.py) compares outputs against the
VM, checks forced fallback, records SBCL disassembly and compares the
direct object instructions with the linked code. Separate LLDB probes
check entry into each direct body. See [how the backends divide the
work](architecture.md#who-generates-the-instructions) and the separate
[libtcc measurements](benchmark-performance.md#what-the-linker-experiment-tested).

## Production WPO and C

[Nine inputs and paired samples](../bench/results/stage1-4c22f9112/paired.json) ·
[Runner](../bench/wpo_c_paired.py) · [Ports and reference outputs](../bench/benchmarksgame)

Each row measures a fresh process including startup, input and output.
After a discarded warm-up, six blocks ran each program in a fresh process.
Bender ran before C in three blocks and after C in three. Each ratio divides
the median Bender time by the median C time on that input.
`FASTA 400000` means standard input generated with that parameter:
4,000,000 sequence characters across three records.

| Program | Input | Bender | C | Bender / C |
| --- | ---: | ---: | ---: | ---: |
| fasta | 700000 | 800.713 | 83.670 | 9.570× |
| binary-trees | 16 | 168.804 | 239.036 | 0.706× |
| mandelbrot | 1600 | 183.921 | 168.345 | 1.093× |
| revcomp | FASTA 400000 | 137.460 | 141.132 | 0.974× |
| k-nucleotide | FASTA 400000 | 1287.801 | 212.201 | 6.069× |
| regex-redux | FASTA 400000 | 1089.215 | 1365.537 | 0.798× |
| nbody | 5000000 | 251.518 | 242.200 | 1.038× |
| spectralnorm | 5500 | 1191.981 | 1136.700 | 1.049× |
| fannkuch | 10 | 378.864 | 170.199 | 2.226× |

The geometric mean was **1.637× C**. Bender took less time on binary trees,
reverse complement and regex redux, and was within 5% of C on N-body and
spectral norm. FASTA and K-nucleotide had the largest gaps. The one-minute
load average ranged from 4.27 to 5.08 across measured blocks.

- **Bender:** `build --production --no-jit --no-pgo --no-incremental`.
  This requests [ten common WPO families](architecture.md#what-each-wpo-pass-needs),
  guarded table updates and checked integer array fills. The original
  bytecode remains available for fallback. The runner rejects the experimental permutation
  executor in any of these nine builds.
- **C:** Clang, C11, `-O2 -fno-fast-math -ffp-contract=off`.
- **Validation:** compare bytes through SHA-256 against pinned outputs.
  Check both implementations on small inputs. Also check the VM
  and forced native fallback on small and performance inputs. Every
  measured launch must exit successfully and match the reference.

## FASTA source comparison

At `93369de99`, the [single-buffer Bender variant](../bench/benchmarksgame/variants/fasta-buffered.ben)
finished **2.81× as fast** as the [original Bender program](../bench/benchmarksgame/fasta.ben)
through the same production C backend. It won all ten paired runs. This
AI-run comparison measures a source change. It leaves the nine-program
aggregate above unchanged.

| Implementation | Median ms |
| --- | ---: |
| C, Apple Clang 21 | 86.471 |
| SBCL 2.6.11, bounded seed | 109.816 |
| SBCL 2.6.11, fixnum seed | 127.143 |
| Bender via C, single buffer | 293.202 |
| Bender via C, original | 824.438 |
| Bender VM, single buffer | 546.744 |
| Bender VM, original | 1042.703 |

Both Bender versions carry the seed from the second record to the third
and search cumulative probabilities in order. The original calls two
helpers per draw and converts each completed line to a string. Like the
[bounded SBCL port](../bench/benchmarksgame/sbcl-best/fasta.lisp), the new
variant keeps the seed local, reads double-precision thresholds and fills
one byte buffer. At N=700,000 that buffer holds 7,116,745 bytes. The
original streams output in smaller batches. The [C port](../bench/benchmarksgame/ports/c/fasta.c)
writes individual lines through buffered standard I/O.

The buffered Bender version still took 2.67× the bounded SBCL time.
Clang and bounded SBCL used integer multiplication and shifts for the
constant remainder. Bender's generated executor used signed division
and checked the index on each threshold read. Both Bender build modes
used generated C for the measured loop. Direct mode emitted zero ARM64
object bodies for either source.

The [runner](../bench/bytecode-coverage/fasta.py) checks all ten configurations
against an independent oracle at 16 sizes. It times fresh processes at
N=700,000, including startup and file output, on an Apple M2 Pro with
macOS ARM64. Each configuration runs once per block for ten balanced
blocks after a warm-up. Clang uses `-O3 -ffp-contract=off -fno-fast-math`.
Bender AOT uses `--production --no-jit --no-pgo --no-incremental`.
See [what ran in FASTA](benchmark-performance.md#what-ran-in-fasta) for
the two direct-mode fallback timings, a diagnostic edit to generated C,
the bytecode and ARM64 comparison, and the reproduction commands.

## Permutation experiment

This extra comparison changes one option: `BENDER_WPO_I32_PERMUTATION=1`.
After a warm-up, six alternating pairs compare ordinary production WPO
against a [prewritten C executor selected by bytecode](architecture.md#how-bytecode-patterns-become-c).
The runner checks for its generated symbol and verifies small input with
and without forced fallback. The two medians below come from that separate
run. The experiment contributes to none of the aggregate results.

| Program | Input | Production | Template enabled | Enabled / production |
| --- | ---: | ---: | ---: | ---: |
| fannkuch | 10 | 379.026 | 159.684 | 0.421× |

The template reduced median elapsed time by 57.9% for this exact
instruction sequence. All six paired comparisons favored the template.

The [negative test](../test/suite-wpo-call-abi.ben) changes the initial
checksum to 7. For input 7 this changes the checksum from 228 to 235,
while the maximum flip count stays 16. The recognizer must decline the
changed program even when the experiment is enabled.

## Go

[Paired samples](../bench/results/stage1-4c22f9112/go.json) ·
[Runner](../bench/wpo_go_paired.py) · [Go ports](../bench/benchmarksgame/ports/go)

The Go comparison reuses five production executables from the nine-input
run and verifies their hashes. The runner builds each Go file separately
and sets `GOMAXPROCS=1`. It verifies small outputs, discards one warm-up
pair and alternates order over six measured pairs. Each ratio divides the
median Bender time by the median Go time in this run.

| Program | Input | Bender | Go | Bender / Go |
| --- | ---: | ---: | ---: | ---: |
| mandelbrot | 1600 | 183.331 | 229.031 | 0.800× |
| spectralnorm | 5500 | 1184.815 | 1481.703 | 0.800× |
| fannkuch | 10 | 378.790 | 165.605 | 2.287× |
| binary-trees | 16 | 169.664 | 316.834 | 0.535× |
| nbody | 5000000 | 249.950 | 224.958 | 1.111× |

The geometric mean was **0.973× Go** with Go 1.27.5. Bender finished
ahead on three inputs. Fannkuch was the largest gap in the other direction.
The one-minute load average ranged from 4.22 to 4.60.

## Seven-runtime comparison

[All attempts and load flags](../bench/results/stage1-4c22f9112/languages.json) ·
[Runner](../bench/benchmarksgame/compare-languages.py)

These are the same five input sizes as the Go table. This harness uses
the lower-level `--aot --native --no-auto-pgo` route with twelve explicit
WPO switches (the ten common families plus `TABLE_HIT` and `I32_WRITERS`).
It omits the production profile's budget policy and leaves
runtime JIT at its default. `sbcl-best` uses the optimized Common Lisp port
where supplied. C uses `-O2`; Rust uses `-C opt-level=3 -C target-cpu=native`.
Each implementation must match the same output pin.

| Program | Bender | C | Rust | SBCL-best | Chez Scheme | Bun | LuaJIT |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| mandelbrot | 185.120 | 182.760 | 180.279 | 237.636 | 290.161 | 185.393 | 499.809 |
| spectralnorm | 1198.380 | 1146.614 | 1143.582 | 1555.447 | 7211.291 | 1850.554 | 1260.133 |
| fannkuch | 417.073 | 197.298 | 199.033 | 240.647 | 536.670 | 190.030 | 341.321 |
| binary-trees | 198.671 | 249.015 | 302.533 | 152.076 | 255.387 | 246.247 | 818.426 |
| nbody | 255.274 | 248.247 | 204.998 | 307.819 | 2152.882 | 370.930 | 485.012 |
| Bender / peer | 1.000× | 1.128× | 1.122× | 1.018× | 0.377× | 0.951× | 0.567× |

One warm-up precedes five measured groups with rotated order. The last
row takes the geometric mean of the five **median paired ratios**. Each
ratio uses times from the same group. Dividing the two displayed medians
can give a different answer. The runner retries a group once when an
unrelated, non-exempt process uses more than 15% CPU in a sample.
**20 of 25 measured groups and all 20 retries triggered the load warning.**
Statistics retain the first attempt. All 385 launches, counting warm-ups
and retries, produced the expected output. The five generated native C
files matched their production counterparts byte for byte. The images,
comparison programs and launch schedules still differ between panels.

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
test. The client uses CPU on the same host. These short runs cannot establish
production capacity.

## Reproduce the measurements

To check the tables offline from the current checkout, run
`make test-stage1-report` with Python 3.10 or newer. The
[original report script](../bench/stage1_report.py) and
[revision verifier](../bench/wpo_revision_report.py) check the published
inputs, ordering, sample counts and table rows.

For fresh timings, use the [reproduction instructions](../bench/results/stage1-688345da3/README.md)
with a clean checkout of the measured revision and new output directories.
Run one panel at a time on an idle host. Record the platform, compiler
versions and all overrides when comparing results.

## Earlier process measurements at 688345da3

The following tables preserve the original integrated compiler session.
This revision predates the two new production defaults. For the effect
of the compiler changes use the [matched comparisons](benchmark-performance.md#matched-results-by-program-set).

### Production WPO at 688345da3

[Nine-program samples](../bench/results/stage1-688345da3/paired.json) ·
[Go samples](../bench/results/stage1-688345da3/go.json)

Across nine programs Bender took **1.800× C** time. The corresponding
five-program run gave **1.060× Go**.
Load ranged from 5.50 to 6.79 in the first panel and 5.30 to 6.12 in the second.

| Program | Input | Bender | C | Bender / C |
| --- | ---: | ---: | ---: | ---: |
| fasta | 700000 | 808.973 | 84.968 | 9.521× |
| binary-trees | 16 | 181.160 | 242.580 | 0.747× |
| mandelbrot | 1600 | 188.822 | 172.494 | 1.095× |
| revcomp | FASTA 400000 | 148.810 | 162.325 | 0.917× |
| k-nucleotide | FASTA 400000 | 1930.230 | 221.218 | 8.725× |
| regex-redux | FASTA 400000 | 1117.500 | 1400.103 | 0.798× |
| nbody | 5000000 | 258.510 | 246.933 | 1.047× |
| spectralnorm | 5500 | 1217.196 | 1160.588 | 1.049× |
| fannkuch | 10 | 631.446 | 173.273 | 3.644× |

| Program | Input | Bender | Go | Bender / Go |
| --- | ---: | ---: | ---: | ---: |
| mandelbrot | 1600 | 187.483 | 236.183 | 0.794× |
| spectralnorm | 5500 | 1217.579 | 1521.667 | 0.800× |
| fannkuch | 10 | 631.512 | 171.462 | 3.683× |
| binary-trees | 16 | 179.105 | 348.032 | 0.515× |
| nbody | 5000000 | 258.541 | 232.684 | 1.111× |

The separate fixed permutation template reduced elapsed time by 74.3%.

| Program | Input | Production | Template enabled | Enabled / production |
| --- | ---: | ---: | ---: | ---: |
| fannkuch | 10 | 635.494 | 163.144 | 0.257× |

### Seven runtimes at 688345da3

[All attempts and load flags](../bench/results/stage1-688345da3/languages.json).
This earlier AOT run used the ten common WPO switches. All 420 launches
matched the reference. All 25 measured groups and all 25 retries were
flagged for load. The summary uses the original attempts.

| Program | Bender | C | Rust | SBCL-best | Chez Scheme | Bun | LuaJIT |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| mandelbrot | 231.847 | 183.946 | 181.641 | 235.415 | 287.928 | 231.703 | 503.256 |
| spectralnorm | 1289.790 | 1195.215 | 1192.355 | 1635.094 | 7847.816 | 1955.786 | 1300.438 |
| fannkuch | 663.554 | 180.555 | 230.735 | 238.150 | 503.161 | 181.197 | 342.042 |
| binary-trees | 232.635 | 288.232 | 286.283 | 173.809 | 235.893 | 283.668 | 865.929 |
| nbody | 288.307 | 235.694 | 234.418 | 288.947 | 2242.396 | 395.664 | 501.083 |
| Bender / peer | 1.000× | 1.370× | 1.278× | 1.228× | 0.464× | 1.080× | 0.668× |

## First session at 688345da3

The first [nine-program run](../bench/results/stage1-688345da3/paired-first.json)
gave **1.829× C**; the [five-program run](../bench/results/stage1-688345da3/go-first.json)
gave **1.071× Go**. Both sessions used the same Bender driver and Go version.
The one-minute load ranged from 11.13 to 25.69 in the first nine-program run.
Keep its samples separate from the second session.

## Historical evidence

The [benchmark archive](benchmark-archive.md) preserves experiments with
earlier compilers, such as JIT startup, Apple GPU transfers, recursion,
worker counts and specific WPO passes. The [December 28 assessment](benchmark-history.md)
uses the older 80-case catalog with missing and rejected cells. For current
optimization opportunities see [Compiler measurements](benchmark-performance.md).
