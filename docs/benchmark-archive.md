# Archive: benchmark and compiler experiments

**Historical results.** For the integrated Stage 1 build, start with
[Benchmarks](benchmarks.md). This page preserves earlier experiments so
that their input sizes, compiler revisions, policy choices, limitations and
data files stay together. Descriptions of defaults refer to the indicated
revisions. See the [architecture guide](architecture.md) for current behavior.

- [Earlier Spec and SBCL panels](#spec-tester-and-sbcl-comparisons)
- [December 29 runtime panel](#runtime-comparison)
- [Nine-input WPO experiment](#one-policy-across-nine-game-inputs)
- [Recursive calls](#stage-1-recursion) and [physical loops](#stage-1-physical-loops)
- [Pre-WPO baseline](#pre-wpo-baseline) and [earlier language reports](#archived-comparison-panels)

## Spec tester and SBCL comparisons

Three AI-authored panels separate validation costs from application speed.
The [tester panel](../bench/spec-tester/README.md) measures ten operations
including fixture generation and counterexample shrinking. The
[numeric loops](../bench/aot-loops/README.md) and
[eight application kernels](../bench/spec-lisp-panel/README.md) compare
Bender source, native AOT and WPO with default and declared SBCL builds.
Both compiled Bender profiles permit VM fallback. The numeric loops have
no Spec contracts; compiler selection and ordinary numerical guards can
accelerate those programs independently of the testing library.

### Eight application kernels

AI-run baseline on Apple M2 Pro, macOS ARM64, Bender `d44abaabd` and
SBCL 2.6.11. Median milliseconds per batch over ten balanced blocks, lower
is faster. Each of the 400 timed kernel batches and its warm-up matched
independently computed Python checksums. Compilation and startup are excluded.

| Kernel | Source | AOT | WPO | SBCL default | SBCL declared |
|---|---:|---:|---:|---:|---:|
| Fibonacci | 52.784 | 3.882 | 3.891 | 14.791 | 4.877 |
| Takeuchi | 40.291 | 17.355 | 17.333 | 15.730 | 3.043 |
| Binary trees | 72.756 | 36.998 | 36.700 | 9.778 | 4.777 |
| Hash lookup | 23.764 | 17.071 | 17.086 | 13.915 | 7.632 |
| Closures | 20.608 | 30.170 | 30.160 | 3.434 | 2.915 |
| Symbols and lists | 31.817 | 27.547 | 27.582 | 7.822 | 3.954 |
| Quicksort | 20.019 | 15.046 | 14.954 | 11.593 | 6.681 |
| Matrix multiply | 69.693 | 4.976 | 4.956 | 29.960 | 4.977 |

Each compiled Bender mode beat declared SBCL in 9/10 Fibonacci blocks.
Matrix times were close (5/10 WPO wins). Declared SBCL won every block
on the other six kernels. Bender source was faster than both compiled
modes on closures. Allocation and data representation differ between
languages; see the panel for details. This run predates WPO integration.
[Raw application samples](../bench/results/spec-lisp-panel-d44abaabd.json).

### Spec tester costs

On the same host and revision, with JIT disabled, median milliseconds over
three rotated runs per mode:

| Operation | Batch | VM | AOT | WPO |
|---|---:|---:|---:|---:|
| Generate int32 pairs | 4,096 rows | 10.759 | 10.667 | 10.676 |
| Validate | 8,192 rows | 7.962 | 8.238 | 8.386 |
| Permute | 720 rows | 3.588 | 3.530 | 3.565 |
| Check addition | 4,096 rows | 8.971 | 10.081 | 10.301 |
| Find first failure | 3,072 rows | 5.355 | 5.955 | 5.932 |
| Shrink int32 | 64 failures | 6.228 | 6.648 | 6.697 |
| Serialize | 73,758 bytes | 3.577 | 3.006 | 2.959 |
| Deserialize | 73,758 bytes | 4.573 | 4.284 | 4.204 |
| Replay | 4,096 rows | 15.232 | 15.461 | 15.255 |
| Compare with reference | 4,096 rows | 14.716 | 13.519 | 13.771 |

Maximum process RSS was 36.34 MiB (VM), 34.62 MiB (AOT) and 34.53 MiB
(WPO). It includes setup and checks. Rates depend on the shape of the
Spec and the callbacks. These rows measure the scalar framework, excluding
process orchestration and structured or state-machine workloads.
[Raw tester samples](../bench/results/spec-tester-d44abaabd.json).

## Runtime comparison

AI-run on 29 December 2026, Apple M2 Pro (12 CPU cores), macOS 26.6.2
ARM64. Bender `aecec01d3`, Bun 1.4.3, Deno 2.9.9, Node.js 26.15.1
and npm 11.21.3. Each cell is a median. Lower times are better.

| Runtime | CLI startup (ms) | Local install (ms) | SQLite 10k (ms) | CPU 100M (ms) |
|---|---:|---:|---:|---:|
| Bender source / VM | 13.28 | 14.68 | 4.54 | 2234 |
| Bender native AOT | 12.89 | 12.91 | 4.73 | 1162 |
| Bender AOT + WPO | 13.36 | 13.33 | 4.56 | 1274 |
| Bun | 12.82 | 10.75 | 3.81 | 3966 |
| Deno | 23.63 | 15.00 | 6.25 | 852 |
| Node.js / npm | 69.03 | 307.01 | 3.41 | 3718 |

Native AOT completed this arithmetic loop in about 52% of the source
time. Adding whole-program optimization (WPO) gave no further improvement.
Startup and SQLite differences between Bender modes were small in these runs.

* **Startup:** 20 fresh processes after one discarded launch per mode,
  measured from spawn through exit. Each runs a trivial file or its prebuilt
  executable. Filesystem caches were warm. Compilation is excluded.
* **Local install:** five fresh directories per mode after one discarded
  trial, including process launch. Bender runs a source or compiled
  `bundle/install` driver. Bun, Deno and npm install a local `file:`
  dependency. The harness checks installed file contents. Managers can link
  or copy files and perform different manifest and lockfile work. This tiny
  package has no dependencies; registry downloads and large dependency
  graphs are outside this test.
* **SQLite:** seven processes, one in-memory transaction each, timing
  BEGIN through COMMIT for 10,000 executions of a prepared default-row
  insert. The harness verifies the row count. Bender calls system SQLite
  3.51.0 through FFI; Bun uses `bun:sqlite` 3.51.0; Deno and Node use
  `node:sqlite` 3.55.0. Binding overhead and engine versions differ.
  No disk durability, startup or table creation is timed.
* **CPU:** three fresh processes, timing only 100 million dependent
  updates of `x = (x * 16807) % 2147483647` from 1. The final value must
  be 1209575029. This measures one scalar loop including any in-loop JIT
  warmup. Other numeric, parallel and allocation-heavy workloads can differ.

### HTTP throughput

| Server | Median requests/s | Observed range |
|---|---:|---:|
| Bender source / VM, minimal TCP | 117,198 | 108,313–129,999 |
| Bender native AOT, minimal TCP | 122,943 | 108,990–124,277 |
| Bender AOT + WPO, minimal TCP | 112,805 | 107,163–118,277 |
| Node.js, minimal TCP | 115,261 | 111,342–128,417 |
| Bun.serve | 97,332 | 89,961–98,452 |
| Deno.serve | 92,706 | 75,655–102,583 |
| Node.js node:http | 91,683 | 84,717–94,838 |

The closest control is Node's minimal TCP responder. Both minimal handlers
recognize a fixed GET request and send a prebuilt response. They omit most
HTTP parsing, request bodies and pipelining. The three built-in HTTP servers
do more protocol work. These figures cannot establish a production HTTP
ranking or a maximum service capacity.

Each of three trials used a new server process, one second of warmup and
four timed seconds. A four-thread C client on the same machine drove 64
loopback HTTP/1.1 keep-alive connections, one outstanding request each,
without TLS. It checked status 200, content length and the five-byte body
`hello`. Closing sockets with requests outstanding caused Bender to log
connection resets at teardown. The client shares CPU with the server;
latency percentiles and client saturation were not measured.

The ranges overlap. Compiler diagnostics reported an unknown stream
parameter type for `handle` and required resumable VM polls for the
`defer` loop. The build emitted an executor for `defer` with lazy attachment,
zero native kernels and zero WPO scalar selections. A standalone binary
can still use VM fallback. Executor use was not instrumented.

### Earlier measurements

The preliminary local build `0aed9fc76` had the same compiler sources.
Its CLI test used inline evaluation instead of a file. Medians over 20
fresh processes after one warmup were Bender 8.14 ms (`-e nil`), Bun
11.13 ms (`-e 0`), Deno 17.59 ms (`eval 0`) and Node 50.77 ms (`-e 0`).
Only summary values were retained for those launches.

The first HTTP comparison gave median requests/s of 130,674 for Bender
source, 127,781 for Node TCP, 115,785 for Bun, 107,855 for Deno and
94,154 for Node HTTP. A separate three-mode comparison gave 133,184
for Bender source, 132,065 for AOT and 131,666 for AOT + WPO. These
short sessions illustrate run-to-run variation; the tables above use
only the December 29 run.

### Reproduce the runtime comparison

Use the [benchmark harness and sources](https://github.com/metacritical/Bender/tree/master/bench/runtime-m2)
with the compiler revision above. From the repository root on macOS ARM64
with Python 3.10+, Clang and the listed runtimes on PATH:

```sh
make -j6 NATIVE_EXECUTORS=1 all
cd bench/runtime-m2
python3 run.py
```

The harness overwrites `samples.json`. Save the
[published samples](https://github.com/metacritical/Bender/blob/master/bench/runtime-m2/samples.json)
before rerunning. It rotates runtime order, sets `BENDER_NO_PROFILE=1`
and builds each executable with `--release --no-pgo --no-incremental`
plus `--no-wpo` or `--wpo`. Source mode uses the default runtime,
including any automatic specialization. The SQLite fixture uses the macOS
system library. The HTTP client requires unused loopback ports 26500–26526.

## Historical baseline

The [raw Stage 1 samples](../bench/results/stage1-recursion-02bae21bb/results.json)
describe revision `02bae21bb`. They predate the [unified core environment](architecture.md).
Use them as a historical baseline. They do not measure the startup cost
or execution speed of the new core bindings.

## Workload diagnostics

These AI-authored controls leave the scored ports unchanged. Run each
command separately on an idle host with Python 3.10+, a C99 compiler,
and a native-executor build. The matrix check also requires OpenBLAS,
`pkg-config` and the pinned dSFMT 2.2.4 archive (downloaded by default
using `curl`). On Homebrew add `ARGS="--blas-prefix $(brew --prefix openblas)"`
to the matrix command if the library is outside the search path.

```sh
make test-workload-profiles
make -s bench-profile-lru ARGS="--repeat 6" > lru.json
make -s bench-profile-sieve ARGS="--sizes 100 500 1500 --blocks 5" > sieve.json
make -s bench-profile-matrix > matrix.json
```

* **LRU:** Replay identical keys to separate generation from cache
  operations. Compare hashed and dense indices, fresh and reused nodes,
  and Bender arrays and records. Check the ordered state trace first.
* **Coroutine sieve:** Compare fibers, explicit closure state and a flat
  loop with the same ordered modulo tests. Prebuilt chains move setup
  outside the kernel timer.
* **Matrix multiplication:** Record generation, allocation, dispatch
  and multiplication separately where observable. Neither call site
  converts its inputs. CBLAS dispatch and internal packing remain in
  the DGEMM time. Each backend also replays the other's inputs outside
  the timed region and compares every output element.

### Diagnostic results on Apple ARM64

AI-run at `ed25335e3`. These controlled runs use different timing windows
from the historical language panel. They cannot replace its scored rows.

* [LRU, six blocks](../bench/results/lru-ed25335e3.json): at capacity
  1,000 and 200,000 iterations, the median live cache loop took 87.05 ms
  in native Bender and 6.49 ms in C. The median paired Bender ratio was
  0.858 for replay versus live generation, 0.807 for dense versus hashed
  replay, 0.954 for node reuse versus fresh nodes and 1.196 for records
  versus arrays. Replay includes key loads; these effects overlap.
* [Sieve, five blocks](../bench/results/sieve-ed25335e3.json): all five
  Bender variants performed 1,152,910 modulo tests at 1,500 primes.
  The growing fiber chain took 159.88 ms versus 43.52 ms for closures
  and 2.24 ms for a flat loop. Prebuilt chains took 163.12 and 43.61 ms.
  Moving construction outside the timer left a large gap. The fiber
  path executed 1,154,410 resume/yield pairs. The comparison includes
  differences in stage representation and invocation.
* [Matrix, five samples](../bench/results/matrix-ed25335e3.json): at
  1,000 × 1,000, median Bender generation, allocation, dispatch and
  multiplication took 459.70, 1.22, 0.011 and 1,295.68 ms. C generation
  and DGEMM took 1.88 and 38.50 ms. C allocation was below timer
  resolution at the median. Bender ran instrumented VM wrappers with
  automatic CPU selection (cap eight); OpenBLAS used one thread.
  Inputs replayed bit-for-bit and all one million cells matched within
  tolerance in each direction. This measures those configurations,
  including different RNGs and kernels. It cannot explain the historical
  2.19× ratio by itself.

## Spec and vector layouts

The AI-authored controls isolate three questions: can a contract select a
guarded native loop, does an explicit typed allocation help a whole
application, and can signed-vector reads stay in integer registers through
later operations? Canonical Game sources and scores stay unchanged.

Run from a clean, disposable macOS ARM64 checkout with Apple Clang, Make
and Python 3.10+. The driver runs `make clean`, rebuilds Stage 1 with native
executors, verifies the revision printed by `build/bender -v` and uses new
output and cache directories. Each Make invocation finishes before the next.
Use a new destination outside the checkout:

```sh
python3 -B test/wpo-spec-clean.py --measure --out ../spec-measurement
python3 -B bench/wpo_spec_report.py ../spec-measurement ../spec-measurement.csv
```

Omit `--measure` for correctness only. The driver invokes
`make test-wpo-spec` or `make bench-wpo-spec`, `make test-wpo-s32-flow`
and `make bench-wpo-spec-layout`. The probe builds exercise live native
execution, range refusals, fallback, aliases and failed stores. Separate
timed builds exclude instrumentation, JIT and training. Each timed launch
includes process startup, and its output must match the oracle.

**Clean build `1.0.0-11436494b` · macOS ARM64 · Apple Clang 21.**
Whole-process medians in milliseconds, 12 balanced blocks. The ordinary
arm keeps the original Game source. The typed variants change allocations
and declarations only. Spec off/on compile the same typed source with the
same contracts; the switch controls whether the compiler consults them.

| Workload | Ordinary WPO | Typed, hinted | Typed, inferred | Spec off | Spec on | C |
|---|---:|---:|---:|---:|---:|---:|
| Fannkuch 10 | 590.25 | 908.47 | 907.79 | 906.35 | 909.26 | 164.07 |
| N-body 5,000,000 | 688.43 | 768.78 | 768.42 | 770.53 | 773.68 | 234.30 |

Ordinary arrays beat the inferred typed layout in all 12 blocks on each
workload. Hinted and inferred typed builds generated identical executor C.
The Spec pass proposed six Fannkuch and 18 N-body parameter kinds; Spec
off/on also emitted identical executor C. The workloads already supplied
the relevant kind information through their constructors.

Two independent paired controls used the same clean compiler:

| Change | Input | Off (ms) | On (ms) | On faster |
|---|---|---:|---:|---:|
| `BENDER_WPO_SPEC` | 10,000,000 updates, vector kind opaque to ordinary inference | 405.97 | 51.59 | 8/8 |
| `BENDER_WPO_S32_FLOW` | Typed, inferred Fannkuch 10 | 902.14 | 508.32 | 10/10 |

The first control combines a vector-kind and index-range candidate. The
probe counted one specialized entry and four range refusals followed by
four generic entries. The second uses no declarations. It propagates
checked signed loads as integer operands; generated store-check sites fell
from 17 to four. These are static sites, not counts of executed checks.
The signed optimization remains opt-in. This run establishes no speedup
for ordinary arrays or for floating-point vector code.

[Download individual measurements in milliseconds](../bench/results/wpo-spec-11436494b.csv).

## Guarded vector reads and table updates

**Clean Stage 1 build `1.0.0-18a9db162` · macOS ARM64 · Apple Clang 21.**
The AI-run comparison used eight balanced blocks, one untimed warm-up per
arm, and fresh processes with JIT, training and profiling disabled.
The table gives medians in milliseconds, including startup. Each launch
had to match the tracked output. These experiments leave the Game ports
and the benchmark scores unchanged.

| Workload | Ordinary WPO | Experiment off | Experiment on | C | On faster than off |
|---|---:|---:|---:|---:|---:|
| Fannkuch 10 | 625.52 | 966.37 | 543.67 | 174.81 | 8/8 |
| N-body 5,000,000 | 726.26 | 823.22 | 728.89 | 248.77 | 8/8 |
| K-nucleotide, FASTA 400,000 | 1,710.95 | 1,710.95 | 1,602.07 | 208.88 | 8/8 |

For the first two rows, off and on use the same unhinted typed variant.
`BENDER_WPO_S32_FLOW=1` kept signed Fannkuch reads available as integers.
It beat ordinary arrays in eight blocks. `BENDER_WPO_F64_FLOW=1` allowed
direct double reads from guarded vectors. It beat ordinary arrays in just
one block. Neither variant used Spec declarations.

K-nucleotide used the original program throughout. Off is ordinary WPO;
the separate native build without WPO took 1,695.16 ms. With
`BENDER_WPO_TABLE_REUSE=1`, an eligible update reuses the string-key bucket
found by the preceding lookup. The program still creates the substring.
The C port packs keys into integers, so the comparison includes a layout
difference.

Separate check-size probes counted one speculative loop entry in
`fannkuch-core`, 2,000 in `advance`, and 21,991 committed table updates
using a previous lookup. Loop entries do not count individual loads. The
instrumented and timed on builds had identical generated executor C for
each workload. The linked GC check forces a pending collection at the
store; the VM performs that store and collects before the next instruction.
These results supersede the first run at `962085cb6`, which lacked that
checkpoint on the reuse path.

[Download all 96 measurements in launch order](../bench/results/wpo-storage-18a9db162.csv).
Reproduce on macOS ARM64 with Clang, Python 3 and a clean checkout. Use a
fresh directory outside the checkout. The driver runs `make clean`, checks
the compiler revision, exercises fallback, and checks build hashes again
after timing. Omit `--measure` for correctness checks only.

```sh
python3 -B test/wpo-spec-clean.py --storage --measure --out ../storage-run
python3 -B bench/wpo_spec_report.py --storage ../storage-run ../storage.csv
```

### K-nucleotide allocation and table work

At `0cabc6236` an AI-authored diagnostic build counted the work of the
unchanged program, including input parsing, on macOS ARM64. Both arms
matched the expected output at FASTA 1,000 and 400,000. The large input
produced these counts:

| Work at FASTA 400,000 | Ordinary WPO | WPO + table reuse |
|---|---:|---:|
| `string/slice` calls | 13,999,964 | 13,999,964 |
| Slice payload bytes | 91,999,586 | 91,999,586 |
| Slice allocation requests, bytes | 441,998,686 | 441,998,686 |
| String-key table lookups | 28,528,417 | 14,810,901 |
| String-key buckets inspected in tables and structs | 36,744,669 | 19,196,949 |
| String keys reinserted during rehash | 528,392 | 528,392 |
| Stores reusing the preceding lookup | 0 | 13,717,516 |
| Outermost GC pauses | 74 | 74 |
| Time in those pauses, ms | 120.292 | 115.193 |

Every slice used the native leaf path. Each reused store saved one
successful table lookup. Slice requests include the string header and
terminator, before allocator rounding; the total cannot tell us how
many objects survived or how much memory was live at once. GC times
are single observations from instrumented processes. The elapsed
comparison above used separate binaries at an earlier revision.

At `66f103330` a second AI-authored probe tracked individual slice
addresses through collection and reuse. Both builds had the same
reclamation history at FASTA 400,000: 36 fiber minors, 20 other minors
and 18 majors. Only 282,445 slices became stored keys. All 13,717,516
updates supplied a distinct but equal query string, and **none replaced
the stored key**.

| Slice accounting | Objects | Requested bytes |
|---|---:|---:|
| Reclaimed before teardown | 13,418,540 | 416,997,454 |
| Unreclaimed after the last major | 139,883 | 6,014,969 |
| Unreclaimed before teardown | 581,424 | 25,001,232 |
| High-water mark | 1,237,869 | 52,399,515 |

Another 441,541 slices were created after the last major. The probe
counts unreclaimed objects, including unreachable objects awaiting
collection. The high-water mark covers slice requests alone. It excludes
allocator rounding, other objects and the probe's own memory. This run
does not measure elapsed performance.

To reproduce, use macOS ARM64 with Clang and Python 3. The target
instruments a separate copy of the generated runtime. It checks slice
counts and payload bytes against the input, and reconciles the changes
in total lookups and hits with the number of reused stores.

```sh
make clean
make NATIVE_EXECUTORS=1 all
build/bender -v
make NATIVE_EXECUTORS=1 test-wpo-key-work ARGS="--out ../key-work-run"
```

## Guarded updates on existing string keys

**K-nucleotide · `ca84c0633` · macOS ARM64 · whole-process medians in ms.**
The AI-run panel rotated all four builds through eight blocks per input.
Every launch matched the canonical output. The one-minute load average
ranged from 6.95 to 11.56. This experiment is separate from the suite score.

| FASTA size | Ordinary WPO | Lookup reuse | Reuse + guarded update | C | Wins vs reuse |
|---:|---:|---:|---:|---:|---:|
| 1,000 | 15.697 | 15.212 | 14.447 | 3.919 | 6/8 |
| 400,000 | 1,846.146 | 1,800.876 | 1,248.634 | 215.256 | 8/8 |

At 400,000 the new path reduced the median by **30.67%** versus reuse
and **32.37%** versus ordinary WPO. It won all eight pairs against both.
It still took **5.80 times C time**. Both Bender controls were slower
than their earlier measurements at `18a9db162`; only compare arms
within the same run.

`BENDER_WPO_TABLE_HIT=1` lets the caller update a plain table on an
existing string-key hit after checking the live callee, available stack,
poll budget, collection state and numeric operands. The existing key stays
in its bucket. The query key and the new value still pass through their
write barriers. The original call handles misses, prototypes, weak tables
and overloaded arithmetic. Slice allocation and its checkpoints remain.
The measured candidate also used `BENDER_WPO_TABLE_REUSE=1`.

An untimed probe recompiled the timed launcher and native C with one
counter define. It counted 21,991 updates at 1,000 and **13,717,516**
at 400,000 (9,717,537 and 3,999,979 at the two sites). Forced deoptimization
at 1,000 counted zero. In the linked ARM64 images, `count-kmers` grew
from 1,435 to 1,516 instructions and `count-specific` from 1,598 to
1,679. Each gained seven direct calls, including the entry guard, lookup
and store. These are static counts. The separate `update-count` fallback
stayed at 392 instructions in both reuse builds.

The repeat at `fad5b6233` used the same protocol. Load ranged from
4.41 to 5.92. Guarded updates again committed 13,717,516 times on the
large input in a separate probe. They reduced median time by 31.74%
against ordinary WPO and 30.73% against reuse, winning all eight pairs
against both. The large input still took 5.92 times C time.

| FASTA size | Ordinary WPO | Lookup reuse | Reuse + guarded update | C | Wins vs reuse |
|---:|---:|---:|---:|---:|---:|
| 1,000 | 14.724 | 14.717 | 14.119 | 3.910 | 6/8 |
| 400,000 | 1,831.272 | 1,804.572 | 1,250.070 | 211.164 | 8/8 |

[First 64 launches](../bench/results/wpo-table-hit-ca84c0633.csv) ·
[Repeat 64 launches](../bench/results/wpo-table-hit-fad5b6233.csv)

To reproduce on macOS ARM64 with Clang and Python 3.10+, use a clean
checkout and fresh output paths:

```sh
make clean
make CC=clang NATIVE_EXECUTORS=1 all
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 bench-wpo-table-hit ARGS="--out ../table-run"
make CC=clang NATIVE_EXECUTORS=1 test-wpo-table-direct
make test-wpo-table-report
python3 -B bench/wpo_table_report.py --verify ../table-run --csv ../table-run.csv
```

## Captured machine frames

**Mandelbrot · macOS ARM64 · whole-process medians in ms.** Two AI-run
comparisons used the original Game sources, strict floating point and ten
rotating and reversed blocks per input. Both sizes matched the independent
PBM oracle. Size 200 also matched the tracked fixture. These are diagnostic
sizes; the full performance input is 16,000. Neither run changes Game scores.

| Revision | Size | Ordinary WPO | Boxed control | Portable frame | ARM64 frame | C |
|---|---:|---:|---:|---:|---:|---:|
| `75b671174` | 200 | 12.914 | 14.476 | 15.719 | 20.131 | 6.293 |
| `75b671174` | 1,600 | 247.869 | 334.257 | 402.470 | 698.813 | 170.589 |
| `fad5b6233` | 200 | 14.323 | 16.073 | 16.765 | 21.085 | 7.339 |
| `fad5b6233` | 1,600 | 255.496 | 336.731 | 409.720 | 710.174 | 173.027 |

Ordinary WPO keeps the inline helper. The next three columns all use
`BENDER_NATIVE_S1A=0` at runtime so calls reach the executor. The boxed
control enables machine planning and recovery but leaves closure
specialization off. With `BENDER_WPO_MACHINE_CAPTURES=1`, the frame
checks the current captured bound before entering the scalar loop.
The ARM64 variant also sets `BENDER_WPO_AOT_MACHINE_ARM64=1`.

At 1,600, the portable frame lost all ten pairs against its boxed control
in both runs. The ARM64 frame lost all ten against the portable frame
at both sizes in both runs. At 200 the portable frame won just three
pairs against the control in each run. One-minute load ranged from
4.92 to 5.36 in the first panel and 6.16 to 6.56 in the repeat.

Separate probes recorded 40,000 and 2,560,000 `mandel-iter` machine
entries respectively for **each** captured variant. Forced deoptimization
and restoring the inline helper each produced zero machine hits. The
linked ARM64 leaf had a 64-byte stack frame. Its loop reloads spilled
values, materializes Boolean tags and checks successive arithmetic
results for NaN. The measurements do not isolate the cost of each.
Keep the existing helper priority and both frame variants opt-in.

[First 100 launches](../bench/results/wpo-machine-captures-75b671174.csv) ·
[Repeat 100 launches](../bench/results/wpo-machine-captures-fad5b6233.csv)

Reproduce on macOS ARM64 with Clang, an ARM64-capable `objdump` and
Python 3.10+ using a fresh directory:

```sh
make clean
make CC=clang NATIVE_EXECUTORS=1 all
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-wpo-aot-machine
make CC=clang NATIVE_EXECUTORS=1 bench-wpo-machine-captures ARGS="--out ../frames"
make test-wpo-machine-capture-report
python3 -B bench/wpo_machine_capture_report.py --verify ../frames --csv ../frames.csv
```

## One policy across nine Game inputs

**AI-run diagnostic at `8062a53f6`, macOS ARM64, Apple Clang 21.**
One experimental build policy reduced the geometric mean of elapsed
time by **8.44%** against ordinary WPO. Fannkuch and K-nucleotide
accounted for most of the improvement. Spectral norm regressed 9.21%.
Keep the switches opt-in. The canonical scores are unchanged.

Whole-process medians in milliseconds. Wins count blocks where the
experiment finished faster than ordinary WPO. The final column comes
from the earlier same-host Spinel run and has no paired wins here.

| Application | Native | WPO | Experiment | C | Wins | Spinel (historical) |
|---|---:|---:|---:|---:|---:|---:|
| FASTA 700,000 | 957.152 | 798.900 | 791.785 | 84.700 | 6/8 | 191.703 |
| Binary trees 16 | 775.640 | 775.384 | 775.488 | 244.680 | 4/8 | 294.516 |
| Mandelbrot 1,600 | 253.309 | 254.305 | 254.634 | 173.365 | 5/8 | 186.823 |
| Reverse complement | 143.559 | 143.437 | 145.109 | 146.901 | 2/8 | 40.658 |
| K-nucleotide | 1,835.775 | 1,837.130 | 1,253.676 | 217.546 | 8/8 | 536.597 |
| Regex redux | 1,139.857 | 1,152.596 | 1,145.543 | 1,409.370 | 6/8 | 893.283 |
| N-body 5,000,000 | 832.432 | 753.027 | 737.772 | 248.097 | 7/8 | 563.480 |
| Spectral norm 5,500 | 1,370.370 | 1,380.189 | 1,507.280 | 1,178.477 | 0/8 | 1,326.834 |
| Fannkuch 10 | 633.426 | 630.754 | 391.669 | 173.967 | 8/8 | 237.203 |

Native, WPO and experimental elapsed times were **2.574×, 2.500×
and 2.289×** C respectively, using the geometric mean of the nine
ratios. The corresponding sums of medians were 7,941.520, 7,725.722
and 7,002.956 ms; C summed to 3,877.104 ms. Against the archived Spinel
medians the three ratios were 2.182×, 2.119× and 1.940×. The earlier
WPO/Spinel ratio was 2.062× at `cfd899cfe`. Inputs and expected output
hashes match, but the build commands differ and 49 of 54 earlier blocks
carried load warnings. Even C changed substantially on FASTA. Treat
those cross-run ratios as context only.

Reverse complement, K-nucleotide and regex redux read the same verified
FASTA 400,000 input. Each arm had one discarded launch and eight timed
launches per input, twice in each position. All outputs matched. One-minute
load ranged from 2.65 to 4.18. C used `-O2 -fno-fast-math -ffp-contract=off`.
Native used `--no-wpo`, and both WPO arms used `--production`. All three
disabled JIT, PGO and incremental builds.

The experiment enabled `GLOBAL_ARRAYS`, `UNBOXED_LENGTH_I32`,
`I32_FULL_WRITE`, `I32_EXACT`, `I32_ENTRY`, `TABLE_REUSE`, `TABLE_HIT`
and `RANGE_DECODE` under `BENDER_WPO_` for every program. Generated C
contained one signed entry in Fannkuch and two guarded table updates in
K-nucleotide. In spectral norm the only differences in executor C were
the decoder helper and ten changed range checks. These counts describe
emitted sites; the timing process did not collect execution counters.

[All 288 timed launches](../bench/results/wpo-game-8062a53f6.csv).
Reproduce with Python 3.10+, macOS ARM64 and Clang. Use fresh paths:

```sh
make clean
make CC=clang NATIVE_EXECUTORS=1 all
build/bender -v
make test-wpo-game-progress
make CC=clang NATIVE_EXECUTORS=1 bench-wpo-game-progress ARGS="--out ../game-run --csv ../game-run.csv"
python3 -B bench/wpo_game_progress.py --verify ../game-run --csv ../game-replay.csv
```

## ARM64 argument registers

At `8062a53f6` the AI-run Mandelbrot experiment reused spare volatile
floating-point argument registers in call-free leaves. At size 1,600
this saved **107.664 ms** against the original physical frame. Both
sizes won 10/10 pairs. Shorter instruction sequences and combined NaN
checks saved another 29.372 ms at 1,600. Even this version took 2.29
times ordinary WPO time. Keep the inline helper first.

| Size | Ordinary WPO | ARM64 frame | + registers | + fast paths and NaN chains | C |
|---|---:|---:|---:|---:|---:|
| 200 | 13.510 | 20.312 | 18.941 | 18.345 | 6.477 |
| 1,600 | 252.321 | 714.070 | 606.406 | 577.033 | 172.805 |

These are whole-process medians in ms, using ten rotating and reversed
blocks and the PBM checks above. The final frame variant won 7/10 and
8/10 pairs against registers alone. One-minute load ranged from 3.43
to 3.95. All three frame variants disabled the ordinary inline helper.
Separate probes recorded 40,000 and 2,560,000 hits per variant, with
zero hits under forced deoptimization or with the helper restored.

| Physical leaf | Frame bytes | SP loads | SP stores | Arithmetic guards |
|---|---:|---:|---:|---:|
| Original | 64 | 10 | 11 | 11 |
| `BENDER_WPO_ARM64_ARG_REGS=1` | 16 | 2 | 2 | 11 |
| Also `BENDER_WPO_MACHINE_ARM64_FAST=1` and `BENDER_WPO_MACHINE_NAN_CHAIN=1` | 16 | 2 | 2 | 2 |

These are static counts in the physical leaf. The [100 timed launches](../bench/results/wpo-registers-8062a53f6.csv)
are separate from the nine-program panel. Reproduce using the captured
machine frame prerequisites above and a fresh directory:

```sh
make clean
make CC=clang NATIVE_EXECUTORS=1 all
build/bender -v
make test-wpo-machine-capture-report
make CC=clang NATIVE_EXECUTORS=1 bench-wpo-machine-captures ARGS="--arm64-registers --out ../register-run"
python3 -B bench/wpo_machine_capture_report.py --arm64-registers --verify ../register-run --csv ../register-run.csv
```

## Guarded return predictions

At `66680aa1b` an AI-authored fixture returned three different layouts
through a tail wrapper. Its Spec predicted a double vector. The same
consumer updated the result two million times. These are whole-process
medians in milliseconds on macOS ARM64, including startup, with eight
alternating pairs per layout. All three layouts produced the VM result.

| Actual return | Spec off | Spec on | On faster |
|---|---:|---:|---:|
| Double vector | 93.58 | 19.26 | 8/8 |
| Float vector | 105.05 | 108.56 | 1/8 |
| Ordinary array | 11.06 | 21.83 | 0/8 |

At 200,000 updates the double-vector probe recorded one loop exit and
zero refusals. Each mismatch recorded 200,001 refusals and zero exits.
The guard preserved correctness, but displaced a faster ordinary array
loop. The timed builds and corresponding probes used identical generated
executor C. These fixtures do not contribute to the Game scores.

The independent `BENDER_WPO_AOT_FORWARD=1` experiment also lost time.
Its linked probe forwarded 400,000 tail calls without a miss in each
run. The original version (`1baee4a09`) took 32.19 ms off and 63.30 ms
on. With cached descriptor checks (`8560464c4`) it took 33.23 and
58.25 ms. The repeat at `66680aa1b` took 32.51 and 57.98 ms. Forwarding
lost all ten alternating pairs in each run and remains off by default.

At `ce360f5d2` the AI-authored cache reused a negative child lookup
after checking the registry generation under lock. It again forwarded
400,000 calls with zero misses. Medians were 32.54 ms off and 56.72 ms
on. The single win in ten pairs came when the off build took 117.83 ms;
the other nine off launches all finished in under 37 ms.
[Download these 20 launches](../bench/results/wpo-forward-ce360f5d2.csv).

[Download the 68 launches at 66680aa1b](../bench/results/wpo-results-66680aa1b.csv).
Reproduce with Apple Clang and Python 3 from a clean checkout:

```sh
python3 -B test/wpo-spec-clean.py --results --measure --out ../spec-results
python3 -B bench/wpo_spec_report.py --results ../spec-results ../spec-results.csv
python3 -B bench/wpo_spec_report.py --forward ../spec-results ../forward.csv
```

## Named argument and result predictions

The AI-run comparison at `e96d7a343` kept literal Spec inference enabled
in both builds and varied `BENDER_WPO_SPEC_NAMES`. Each row shows the
whole-process median over eight alternating pairs on macOS ARM64. The
fixture performs two million updates. The VM supplied the expected
output. The instrumented probe ran the same generated executor C as
the timed build with names enabled.

| Input | Names off (ms) | Names on (ms) | On faster |
|---|---:|---:|---:|
| Double vector argument | 129.89 | 21.12 | 8/8 |
| Double vector, outside predicted index range | 99.39 | 21.75 | 8/8 |
| Ordinary array argument | 20.69 | 27.97 | 0/8 |
| Double vector return | 92.14 | 28.29 | 8/8 |
| Ordinary array return | 18.47 | 55.00 | 1/8 |

The out-of-range index was valid for the actual vector. One failed
range check selected the generic loop, which completed the updates.
Each ordinary array triggered 2,000,001 receiver refusals and zero
completed typed loops. Repeated failed predictions can cost more than
running without them. Named predictions remain opt-in.
[Download all 80 launches](../bench/results/wpo-names-e96d7a343.csv).
Reproduce from that revision with Apple Clang and Python 3:

```sh
python3 -B test/wpo-spec-clean.py --names --measure --out ../names-run
python3 -B bench/wpo_spec_report.py --names ../names-run ../names.csv
```

## Layout selection with named predictions

At `bfd95e9c4` the AI-run follow-up kept named predictions on and
varied `BENDER_WPO_VECTOR_VARIANTS`. These are whole-process medians
over eight alternating pairs per input on macOS ARM64. Compare the two
columns within this run: the fixture now uses nested argument groups.

| Input | Single layout (ms) | Multiple layouts (ms) | Multiple faster |
|---|---:|---:|---:|
| Double vector argument | 18.81 | 18.64 | 3/8 |
| Double vector, outside predicted index range | 20.75 | 20.80 | 5/8 |
| Ordinary array argument | 25.67 | 10.39 | 8/8 |
| Double vector return | 17.96 | 18.26 | 2/8 |
| Ordinary array return | 21.79 | 11.15 | 8/8 |

For each ordinary array, a single predicted layout led to 2,000,001
refusals. Entry dispatch selected the ordinary-array loop once and
completed all two million updates. Each probe recorded exactly one
completed loop and zero activity in the other two bodies. The matching
double-vector cases showed no consistent gain. Both options remain off
by default. [Download all 80 launches](../bench/results/wpo-name-layouts-bfd95e9c4.csv).
Reproduce at that revision with Apple Clang and Python 3:

```sh
python3 -B test/wpo-spec-clean.py --name-layouts --measure --out ../named-layouts
python3 -B bench/wpo_spec_report.py --name-layouts ../named-layouts ../named-layouts.csv
```

## Alternate receiver layouts

At `5a838bc32`, an AI-authored follow-up kept the double-vector Spec
enabled in both builds. `BENDER_WPO_VECTOR_VARIANTS=1` let the caller
choose a separately checked loop for the actual return layout. The
compiler made that choice before any loop writes. These are macOS ARM64
whole-process medians for two million updates, with eight alternating
pairs per layout.

| Actual return | Single layout (ms) | Multiple layouts (ms) | Multiple faster |
|---|---:|---:|---:|
| Double vector | 17.52 | 17.30 | 3/8 |
| Float vector | 105.69 | 22.41 | 8/8 |
| Ordinary array | 21.90 | 11.01 | 8/8 |

The two mismatches improved consistently. The double-vector result
shows no consistent gain. At 200,000 updates each selected loop recorded
one exit and zero refusals. Interrupted runs checked the writes and
remaining VM state. The experiment covers one invariant receiver in
short, call-free loops and remains off by default.

[Download all 48 launches](../bench/results/wpo-variants-5a838bc32.csv).
Reproduce with Apple Clang and Python 3 from a clean checkout:

```sh
python3 -B test/wpo-spec-clean.py --variants --measure --out ../variant-run
python3 -B bench/wpo_spec_report.py --variants ../variant-run ../variants.csv
```

## VM and native feedback on held-out inputs

This AI-run macOS ARM64 comparison at `28ca40431` used six balanced
launch orders per input. Times are whole-process medians in milliseconds.
The VM columns use a `--dev` image; the native columns use `--production`
with static or trained WPO. All modes checked the same output.
The seven application sizes below are separate from the canonical Game
scores. The last three rows measure two million updates in a controlled
loop, trained with a double vector.

| Input | VM | VM + JIT | VM + JIT + PGO | Native WPO | Native WPO + PGO | Native WPO + PGO + JIT |
|---|---:|---:|---:|---:|---:|---:|
| Mandelbrot 1,000 | 1246.00 | 278.04 | 279.22 | 105.52 | 104.57 | — |
| Spectral norm 800 | 1747.86 | 66.92 | 65.94 | 38.49 | — | — |
| N-body 300,000 | 806.05 | — | — | 54.56 | 54.04 | — |
| Fannkuch 9 | 410.05 | — | — | 67.64 | 67.54 | — |
| FASTA 100,000 | 207.96 | — | — | 122.63 | 121.93 | — |
| Binary trees 13 | 143.84 | — | — | 79.14 | 79.19 | — |
| K-nucleotide 400,000 | 1985.20 | — | — | 1751.43 | 1808.96 | — |
| Double vector | 49.30 | 10.87 | 10.28 | 17.74 | — | — |
| Float vector | 55.78 | 11.80 | 12.23 | 106.60 | 106.12 | — |
| Ordinary array | 47.67 | 10.59 | 10.81 | 21.70 | 20.96 | — |

The JIT beat the VM in every paired run on the two applications where it
executed. Static native WPO won all 12 pairs against the JIT on those
applications. On the three update loops the JIT won all 18 pairs against
static native WPO. Earlier JIT warmup yielded mixed results, even with
1,000,000 seeded entries on Mandelbrot and 224,000 on spectral norm.
Trained WPO lost four of six K-nucleotide pairs to static WPO.

A dash marks insufficient execution evidence. The probes recorded zero
JIT entries alongside native execution in every row. The two missing
native PGO cells also lacked an executed profile-guided branch. The
[360 launches](../bench/results/wpo-modes-28ca40431.csv) retain all
132 diagnostic timings and their exclusion reasons. Only qualified
modes contribute to the table and paired wins.

The separate [mixed control](../bench/results/wpo-mixed-28ca40431.csv)
executes runtime-assembled functions from a compiled driver. The joint
probe counted 2,015,625 JIT entries, 2,000,001 executions of hinted
branches and 18 explicitly marked native retirements. All six modes
qualified. In column order the medians were **157.02, 89.52, 91.47,
185.59, 186.47 and 114.93 ms**. Adding JIT to trained WPO won 6/6 pairs.
VM + JIT was faster still. This synthetic result establishes that both
tiers can execute in one process; it supplies no application score.

Build and training costs are separate. For example, the Mandelbrot VM
image took 602 ms to build and 459 ms to train. Static WPO took 858 ms
to build. The native PGO sequence took 946 ms for the initial build,
492 ms for training and 938 ms for the rebuild. These are individual
measurements. See the [method and execution checks](jit.md#reusing-jit-warmup-observations).
Reproduce on Apple Silicon with Apple Clang and Python 3:

```sh
make clean
make -j6 DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 all
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 bench-wpo-jit-modes ARGS="--out ../jit-modes"
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 bench-wpo-jit-modes ARGS="--only mixed --out ../jit-mixed"
python3 -B bench/wpo_jit_report.py ../jit-modes/results.json ../jit-modes.csv
python3 -B bench/wpo_jit_report.py ../jit-mixed/results.json ../jit-mixed.csv
```

## Filtering unsupported JIT loops

The AI-run follow-up at `745abeba4` rejected impossible loop shapes
before hashing the bytecode. In 12 balanced blocks, size-9 Fannkuch took
414.69 ms in the VM and 440.73 ms with JIT enabled. That 26.04 ms gap
was smaller than the previous 54.09 ms gap. The runs used different
revisions, so this is an observation across runs. Both JIT probes still
recorded zero entries for Fannkuch. Static and trained WPO took 68.51
and 67.56 ms respectively; trained WPO won 10/12 pairs.

| Held-out workload | VM (ms) | VM + JIT (ms) | VM + JIT + PGO (ms) | Static WPO (ms) |
|---|---:|---:|---:|---:|
| Mandelbrot 1000 | 1237.19 | 280.67 | 281.63 | 105.84 |
| Spectral norm 800 | 1795.11 | 67.30 | 66.99 | 39.36 |

VM + JIT beat the VM in all 24 pairs and lost all 24 to static WPO.
Seeding won 6/12 and 7/12 against unseeded JIT. None of the three
applications ran JIT code alongside native feedback.
[Download all 216 launches](../bench/results/wpo-admission-745abeba4.csv),
including the 72 diagnostic timings. Use the clean build above with
`ARGS="--only fannkuch --only mandelbrot --only spectralnorm --blocks 12 --out ../jit-admission"`.

## Counted array copies in the JIT

The AI-run macOS ARM64 comparison at `b7c337200` used 12 balanced
blocks per input. Times include process startup and JIT compilation.
All modes used the same held-out inputs. The additional copy path is
opt-in. A dash means that a probe did not confirm execution of every
requested feature.

| Input | VM (ms) | VM + JIT (ms) | VM + JIT + PGO (ms) | Static WPO (ms) | Trained WPO (ms) | Trained WPO + JIT (ms) |
|---|---:|---:|---:|---:|---:|---:|
| Fannkuch 9 | 410.06 | 383.34 | 382.71 | 68.08 | 67.22 | — |
| Mandelbrot 1000 | 1229.43 | 279.36 | 280.32 | 104.28 | 104.79 | — |
| Spectral norm 800 | 1735.93 | 66.09 | 66.30 | 38.84 | — | — |

On Fannkuch the JIT completed 2,902,785 copies in 362,849 entries.
With profile seeding it completed 2,903,040 copies in 362,880 seeded
entries. Seeding won 9/12 pairs there and 6/12 on each other input.
Mandelbrot and spectral norm used other JIT paths and recorded zero
copies. VM + JIT beat the VM in all 36 pairs and lost all 36 to static
WPO. Spectral norm executed no profile-hinted native branch. None of
the combined native runs entered JIT code.

In a separate Fannkuch control on the same build with copies disabled,
the VM took 405.43 ms. Enabling JIT took 418.10 ms with zero entries.
That diagnostic time is excluded from scoring. Download the
[72 control launches](../bench/results/wpo-copy-control-b7c337200.csv)
and [216 experimental launches](../bench/results/wpo-copy-b7c337200.csv).
Reproduce on Apple Silicon with Apple Clang and Python 3:

```sh
make qualify-stage1-clean ARGS="--jit --out ../copy-qualification"
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 bench-wpo-jit-modes ARGS="--only fannkuch --blocks 12 --out ../copy-control"
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 bench-wpo-jit-modes ARGS="--array-copy --only fannkuch --only mandelbrot --only spectralnorm --blocks 12 --out ../copy-enabled"
python3 -B bench/wpo_jit_report.py ../copy-control/results.json ../copy-control.csv
python3 -B bench/wpo_jit_report.py ../copy-enabled/results.json ../copy-enabled.csv
```

## Using the JIT inside a native executor

On Apple Silicon at `671ac47ce`, the AI-run comparison tested the
same three held-out inputs in 12 balanced blocks. Each time includes
process startup. The native executor could ask the JIT to copy an array
before trying its usual loop. A dash marks a mode without evidence of
every requested feature executing.

| Input | VM (ms) | VM + JIT (ms) | VM + JIT + PGO (ms) | Static WPO (ms) | Trained WPO (ms) | Trained WPO + JIT (ms) |
|---|---:|---:|---:|---:|---:|---:|
| Fannkuch 9 | 400.675 | 365.693 | 373.998 | 64.975 | 65.195 | 85.469 |
| Mandelbrot 1000 | 1240.548 | 282.674 | 282.049 | 105.120 | 104.083 | — |
| Spectral norm 800 | 1772.325 | 66.393 | 66.374 | 39.112 | — | — |

Fannkuch exercised both tiers. The joint probe recorded **362,880**
JIT entries, 3,265,920 completed copies, 725,761 trained branch hits
and 1,814,428 retired bytecodes. The combined configuration took
**31.1% longer** than trained WPO and lost 11 of 12 blocks. This
comparison includes the cost of enabling JIT. The linked path stays
off by default. The other two native applications recorded no JIT
entries. Spectral norm also lacked an executed trained branch.

The separate [control run](../bench/results/wpo-linked-control-671ac47ce.csv)
enabled VM copies but omitted the linked handoff. Its combined modes
had zero JIT entries. The control and [linked run](../bench/results/wpo-linked-671ac47ce.csv)
each retain all 216 launches, including 48 and 36 unscored timings
respectively. The two runs were collected sequentially. Compare modes
within each run.

At `f1683f344`, a second AI-run comparison isolated the handoff in
one trained executable. It kept the JIT enabled, reused the same profile
and alternated `BENDER_JIT_LINKED_COPY=0` and `1`. Fannkuch 9 took
**69.253 ms disabled and 88.573 ms enabled**, a 27.9% regression.
Enabling the handoff lost all 12 pairs. The enabled probe again recorded
362,880 linked entries and 3,265,920 copies. Both probes recorded
725,761 trained branch hits. Mandelbrot and spectral norm had no
linked sites, so their pairs remain unscored.
[Download 72 paired launches](../bench/results/wpo-pairs-f1683f344.csv)
and [216 six-mode launches](../bench/results/wpo-linked-f1683f344.csv).

To reproduce with Apple Clang and Python 3 on Apple Silicon:

```sh
make qualify-stage1-clean ARGS="--jit --out ../linked-qualification"
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-wpo-jit-modes ARGS="--array-copy --only fannkuch --only mandelbrot --only spectralnorm --blocks 12 --out ../linked-control"
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-wpo-jit-modes ARGS="--array-copy --linked-copy --only fannkuch --only mandelbrot --only spectralnorm --blocks 12 --out ../linked-run"
python3 -B bench/wpo_jit_report.py ../linked-control/results.json ../linked-control.csv
python3 -B bench/wpo_jit_report.py ../linked-run/results.json ../linked-run.csv
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-wpo-jit-modes ARGS="--array-copy --linked-copy --linked-pairs --only fannkuch --only mandelbrot --only spectralnorm --blocks 12 --out ../linked-pairs"
python3 -B bench/wpo_linked_copy_pairs.py ../linked-pairs/results.json ../linked-pairs.csv
```

## Signed vector induction

At `41dc33f94`, the AI-run Apple Silicon Fannkuch control counted
70,567 completed indexed accesses at size 7 after checking live signed
integer endpoints. The generated executor source matched between the
probe and timing builds. At size 10, the whole-process medians across
eight blocks were **621.65 ms** for ordinary arrays, **540.61 ms** for
inferred S32 vectors, **546.86 ms** with induction enabled, and
**175.01 ms** for C. The two vector arms both used signed read propagation.
Adding induction won only 2/8 pairs. This experiment covers the copy
and initialization loops. The inner reversal has a separate switch.

[Download all 32 launches](../bench/results/wpo-induction-41dc33f94.csv).
Reproduce with Apple Clang and Python 3 from a clean macOS ARM64 checkout:

```sh
python3 -B test/wpo-spec-clean.py --induction --measure --out ../induction-run
python3 -B bench/wpo_spec_report.py --induction ../induction-run ../induction.csv
```

The AI-run nested-loop follow-up at `02924f508` kept signed read
propagation and outer induction enabled in both vector builds. At size 7
the probe counted 142,440 completed accesses in the inner reversal.
At size 10 checking both endpoints once per inner invocation slowed
Fannkuch from 539.30 to 603.12 ms, losing all eight pairs. Ordinary
arrays took 615.09 ms and C took 173.50 ms. Generated C already had
integer values for the comparison, but the new entry guard decoded
both doubles again. Nested induction stays disabled by default.
[Download all 32 launches](../bench/results/wpo-nested-02924f508.csv).
For this control replace `--induction` with `--nested` in both commands
and choose fresh output paths.

At `41e315a7c` both typed builds used nested induction. The AI-run
comparison varied only `BENDER_WPO_NESTED_SHADOW`, which reuses exact
integer endpoints from the comparison while retaining the range and
length checks. At size 7 the probe counted 18,508 entries using those
integers and 142,440 completed accesses. At size 10, reusing the integers
reduced the median from **606.15 to 543.94 ms**, winning 8/8 pairs.
Ordinary arrays took 625.35 ms and C took 175.22 ms. The earlier
outer-only result of 539.30 ms came from a different revision. This
comparison establishes a gain over repeated decoding within the nested
path; it does not establish a gain over outer induction alone.
[Download the 32 timings](../bench/results/wpo-shadow-41e315a7c.csv).
Use `--shadow` in both commands above with fresh output paths.

## Ordinary array induction

The AI-run comparison at `52f347b9c` used the unchanged Fannkuch source
on macOS ARM64 with Apple Clang 21. Each arm occupied every launch
position twice in eight balanced blocks. Median elapsed milliseconds for
fresh processes at size 10:

| Native | WPO | WPO with array induction | C |
|---:|---:|---:|---:|
| 594.473 | 607.278 | 570.702 | 162.156 |

`BENDER_WPO_ARRAY_INDUCTION=1` reduced WPO time by 6.0% and won all
eight pairs against each Bender control. It still took 3.52 times as
long as C. The switch remains off by default. All Bender arms included
the same correction to floating-point status on speculative range checks.
This comparison does not measure the cost of that correction.

The separate size-7 probe recorded **213,007 completed accesses** at
22 emitted sites. Its generated C matched the timed induction build
byte for byte. In `otool -tvV`, the 18 `_nxls_nx_` loop bodies together
grew from 9,740 to 9,789 instructions. The `count-flips` loop at PC 10
shrank from 720 to 607, while the loop at PC 14 grew from 465 to 524.
The corresponding Native and ordinary WPO disassembly matched, so the
gap between those control timings cannot be attributed to those loops.

[Download all 32 launches](../bench/results/wpo-array-52f347b9c.csv).
From a clean checkout on Apple Silicon, choose fresh output paths:

```sh
python3 -B test/wpo-spec-clean.py --array-induction --measure --out ../array-run
python3 -B bench/wpo_spec_report.py --array-induction ../array-run ../array.csv
```

## Speculative integer checks

An AI-run comparison at `b55be46cc` isolated the cost of preserving
floating-point exception flags. Converting a fractional loop bound such
as 2.5 to an integer can set `FE_INEXACT` even if the loop body never
runs. The corrected guard checks the binary64 bits before conversion.
The earlier implementation is a diagnostic control only.

| Workload | Guard sites | Earlier (ms) | Corrected (ms) | Change | Corrected wins |
|---|---:|---:|---:|---:|---:|
| Fannkuch 10 | 8 | 629.565 | 633.774 | +0.67% | 4/12 |
| N-body 5,000,000 | 20 | 725.142 | 750.088 | +3.44% | 1/12 |

These are medians from 12 alternating pairs of fresh macOS ARM64
processes per workload. Both WPO builds used the same runtime with
array induction, PGO and JIT disabled. Generated C differed only in
the guard and its helper. Both builds matched the expected output on
the small input with and without forced fallback and on every timed
launch. Site counts describe emitted code; they do not count executions.
[Download all 48 timings](../bench/results/wpo-range-b55be46cc.csv).

At `0b9dbc13b`, a second AI-run comparison used the corrected guard
on both sides and changed only the binary64 helper. Replacing the mask
with one shift changed Fannkuch from **630.338 to 629.676 ms** (5/12
wins) and N-body from **751.753 to 750.562 ms** (9/12). The ARM64 loop
bodies totaled 9,740 versus 9,748 instructions on Fannkuch and 24,796
versus 24,756 on N-body. Both median differences were below 0.2%.
The shift keeps the zero test in integer registers; the timings do
not establish a meaningful recovery of the earlier cost.
[Download the 48 mask and shift timings](../bench/results/wpo-range-shift-0b9dbc13b.csv).

## Decoding integer bounds

At `6649c8d50`, two AI-run comparisons each changed one kind of guard.
The first replaced a floating-point prefix check that could signal on
an unread NaN. The second used the corrected prefix in both builds and
enabled `BENDER_WPO_RANGE_DECODE=1` in one. That experiment decodes
integer bounds from binary64 bits and retains the original double for
recovery. The corrected prefix is the default. Decoding remains opt-in.

| Change | Workload | Sites | Before (ms) | After (ms) | Change in median | Wins |
|---|---|---:|---:|---:|---:|---:|
| Prefix | N-body 5,000,000 | 14 | 718.485 | 711.364 | −0.99% | 9/12 |
| Prefix | Fannkuch 10 | 0 | unscored | unscored | — | — |
| Decode | N-body 5,000,000 | 20 | 709.662 | 686.547 | −3.26% | 11/12 |
| Decode | Fannkuch 10 | 8 | 598.586 | 591.896 | −1.12% | 11/12 |

Each scored row uses 12 alternating pairs of fresh macOS ARM64
processes. These are separate runs; the percentage differences cannot
be added. All builds matched the reference output, including forced
fallback on the small input. JIT, PGO and ordinary array induction were
off. Separate probes verified the changed loops at both sizes. For
example, only one of the two N-body strips with prefix guards executed
the unchecked reads: 180,000 at size 1,000 and 899,999,946 at size
5,000,000 in each build. The second strip had zero activations.

Across 22 linked N-body strip bodies the prefix fix removed 70 `fcmp`
instructions. Direct decoding then reduced static `fcvtzs` conversions
from 50 to 30. Fannkuch's 18 strip bodies grew from 9,748 to 9,766
instructions with decoding. These counts describe the compiled code.
The timing panel and application scores are unchanged.

[Prefix timings](../bench/results/wpo-range-prefix-6649c8d50.csv) ·
[Decoder timings](../bench/results/wpo-range-decode-6649c8d50.csv) ·
[Rerun and verify](internals/wpo-build-profiles.md#everyday-commands)

### Spectral norm with only the decoder changed

At `65cefcb0e` a separate AI-run comparison reproduced the regression
from the [nine-input panel](#one-policy-across-nine-game-inputs).
At 5,500, the usual checks took **1,360.980 ms** and the decoder took
**1,485.059 ms** (+9.12%, 0/12 wins). These are medians of alternating
fresh-process pairs on macOS ARM64. One-minute load ranged from 5.07
to 6.02. Both builds matched the expected outputs at 100 and 5,500,
including forced fallback at 100.

The generated executor C differed only in ten range checks and their
helper. At 5,500 each probe recorded 45 activations across four of
the five affected strips, with no range refusals or generic activations.
At 100, three strips ran 41 times in total. The probes counted entries,
not executions of individual checks.

In both `Au` and `Atu`, the outer linked helper shrank from 725 to
716 ARM64 instructions. In `Au` the inner loop from its backward
branch target through the branch shrank from 27 to 26 instructions.
Both versions kept the continuing loop off the stack. Register choices,
instruction placement and stack traffic outside that loop changed.
This comparison isolates the compiler switch; it cannot apportion the
slowdown among those changes. Keep decoding opt-in.

[All 24 timed launches](../bench/results/wpo-spectral-65cefcb0e.csv).
Reproduce on macOS ARM64 with Git, Python 3.10+ and Clang:

```sh
make clean
make CC=clang NATIVE_EXECUTORS=1 all
build/bender -v
python3 -B bench/test_wpo_range_guards.py
python3 -B bench/test_wpo_guard_report.py
make CC=clang NATIVE_EXECUTORS=1 bench-wpo-range-guards ARGS="--decode --spectralnorm --out ../spectral-run"
python3 -B bench/wpo_guard_report.py decode ../spectral-run ../spectral-run.csv --spectralnorm
```

## Reusing ordinary array reads

At `51eb08990`, the AI-authored `BENDER_WPO_ARRAY_REUSE=1` experiment
slowed canonical N-body by **7.54%** against WPO with the switch off.
It lost all eight pairs and remains off by default. Whole-process medians
for five million steps on macOS ARM64 were **775.916 ms** for Native,
**707.373 ms** for WPO off, **760.716 ms** for WPO on and **233.413 ms**
for C. All four matched the reference output at both sizes.

The separate probe reused 40,000 reads at 1,000 steps and 199,999,996
at five million. Its generated executor C matched the timed build.
The linked `nxls_nx_3_2` loop grew from 911 to 972 ARM64 instructions,
including an increase from 144 to 178 instructions addressing memory
through `sp`. These are static counts. They suggest investigating the
cost of keeping values live across stores and checking for overlap.

[Download all 32 launches](../bench/results/wpo-array-reuse-51eb08990.csv) ·
[Rerun and verify](internals/wpo-build-profiles.md#everyday-commands)

### Checking array overlap at loop entry

The AI-run follow-up at `abf6919b6` checked each pair of backing ranges
once at loop entry. At five million N-body steps, entry checks beat
per-read checks in seven of eight blocks, cutting median time by 3.58%.
Ordinary WPO still won all eight comparisons against entry checks.

| WPO | Per-read checks | Entry checks | C |
|---:|---:|---:|---:|
| 709.486 ms | 768.528 ms | 741.000 ms | 238.095 ms |

Both variants reused 40,000 reads at 1,000 steps and 199,999,996 at
five million. The generated C matched between timed and probe builds.
The linked ARM64 loop shrank from 972 to 931 instructions, including
178 to 153 instructions addressing memory through `sp`. Ordinary WPO
used 911 and 144 respectively. Entry checks remain opt-in because
they still cost 4.44% against ordinary WPO.

[Download all 32 launches](../bench/results/wpo-array-entry-abf6919b6.csv) ·
[Rerun and verify](internals/wpo-build-profiles.md#checking-array-overlap-at-loop-entry)

## Reusing checks and vector reads

The AI-run macOS ARM64 experiment at `650d0849f` alternated two indices
in a loop over two small arrays. Each batch ran 524,288 iterations after
64 warm-up calls and a collection. These are in-process batch medians
over 48 blocks, with every launch order represented twice.

| Iterations per call | Ordinary WPO (ms) | Eliminate arrays (ms) | Also reuse checks (ms) | C (ms) |
|---:|---:|---:|---:|---:|
| 8 | 16.3975 | 15.4500 | 15.0725 | 1.6525 |
| 512 | 7.8935 | 10.3065 | 10.2070 | 3.6290 |

Reusing nine checks left two index decodes. It beat elimination alone
in 48/48 short and 39/48 long batches. Against ordinary WPO the same
build won 48/48 short and **0/48 long**. Both optimized builds saved
512 allocations in the short probe and eight in the long probe, with
identical kernel work and no kernel exits to the VM. The remaining long
loop penalty cannot be explained by repeated index checks alone.
[Download 384 batch timings](../bench/results/wpo-layout-650d0849f.csv).

In a separate AI-run N-body control at `ed247de2e`, the 1,000-step
probe reused 40,000 double-vector loads across stores to distinct owning
vectors. At five million steps the whole-process median fell from
711.08 to 708.33 ms (6/8 wins). Ordinary arrays took 694.11 ms and C took
241.66 ms. The small gain on the typed version still left it behind
ordinary arrays. Both reuse passes remain opt-in.
[Download 32 launches](../bench/results/wpo-reuse-ed247de2e.csv).

Reproduce with Apple Clang and Python 3 in a clean checkout:

```sh
make clean
make -j6 DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 all
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--reuse-indices --out ../layout-run"
python3 -B bench/wpo_layout_report.py ../layout-run/results.json ../layout.csv
python3 -B test/wpo-spec-clean.py --reuse --measure --out ../reuse-run
python3 -B bench/wpo_spec_report.py --reuse ../reuse-run ../reuse.csv
```

## Keeping loop slots in C locals

At `507d264e5` the AI-run macOS ARM64 follow-up repeated the alternating
index test above, holding array elimination and index reuse constant in
the two experimental builds. Each batch ran 524,288 iterations.

| Iterations per call | Ordinary WPO (ms) | Write through to VM (ms) | Local slots (ms) | C (ms) |
|---:|---:|---:|---:|---:|
| 8 | 17.5150 | 16.1020 | 13.0375 | 1.8005 |
| 512 | 8.4860 | 10.9020 | 7.8825 | 3.9770 |

Local slots beat each Bender comparison in all 48 paired blocks at
both sizes. Both experimental builds saved 512 allocations in the short
probe and eight in the long one. They executed the same number of kernel
operations with zero exits to the VM. The long loop still took 1.98× C time.
[Download the 384 batch timings](../bench/results/wpo-local-507d264e5.csv).

In the ARM64 disassembly of `_nx_1`, from the first `fsub` through the
call to `bender_native_poll`, the write-through version contained 31
loads and 31 stores. The local version contained 14 loads and four stores.
These are static instruction counts. Saving more floating-point registers
increased the executor's stack frame from 336 to 384 bytes. The compiler
still publishes the full VM frame before recovery, interruption or return.

Reproduce with Apple Clang, Xcode command line tools and Python 3:

```sh
make clean
make -j6 DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 all
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 test-wpo-loop-array
make DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--local-frame --out ../local-run"
python3 -B bench/wpo_layout_report.py ../local-run/results.json ../local.csv
xcrun llvm-objdump -d --disassemble-symbols=_nx_1 ../local-run/reuse ../local-run/local
```

## Scheduler checks in array loops

The AI-run follow-up at `a585943dc` kept the same local slots and index
checks in both experimental builds. With time slicing off, borrowing
the scheduler addresses once per invocation changed the short median
from 12.803 to 12.775 ms (27/48 wins) and the long median from 7.7325
to 7.7390 ms (23/48). Ordinary WPO took 17.2755 and 8.3925 ms; C took
1.7550 and 3.9015 ms. The linked ARM64 executor still called
`bender_native_poll_visible` on every backedge. This comparison measures
a helper call with cached addresses. Separate linked tests exercised
quantum debits, suspension and refused access to scheduler state.
[Download all 384 timings](../bench/results/wpo-poll-a585943dc.csv).

To reproduce at that revision, use the local-slot build above with
`--poll-view` in place of `--local-frame`, and inspect `local` and `view`.

At `34991176e`, the AI-authored emitter switched to the forced-inline
helper after validating all three scheduler addresses. The short median
changed from 12.9485 to 12.8455 ms (36/48 wins); the long median changed
from 7.8620 to 7.8475 ms (30/48). The two arms recorded identical kernel
work and saved 512 and eight allocations respectively versus ordinary
WPO in the short and long probes. Time slicing remained off. These small
differences do not justify enabling the switch by default.

In the timed ARM64 image, `nx_1` tested `w27` at offset 1252 and branched
to the runtime helper only on refusal. Separate LLDB runs of both sizes
stopped there with `w27 = 1`, confirming the inline path was selected.
Debugger runs are excluded from the [384 timings](../bench/results/wpo-inline-poll-34991176e.csv).

## Eliminating arrays across nested loops

The AI-run macOS ARM64 comparison at `03a7660ae` grouped alternating
index updates into inner loops of up to four iterations. Each timed
batch did 524,288 updates after warmup. These are medians over 48
balanced blocks, excluding build time and process startup.

| Calls × updates per call | Single-header baseline (ms) | Multiple headers (ms) | Multiple headers and local slots (ms) | Strict C (ms) |
|---|---:|---:|---:|---:|
| 65,536 × 8 | 17.2740 | 14.6670 | 11.8985 | 1.7810 |
| 1,024 × 512 | 8.3870 | 10.7565 | 7.7355 | 4.2915 |

All Bender builds enabled index reuse and loop-array elimination.
The baseline left this nested function to the ordinary executor.
Multiple headers alone won 47/48 short pairs and lost all 48 long
pairs. Adding local slots beat both other Bender builds in 47/48
short and 48/48 long pairs. The one-minute host load average was
10.35 before and 9.22 after the run. Both changes remain opt-in.

Separate probes confirmed matching output bits with the VM and C,
including each possible partial group. Both optimized builds generated
polls at PCs 18 and 52, eliminated 512 short and eight long allocations
and recorded zero kernel exits to the VM. They counted 83,456 short
and 77,408 long native operations each. The baseline recorded 256 and
four exits respectively. These counts describe the smaller probes.

[Download all 384 timings](../bench/results/wpo-multi-header-03a7660ae.csv).
Reproduce with Apple Clang and Python 3 at that revision:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-loop-array
make NATIVE_EXECUTORS=1 bench-wpo-layout ARGS="--multi-header --out ../nested-layout"
python3 -B bench/wpo_layout_report.py ../nested-layout/results.json ../nested-layout.csv
```

## Proving alternating indices

At `c608d07d7`, the AI-run comparison returned to the flat alternating
index loop. Both experimental builds eliminated two arrays, used local
slots and reused nine previous checks. The second also proved the two
remaining indices in bounds. Each batch performed 524,288 updates.
Times are medians of 48 balanced blocks on macOS ARM64 with Apple Clang
21, excluding startup and compilation.

| Calls × updates per call | Ordinary WPO (ms) | Local slots (ms) | With proof (ms) | Strict C (ms) |
|---|---:|---:|---:|---:|
| 65,536 × 8 | 16.1215 | 10.8655 | 11.0935 | 1.6470 |
| 1,024 × 512 | 7.8700 | 7.2430 | 7.2430 | 3.6500 |

Both local builds beat ordinary WPO in all 48 pairs at each size. Adding
the proof won 1/48 short pairs and 18/48 long pairs, with one long tie.
The short median regressed 2.1%. Host load was high: the one-minute
average went from 18.08 to 15.61 on a 12-CPU host. The pass stays opt-in.

The generated C lost both range branches. In `otool -tv`, the `_nx_1`
body shrank from 1,095 to 1,053 instructions including recovery code and
gained two `fcvtzs` conversions. These are static counts. Separate probes
recorded 79,872 short and 73,824 long native operations, zero kernel
exits and 512 and eight allocations saved respectively in each local
build. The VM, C and forced fallback checks agreed on result bits.

[Download all 384 timings](../bench/results/wpo-finite-index-c608d07d7.csv).

## Arithmetic after two VM calls

In a second AI-run control at `c608d07d7`, the VM constructed both
closures, charged both call polls and installed all three frames.
The experimental adapter checked the frames and forwarded arguments
before executing a single multiplication. The original return ran in the
VM. JIT and native return fusion were disabled throughout.

After a 20,000-call warmup per mode, 200,000 calls took **15.138 ms**
in the VM and **26.398 ms** with the adapter, a 74.4% slowdown. The VM
won all 12 alternating pairs, including the slower first block. A
separate instrumented binary recorded 199,307 successful entries in
200,000 attempts in every attached batch and zero control attempts.
All checksums were `4312f2acbefde9c0`. The adapter remains experimental.

[Download the 24 timings and separate probe counts](../bench/results/wpo-chain-c608d07d7.csv).
To reproduce both comparisons from a clean checkout on Apple Silicon
with Apple Clang, Python 3 and interpreter interrupts enabled:

```sh
python3 -B test/wpo-spec-clean.py --finite-index --measure --out ../finite-run
```

## Scalar fields at a branch join

The AI-run comparison at `8eca59d9a` used Apple Silicon and Apple Clang.
Each call chooses one of two numeric pairs and subtracts the second
field from the first. Both fields are computed on the taken path.
The guarded implementation carries the numbers through the join and
skips one tuple allocation. Both comparisons below timed 12 alternating
pairs of batches, with 20,000 calls and checksum `200040000` per batch.

| Caller | Control median | Guarded median | Guarded wins |
|---|---:|---:|---:|
| Existing AOT executor, pair joins off/on | 2.1545 ms | 1.3070 ms | 12/12 |
| Standalone tier, VM/machine C | 3.6035 ms | 6.8555 ms | 0/12 |

The linked path cut elapsed time by **39.3%**. Both images enabled
machine planning and set the leaf threshold to zero to select an executor
without training. Each launch warmed up with a separate batch. The timed
images disabled telemetry. A separate probe recorded 20,000 hits per arm
of the branch across warmup and measurement, with 460,000 retired operations.
The original `ret` remained outside these counts. Forced fallback retired
zero operations, and an interior breakpoint stopped at the tuple constructor.

The standalone path took **90.2% longer** despite 240,000 native hits
and zero misses. It includes tier lookup and dispatch. A separate strict
C99 control took **0.0295 ms** per batch of indirect calls. It has no
managed frames or fallback checks and was timed independently. ARM64
disassembly shows 10 instructions in `_pair_join`, 56 in the linked
`_machine_fn_1` and 158 in its `_nx_join_1` adapter, including descriptor,
stack, collection and FP checks across the entry path. These are static
counts. This small test does not establish an application speedup.

[Download the 12 blocks](../bench/results/wpo-joins-8eca59d9a.csv).
The probe totals repeat across rows. The [rerun instructions](internals/wpo-spec-progress.md#scalar-fields-at-branch-joins)
include the offline checks. The experiment stays off by default.

## Length of a local pair

The AI-run comparison at `68b813208` timed 100,000 iterations on macOS
ARM64. Each iteration called three functions: return a pair's length,
observe its length and return the second field, then add the length to
the first field. Every timed batch followed an identical warmup and
returned `14900550000`. Compilation and startup were outside the timer.

| Native | WPO | WPO with pair counts | C | SBCL | Chez |
|---:|---:|---:|---:|---:|---:|
| 21.8095 ms | 21.879 ms | 14.487 ms | 0.2055 ms | 0.540 ms | 1.220 ms |

Skipping the tuple allocation cut median WPO time by **33.8%**. It
won all 12 balanced blocks against each Bender control and lost all 12
against each peer. The leaf threshold was zero in every Bender build.
The experiment stays opt-in and separate from application scores.

Apple Clang emitted 134, 134 and 144 ARM64 instructions in the three
guarded helpers. The corresponding C functions used 2, 1 and 2. The C
peer uses fixed-width integers and needs no managed entry or recovery
checks. A separate instrumented run counted 600,000 private-stack hits
across warmup and measurement, zero misses, zero shared-stack entries
and 2,800,000 retired bytecode operations. The VM handled each return.

[Download all 72 timings](../bench/results/wpo-pair-count-68b813208.csv) ·
[Guards and GC limitations](internals/wpo-spec-progress.md#length-of-a-local-pair) ·
[Rerun and verify](internals/wpo-build-profiles.md#everyday-commands)

## Length after a branch

At `5dc736a4a`, an AI-run macOS ARM64 comparison alternated the field
order of a local pair before reading its length or fields. Each batch
called three functions 100,000 times each after an identical warmup.
Each program checked both branches separately because either order
gives the same batch checksum, `14900550000`.

| Native | WPO | WPO with joined pairs | C | SBCL | Chez |
|---:|---:|---:|---:|---:|---:|
| 23.0465 ms | 23.355 ms | 14.0805 ms | 0.2055 ms | 1.454 ms | 1.5285 ms |

Eliminating the pair cut median WPO time by **39.7%**. It won all 12
paired comparisons against both Bender controls and lost all 12 against
each peer. The three linked helpers contained 174, 179 and 182 ARM64
instructions. A separate census confirmed 600,000 private-stack hits,
zero misses, no shared-stack entries and 4,300,000 retired operations
with the expected counts at every bytecode position. This experiment
remains opt-in and separate from application scores.

[Download all 72 timings](../bench/results/wpo-join-length-5dc736a4a.csv) ·
[Rerun and verify](internals/wpo-spec-progress.md)

## Calling array length helpers

At `dbb090196`, the AI-run macOS ARM64 benchmark alternated arrays of
length 3 and 5 and used a second array of length 7. Each of 100,000
iterations called three helpers: read one count, scale a count with
numeric arguments, and combine two counts. All six programs checked
the result `2490225000` after the same warmup. The Bender builds kept
the caller boxed and disabled competing loop and private-call paths.

| Native | WPO | WPO with length helpers | C | SBCL | Chez |
|---:|---:|---:|---:|---:|---:|
| 14.404 ms | 14.3135 ms | 7.8605 ms | 0.200 ms | 1.844 ms | 0.9835 ms |

The guarded calls reduced median WPO time by **45.1%**, winning all 12
blocks against both Bender controls and losing all 12 against each peer.
The three linked helpers contained 3, 47 and 22 ARM64 instructions,
excluding caller guards. A separate probe compiled from the same C
recorded all 600,000 calls across warmup and measurement, with zero
hits in the controls.

This measures the straight-line implementation before the later
floating-point guard correction. At `8d30927d5`, a separate emission
check found **zero eligible sites** across nine Game programs and five
extended programs, even with branch support enabled. Each program's
generated executor C was byte-identical across the three configurations.
No application speedup is attributed to these helpers.

[Download all 72 timings](../bench/results/wpo-array-length-dbb090196.csv) ·
[Rerun and verify](internals/wpo-build-profiles.md#wpo-controls-for-compiler-engineers)

## Ordinary array WPO

The AI-run comparisons at `ebf80055b` used Apple Clang 21 on macOS ARM64
and include the linked-runtime barrier fix. The transfer, write and
read-only loop passes are opt-in. Each comparison has its own WPO
control and uses separate binaries for timing and execution counts.

### Counted transfers and guarded writes in Fannkuch

Both panels used the unchanged ordinary-array Benchmarks Game program
and its C port. Each panel had eight balanced blocks at sizes 7 and 10
and checked all 64 launches against the reference stdout. Times are
whole-process wall-clock medians in milliseconds, including startup.
Native is AOT with WPO disabled. The write panel's WPO baseline already
enables the leaf, CFG and read-only loop prerequisites. The transfer
panel toggles only counted transfers; neither panel combines the two
optimizations. JIT and automatic profiling were disabled.

| Panel | Size | Native | WPO | WPO with pass | C | Wins vs. WPO |
|---|---:|---:|---:|---:|---:|---:|
| Counted transfer | 7 | 8.813 | 9.286 | 8.935 | 3.378 | 5/8 |
| Counted transfer | 10 | 611.072 | 608.637 | 600.348 | 164.123 | 7/8 |
| Guarded write | 7 | 10.060 | 10.694 | 10.503 | 3.840 | 4/8 |
| Guarded write | 10 | 611.657 | 612.818 | 719.684 | 166.440 | 0/8 |

The size-10 transfer median improved **1.36%** relative to its WPO
control. Guarded writes regressed **17.44%**, even though the instrumented
helper committed on nearly every call. C was faster in both panels at
both sizes. The first timed launch of each binary used size 7; those
launches took 440.041–489.472 ms for Bender and 127.222 ms for C in the
transfer panel, and 443.816–452.604 ms for Bender and 128.049 ms for C in
the write panel. All first launches are included in the medians.

Both passes emitted one site. In separate probe builds, the transfer
site copied 35,280 and 36,288,000 elements at sizes 7 and 10 respectively.
The write helper committed 5,040 and 3,628,791 calls; at size 10 there
were 3,628,800 permutations. Neither WPO control recorded a hit for its
respective pass. Copied elements and committed calls count different
events. On linked ARM64, the complete `count-flips` executor grew from
2,634 to 2,912 static instructions with transfers enabled. The guarded
write helper contained 371 instructions, excluding its caller guards.
These sizes do not measure instructions executed per launch.

[Download all 64 transfer timings](../bench/results/wpo-array-transfer-ebf80055b.csv) ·
[Download all 64 write timings](../bench/results/wpo-array-write-ebf80055b.csv)

### Read-only array length loops

In the AI-authored control, 100,000 iterations each call an array sum,
dot product and scaled sum. The input alternates between arrays of
length 3 and 5. Each timed batch followed an identical in-process
warmup and checked the result `5000000`. The WPO control enables the
leaf and CFG paths; the experimental arm adds cyclic storage for
read-only loops. The caller stays boxed and competing native loop
and private-call paths are disabled.

| Native | WPO | WPO with read-only loops | C | SBCL | Chez |
|---:|---:|---:|---:|---:|---:|
| 20.361 ms | 20.3235 ms | 9.8025 ms | 0.9165 ms | 1.743 ms | 2.228 ms |

The read-only path cut median WPO time by **51.8%**, winning all 12
paired blocks against both Bender controls and losing all 12 against
each peer. The three linked helpers contained 72, 109 and 86 ARM64
instructions, excluding caller guards; the corresponding C functions
contained 40, 51 and 46. Separate probes confirmed all 600,000 intended
calls across warmup and measurement in the loop-enabled image and zero
in the Bender controls.

[Download all 72 loop timings](../bench/results/wpo-loop-length-ebf80055b.csv)

### Application coverage

A separate emission census covered nine Benchmarks Game and five
extended programs, with four positive fixtures. With writes disabled
it found zero leaf, branch or read-only loop sites. With writes enabled
it found one application site, the Fannkuch `count-flips` call, and the
other 13 programs emitted byte-identical executor C across all five
configurations. The census only generated code; the probe runs above
establish execution for Fannkuch and for the loop control. The loop
control does not establish an application speedup.

[Limits, archived evidence and rerun steps](internals/wpo-spec-progress.md#ordinary-array-wpo-evidence-at-ebf80055b)

### Checked integer array writes

At `1dc1ecfe4`, the AI-run follow-up measured the same Fannkuch program
with checked signed 32-bit storage. Each of eight balanced blocks ran
four separate binaries. The WPO controls shared the same prerequisites.
Times are whole-process medians in milliseconds on macOS ARM64.

| Size | WPO | Binary64 writes | Checked int32 writes | C | int32 wins vs. WPO | int32 wins vs. binary64 |
|---|---:|---:|---:|---:|---:|---:|
| 7 | 11.590 | 11.660 | 12.034 | 5.280 | 4/8 | 3/8 |
| 10 | 621.830 | 728.667 | 535.759 | 171.141 | 7/8 | 7/8 |

At size 10 the integer variant took **13.84% less time than WPO** and
26.47% less than binary64 writes. It still took 3.13 times as long as C.
The integer helper contained 285 linked ARM64 instructions compared with
371 for binary64. Both versions had 3,561 instructions in the boxed
caller. Separate probes recorded 5,040 and 3,628,791 committed writes
in each enabled variant. Only the integer variant reported integer
commits. All 64 timings remain in the export, including a 1,987.069 ms
integer launch in block 6 at size 10. The other seven integer launches
at that size took 528.53–540.37 ms. At size 7 the integer median was
3.83% slower than WPO. The first launches and later outliers make
the small-input comparison particularly sensitive to host load.

This AI-authored optimization remains off by default. ARM64 checks
passed on the measured revision. Its translated x86-64 test failed
an FP-status assertion after replay of a subnormal value in the VM.
At `66d1cb817` the test compares all reported flags against a fresh VM
execution on the same runtime. It still checks the exact flags before
replay and checks the standard exception flags independently afterward.
Both ARM64 and Rosetta passed. The compiler implementation was unchanged.

The clean ARM64 repeat used the same eight-block design. At size 10
the integer helper saved **84.061 ms (13.98%)** versus WPO and 26.81%
versus binary64. All eight integer launches took 515.277–519.587 ms.
The separate probe again recorded 3,628,791 integer commits. The two
runs disagree at size 7, where process startup has a larger influence.
Neither run changes the standard WPO panel.

| Size | WPO ms | Binary64 ms | Checked int32 ms | C ms | int32 wins vs. WPO | int32 wins vs. binary64 |
|---|---:|---:|---:|---:|---:|---:|
| 7 | 9.290 | 8.947 | 8.872 | 3.432 | 6/8 | 6/8 |
| 10 | 601.442 | 706.914 | 517.381 | 161.793 | 8/8 | 8/8 |

[First 64 timings](../bench/results/wpo-array-i32-1dc1ecfe4.csv) ·
[Repeat 64 timings](../bench/results/wpo-array-i32-66d1cb817.csv) ·
[Controls and verification commands](internals/wpo-build-profiles.md#wpo-controls-for-compiler-engineers)

## Shared array storage

**`5df0eb39c` · macOS ARM64 · whole-process medians in milliseconds.**
The AI-run comparison kept the canonical Fannkuch source and inputs.
The two experimental builds use semantic SSA to identify array arguments,
then check them against the original bytecode. Each access checks its own
bounds. The older array-length switches were off. The caller still uses
boxed values, and the helper can refuse the entire call before committing
any writes.

| Size | WPO | Shared binary64 | Shared int32 | C | int32 wins vs. WPO | int32 wins vs. binary64 |
|---|---:|---:|---:|---:|---:|---:|
| 7 | 11.003 | 10.405 | 11.517 | 4.165 | 4/8 | 2/8 |
| 10 | 646.091 | 777.600 | 567.837 | 175.170 | 7/8 | 8/8 |

At size 10, signed storage saved 78.254 ms (12.11%) against ordinary
WPO. Binary64 lost all eight pairs and took 20.35% longer. The smaller
input reversed the ordering. All first-block size-7 launches took
425–524 ms, including C. The medians retain those observations.
Separate probes recorded 5,040 and 3,628,791 write commits for each
experimental build and zero for ordinary WPO. The signed counts matched
the write counts only in the signed build.

At `dedab4928`, 13 of 14 applications produced byte-identical executor C
across all three Bender settings. Only Fannkuch emitted a shared writer.
The linked control checked a forwarded store, a late refusal and
read-only execution through 128 backedges. Both variants remain off
by default. These experiments leave the standard WPO panel unchanged.

[All 64 timings](../bench/results/wpo-shared-array-5df0eb39c.csv) ·
[Proof limits and verification commands](internals/wpo-stage1-coverage.md#from-semantic-array-receivers-to-storage)

## Guarded calls and caller results

**macOS ARM64 · whole-process medians in milliseconds · eight balanced blocks.**
These AI-run experiments used canonical inputs. The executables used for
timing had no probes. Separate builds checked execution counts, and the
offline verifiers checked linked branches and canonical output. Neither
experiment changes the standard panel.

**N-body, `0346b4a6d`.** The math option allows six identity-checked
unary primitives. N-body uses square root. Adding multiple writers lets
one helper update six disjoint arrays and return the original receiver.

| Steps | WPO | Math | Math + multiple writers | C | Math wins vs. WPO | Combined wins vs. WPO |
|---:|---:|---:|---:|---:|---:|---:|
| 1,000 | 10.952 | 10.644 | 11.457 | 4.947 | 4/8 | 3/8 |
| 5,000,000 | 811.360 | 796.291 | 4,058.987 | 259.353 | 3/8 | 0/8 |

At five million steps, the combined build took **5.00 times as long as
WPO**. The probes recorded 4,999,999 successful `advance` calls. Both
`energy` sites linked; only the second committed. Math alone emitted
no `advance` helper. Its lower median came with just three paired wins,
so this run gives little evidence of a speedup. One-minute load averages
at block boundaries ranged from 3.81 to 4.45.

**Fannkuch, `b69b266cf`.** The signed helper checks inputs, stages
array writes, then commits once. The last Bender build also keeps
its result in numeric storage through a short section of the caller.

| Size | WPO | Signed | Signed + caller region | C | Signed wins vs. WPO | Region wins vs. signed |
|---:|---:|---:|---:|---:|---:|---:|
| 7 | 11.249 | 11.754 | 12.340 | 5.421 | 3/8 | 3/8 |
| 10 | 740.436 | 627.944 | 641.934 | 205.291 | 8/8 | 1/8 |

At size 10, signed storage saved 112.49 ms against WPO. Adding the
caller region cost 13.99 ms (2.23%). Every signed commit entered the
enabled region: 5,040 at size 7 and 3,628,791 at size 10. Neither probe
recovered inside the region. The linked helper stayed at 285 ARM64
instructions; the caller grew from 3,583 to 3,673. One-minute load
averages ranged from 4.32 to 4.77. All switches remain experimental.

[N-body samples](../bench/results/wpo-array-math-0346b4a6d.csv) ·
[Fannkuch samples](../bench/results/wpo-result-i32-b69b266cf.csv) ·
[Compiler checks](internals/wpo-stage1-coverage.md)

**Dense elements and binary64 caller results, `07cc90499`.** These
AI-run macOS ARM64 comparisons use separate WPO and C controls for
each application. Times are whole-process medians in milliseconds
across eight rotating blocks. The final column compares the last
Bender variant with the preceding helper in the same block.

| Input | WPO | Helper | Helper + change | C | Paired wins |
|---|---:|---:|---:|---:|---:|
| N-body 1,000 | 9.638 | 10.472 | 10.176 | 3.795 | 4/8 |
| N-body 5,000,000 | 770.300 | 4,038.788 | 1,730.233 | 250.249 | 8/8 |
| Fannkuch 7 | 11.167 | 11.099 | 11.021 | 4.817 | 3/8 |
| Fannkuch 10 | 645.830 | 779.491 | 738.576 | 173.407 | 7/8 |

N-body adds dense storage to the math and multiple-writer helper.
At five million steps it saved 57.2% of helper time, yet took 2.25
times as long as WPO. Separate probes confirmed 1,000 and 4,999,999
dense `advance` commits. The linked ARM64 helper grew from 1,029 to
1,040 instructions while direct calls fell from 65 to 25. Validation,
copying and publication still occur at each call. One-minute load
averages ranged from 5.66 to 7.40.

Fannkuch adds a caller region to the binary64 helper. The helper
stayed at 371 instructions; the caller grew from 3,583 to 3,673.
Probes recorded 5,040 and 3,628,791 region entries with zero recoveries.
Load averages ranged from 7.58 to 8.24. The size-7 medians retain
first-block launches of 385–553 ms. The experimental variants lost
all eight comparisons with WPO on each large input.

[Dense N-body samples](../bench/results/wpo-array-dense-07cc90499.csv) ·
[Binary64 Fannkuch samples](../bench/results/wpo-result-f64-07cc90499.csv)

## Complete array initialization

**`a50f9664d` · macOS ARM64 · whole-process medians in milliseconds.**
This AI-run comparison used the unchanged Fannkuch program in eight
rotating blocks. The two signed builds differ only in the full-write
option. Both leave caller result regions off.

| Size | Ordinary WPO | Shared signed | Signed + full write | C | Wins vs signed |
|---|---:|---:|---:|---:|---:|
| 7 | 11.734 | 11.597 | 11.689 | 4.654 | 4/8 |
| 10 | 634.254 | 554.325 | 436.337 | 176.519 | 8/8 |

At size 10 the AI-authored optimization saved **21.29%** against signed
storage and **31.20%** against ordinary WPO. It won all eight comparisons
against both. It still took 2.47× C time. At size 7 it took 0.79% longer
than signed storage. The sample includes first launches of 408–625 ms
at size 7. One-minute load averages ranged from 3.56 to 3.75.

The compiler proves that the loop fills the entire original destination
before reading it. Later reads use the staged integers directly. The
linked ARM64 helper shrank from 285 to 181 instructions and from five
to three direct calls. The boxed caller stayed at 3,583 instructions.
These are static counts. Separate probes recorded 5,040 and 3,628,791
signed commits in each signed build. Nine size-10 calls took another
path. The experiment remains off by default.

The clean repeat at `61a70f58d` measured 640.561 / 557.315 / **436.977**
/ 177.354 ms at size 10 in the same column order. Full write again won
8/8 against both Bender controls. Size 7 measured 10.195 / 9.960 /
10.124 / 4.089 ms, with 3/8 wins against signed. Load ranged from
2.21 to 2.34. The linked instruction counts and probe totals matched
the first run.

[Full-write samples](../bench/results/wpo-full-write-a50f9664d.csv) ·
[Clean repeat](../bench/results/wpo-full-write-61a70f58d.csv)

### Moving index checks to loop entry

The AI-run comparison at `f9dd217f1` checked whether the compiler can
move bounds checks out of a complete fill and a second loop that advances
two indices toward each other. The signed arms differ only in
`BENDER_WPO_I32_BOUNDS`. Values are whole-process medians in milliseconds,
with eight rotating blocks on macOS ARM64.

| Fannkuch | WPO | Full write | Full write + bounds | C | Bounds wins vs full write |
|---|---:|---:|---:|---:|---:|
| 7 | 11.198 | 11.511 | 11.342 | 4.856 | 4/8 |
| 10 | 640.175 | 432.198 | 435.453 | 175.860 | 1/8 |

At size 10 the new policy increased elapsed time by **0.75%**. Both
signed arms beat ordinary WPO in 8/8 blocks. The linked helper grew
from 181 to 182 ARM64 instructions with three direct calls in each.
The caller stayed at 3,583 instructions. Probes counted 5,040 and
3,628,791 signed commits per arm at sizes 7 and 10. The size-7 samples
include first launches of 413–600 ms. One-minute load ranged from
3.18 to 3.33. The bounds policy remains off by default.

[Download the 64 samples](../bench/results/wpo-i32-bounds-f9dd217f1.csv).

### Skipping the FP snapshot for exact integer writes

Two AI-run comparisons on macOS ARM64 tested the cost of saving and
restoring the floating-point environment around a signed writer. Both
signed builds prove complete initialization. The second also enables
`BENDER_WPO_I32_EXACT=1`. It skips the snapshot only when every operation
preserves FP status, including on early refusal. Entry still checks the
rounding mode. Bounds hoisting was off throughout.

Whole-process medians in milliseconds, eight rotating blocks per run:

| Revision | Fannkuch | WPO | Full write | Full write + exact | C | Exact wins vs full write |
|---|---:|---:|---:|---:|---:|---:|
| `bcc0557f0` | 7 | 11.454 | 11.184 | 11.090 | 4.639 | 6/8 |
| `bcc0557f0` | 10 | 640.018 | 435.529 | 426.473 | 177.766 | 8/8 |
| `5bce92023` | 7 | 10.941 | 10.945 | 10.604 | 4.496 | 6/8 |
| `5bce92023` | 10 | 640.721 | 431.413 | 426.682 | 175.387 | 7/8 |

At size 10 the incremental reductions were **2.08%** and **1.10%**.
Both signed arms beat ordinary WPO in every size-10 block. The linked
caller shrank from 3,583 to 3,577 ARM64 instructions and from 159 to
157 direct calls. The helper stayed at 181 instructions and three calls.
These are static counts. Separate probes counted 5,040 and 3,628,791
signed commits per arm at sizes 7 and 10. One-minute load ranged from
2.90 to 4.63 and from 4.28 to 5.55. The size-7 samples include cold
launches. Keep this policy opt-in pending broader application evidence.

The repeat passed the writer checks and benchmark verification. A
separate storage test at that revision still expected unchanged dispatch
metadata after changing an operand. The corrected test checks the exact
operand change and rejects reuse of the stale plan.

[First 64 samples](../bench/results/wpo-i32-exact-bcc0557f0.csv) ·
[Repeat 64 samples](../bench/results/wpo-i32-exact-5bce92023.csv)

### Entry checks for nonallocating signed writers

The AI-run macOS ARM64 comparison used eight rotating blocks of the
unchanged Fannkuch program. **Exact** combines shared signed storage,
full overwrite and the FP policy above. **Entry** adds only
`BENDER_WPO_I32_ENTRY=1`. The caller checks that collection is idle
without reserving space for two closures the writer never creates.
Both signed builds keep the ordinary per-access bounds checks.

| Revision | Size | WPO ms | Exact ms | Entry ms | C ms | Entry wins vs exact |
|---|---:|---:|---:|---:|---:|---:|
| `fda3dbe4e` | 7 | 11.242 | 11.972 | 11.663 | 4.913 | 4/8 |
| `fda3dbe4e` | 10 | 636.537 | 420.198 | 389.469 | 174.361 | 8/8 |
| `a29dcf921` | 7 | 10.458 | 9.859 | 9.908 | 3.754 | 2/8 |
| `a29dcf921` | 10 | 629.199 | 424.564 | 387.064 | 174.500 | 8/8 |

At size 10, entry saved **30.729 ms (7.31%)** against exact in the
first run and **37.500 ms (8.83%)** in the repeat. Both
signed builds beat ordinary WPO in all eight blocks. The linked ARM64
caller stayed at 3,577 instructions and went from 157 to 155 direct
calls. The writer stayed at 181 instructions and three direct calls.
The separate admission routine contains 179 instructions, including
cold attachment and refusal paths. Symbol sizes alone cannot establish
how many instructions executed. Separate probes recorded 5,040 and
3,628,791 signed commits per arm at sizes 7 and 10.

One-minute load ranged from 4.35 to 4.74 in the first run and from
9.26 to 10.42 in the repeat. The first run's initial size-7 launches
took 432–573 ms across the four arms and remain in the samples.
Excluding the first block reverses the size-7 medians: 11.273 ms for
exact and 11.538 ms for entry. Keep this policy experimental.

[First 64 samples](../bench/results/wpo-i32-entry-fda3dbe4e.csv) ·
[Repeat 64 samples](../bench/results/wpo-i32-entry-a29dcf921.csv)

### Forwarding signed writer arguments

At `30c672d8a`, forwarding ran on every signed commit in the separate
probes. **Keep it off by default.** The AI-run macOS ARM64 comparison
found no consistent gain over entry alone. Each row shows whole-process
medians across eight rotating blocks; wins compare forwarding with entry
in the same block.

| Workload | WPO ms | Exact ms | Entry ms | Forward ms | C ms | Forward wins |
|---|---:|---:|---:|---:|---:|---:|
| Fannkuch 7 | 12.165 | — | 11.701 | 13.577 | 4.171 | 1/8 |
| Fannkuch 10 | 649.243 | — | 408.040 | 409.787 | 177.322 | 5/8 |
| Fill and sum | 66.296 | 33.738 | 30.941 | 33.054 | — | 3/8 |
| Fill and update in place | 51.332 | 36.977 | 36.608 | 35.616 | — | 5/8 |

`BENDER_WPO_I32_FORWARD=1` adds a guarded path before `PUSH2` and keeps
the original call for fallback. Fannkuch probes recorded 5,040 and
3,628,791 forwarded calls. The linked caller grew from 3,577 to 3,676
ARM64 instructions and from 155 to 161 direct calls. The writer stayed
at 181 instructions and three direct calls. The size-10 median rose
0.43% despite five paired wins. One-minute load ranged from 5.74 to 6.59.

The two independent controls each made 300,000 calls per launch. Every
scalar result and destination cell matched both the VM and a Python
reference. The forwarding probes counted 300,000 forwards apiece.
Forwarding slowed fill and sum by 6.83% and sped up the in-place case
by 2.71%. One-minute load was 7.17 throughout. These controls have no
C comparison and do not contribute to the application score.

[Fannkuch samples](../bench/results/wpo-i32-forward-30c672d8a.csv) ·
[Independent control samples](../bench/results/wpo-writer-controls-30c672d8a.csv)

## Stage 1 mutual recursion

**`c376c0929` · macOS ARM64 · whole-process medians in milliseconds.**
The AI-run Takr comparison used one warm-up and eight rotating blocks.
Every process returned all 1,000 expected results. Builds were untimed.

| Native off | Ordinary WPO | Raw doubles | Tagged | Tagged with `-mno-outline` | C | SBCL | Chez |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1,483.26 | 1,482.12 | 559.95 | 2,400.48 | 1,441.46 | 60.93 | 212.59 | 225.68 |

`BENDER_WPO_RAW_MUTUAL=1` with `--wpo` was **2.65× faster** than
ordinary WPO on this workload and took 9.19× C time. The raw path remains
experimental. ARM64 disassembly of the first helper showed three direct
calls and a direct tail branch. A separate instrumented run attached 100
executors and recorded 38,004 interpreted dispatches, 413,427,786 native
operations and 7,046 VM exits. The tagged implementation counts different
operations, so compare elapsed times across those implementations.

[Download raw-call timings](../bench/results/raw-mutual-time-c376c0929.json) ·
[Download work profiles](../bench/results/raw-mutual-work-c376c0929.json)

**`808124235` · macOS ARM64 · whole-process medians in milliseconds.**
The AI-run comparison rotated seven launch orders after warmup and
checked all 1,000 output lines from every process.

| Native off | Ordinary WPO | Experimental mutual | Mutual with `-mno-outline` | C | SBCL | Chez |
|---:|---:|---:|---:|---:|---:|---:|
| 1,499.02 | 1,493.00 | 2,398.51 | 1,459.75 | 61.78 | 218.31 | 229.68 |

The experimental path was 61% slower than ordinary WPO despite far fewer
VM dispatches. Clang's `-mno-outline` reduced the cost with byte-identical
executor C. Ordinary WPO leaves component selection off. To experiment,
set `BENDER_WPO_MUTUAL=1` alongside `--wpo`. The compiler does not add
`-mno-outline` to normal builds.

[Download timings](../bench/results/mutual-time-808124235.json) ·
[Download work profiles](../bench/results/mutual-trace-808124235.json)

On macOS ARM64 at `ec487bdaf`, the AI-run Gabriel Takr check returned
`7` on all 1,000 iterations in both modes. With the seven passes in that build,
Stage 1 attached 100 guarded light-frame executors. The VM dispatched
15,804 instructions, compared with 413,466,304 with WPO disabled.
Light frames keep tagged slots and check the current closure at each call.
The profile recorded 3,000 native entries, 3,000 exits and zero counted
native operations. Light-frame bodies do not increment that operation
counter. Dispatch counts alone cannot establish elapsed-time savings.

The same run found identical N-body executor C in both modes. FASTA
reduced interpreted dispatches from 221,784 to 101,799 while VM exits
rose from 16,604 to 24,604. [Download the four workload profiles](../bench/results/stage1-work-ec487bdaf.json).

Reproduce with Python 3, a native-executor build and Gabriel's original
public-domain `takr.sc` in the Stalin checkout. Use a fresh directory:

```sh
make test-wpo-evidence ARGS="--takr $HOME/Development/Projects/stalin/benchmarks/takr.sc --out build/component-trace"
make bench-wpo-mutual ARGS="--takr $HOME/Development/Projects/stalin/benchmarks/takr.sc --out build/component-time"
```

The second command also requires `cc`, SBCL and Chez Scheme. Run it
alone. The extra outlining control requires ARM64 Clang.

## Stage 1 semantic SSA loops

This AI-run macOS ARM64 qualification at `5ab1ce4c5` compares the opt-in
standalone SSA tier with the JIT-disabled VM through the same coordinator.
Each kernel ran in 12 alternating blocks. Each arm made 64 calls per
block, with inputs from 20,000 down to 19,937. The timed region excludes
compilation and warm-up. Both arms produced identical hexadecimal
binary64 checksums in every block.

| Kernel | Median VM | Median native SSA | Median paired speedup |
|---|---:|---:|---:|
| Sum of consecutive integers | 6.537 ms | 3.770 ms | 1.73× |
| Midpoint integration of 4 / (1 + x²) | 27.975 ms | 6.278 ms | 4.46× |

Both kernels recorded 768 timed native calls each, with zero misses.
These measurements isolate loop execution. They do not estimate the
effect of enabling application WPO or change canonical scores.

[Download the 24 timing rows](../bench/results/stage1-semantic-loops-5ab1ce4c5.csv).
To reproduce with Clang and a native-executor build, run
`make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops`.

## Stage 1 FASTA qualification

At `75c3bee90`, the AI-run macOS ARM64 comparison used the unchanged
FASTA source at N=700,000. All 12 balanced blocks verified output against
the pinned digest. Timings include process startup and output to a file;
the build, warm-up and digest check are excluded.

| Native off | WPO at `ba0a36129` | WPO at `75c3bee90` |
|---:|---:|---:|
| 911.69 ms | 1,083.18 ms | 834.15 ms |

The revised WPO path won every block. Median paired elapsed time fell
8.3% versus native off and 23.1% versus previous WPO. A separate N=1,000
profile recorded 16,000 chained calls, zero continuation refusals and
8,604 executor exits, down from 24,604 exits with previous WPO. The
runtime now admits checked capture reads and numeric updates across
native calls. The numeric executor uses exact integer remainder when
possible and preserves negative zero. These are qualification results;
the canonical Game scores stay unchanged.

[Download timings and counters](../bench/results/stage1-state-75c3bee90.json).
Reproduce with Python 3 and native builds of both revisions. In the
candidate checkout, run `make bench-wpo-state ARGS="--reference ../bender-wpo --compare-codegen --out build/state-time"`
with `ba0a36129` built in `../bender-wpo` and a fresh output directory.

## Stage 1 N-body qualification

At `591194daf`, Stage 1 moved repeated numeric tag checks to the entry
of the nested pair loop. A separate instrumented run counted 180,000
reads using that proof in 1,000 steps. The native alias regression checked
3,600 exact state vectors, covering all 877 identity partitions and 23
repeats across two source variants and two execution modes.

The AI-run macOS ARM64 timing used the unchanged Game source at 500,000
steps, with one warm-up per arm and 12 balanced blocks of fresh processes.
Native medians were **83.25 ms off** and **74.74 ms on** with the seven
WPO passes. The median paired ratio was 0.899. Strict C took **25.13 ms**,
so WPO still took 2.97× C time. All outputs matched. This isolated
qualification leaves the canonical Game scores unchanged.

[Download all 12 blocks](../bench/results/stage1-nest-591194daf.json).
Reproduce on ARM64 with native executors, Clang and Python 3, using a new
directory: `make bench-wpo-nest ARGS="--out build/nest-timing"`.

## Stage 1 recursion

**28 December 2026 · `02bae21bb` · Apple M2 Pro, macOS ARM64.**
The revised Stage 1 planner recovered ordinary native performance on
Tak and two worker Fibonacci workloads. Compared with the earlier WPO
planner, the same programs ran **1.98–3.08× faster**. Compared with WPO
off, elapsed time changed by −0.02%, +0.47% and +1.87%, respectively.
These small differences do not establish an advantage over ordinary native.

Median whole-process milliseconds, lower is better. Native means Bender
AOT with runtime JIT disabled. Both WPO columns use the same compiler
executable; only the planner tools change.

| Workload | Native off | Earlier WPO | Revised WPO | C | SBCL | Chez |
|---|---:|---:|---:|---:|---:|---:|
| Tak | 526.72 | 1621.81 | 526.59 | 54.83 | 187.99 | 146.93 |
| Fibonacci, 1 worker | 102.75 | 280.42 | 103.24 | 57.60 | — | — |
| Fibonacci, 12 workers | 21.33 | 43.09 | 21.73 | 10.14 | — | — |

[Download all 100 samples, run order, load and hashes](../bench/results/stage1-recursion-02bae21bb/results.json)

### Why the recursive calls changed

The earlier planner (`f5fe4e626`) could replace a resumable recursive
executor with one that starts only at function entry. When a nested
call returned, the VM had to take over more of the remaining work.
Stage 1 now prefers a verified resumable executor for eligible functions
with multiple self-call sites. For both benchmark programs, the generated
executor C hashes now match WPO off and differ from the earlier planner.
The [architecture guide](architecture.md#calls-and-recovery) explains
how a resumed call differs from starting the function again.

Tak still takes about **9.60× C time**, **2.80× SBCL time** and
**3.58× Chez time** with revised WPO. Worker Fibonacci has no matched
SBCL or Chez port in this experiment; those cells are unscored.
Warm in-process Fibonacci, mutually recursive Takr and FASTA remain
outside this rerun. The older 41-row comparison below cannot be updated
by substituting these three medians.

### Reproduce the comparison

The AI-run measurement used Apple Clang 21.0.0 (`-O2` for C), SBCL
2.6.11 and Chez Scheme 10.4.1. Each arm ran once to warm up. The runner
then rotated launch order over six Tak blocks and eight blocks for each
Fibonacci case. Every timed process passed its output check. Times include
startup and, for SBCL and Chez, script loading. Compilation finished before
timing. One-minute load ranged from 4.13 to 5.30; no samples were filtered
for load. The host was not certified quiet.

From a checkout of `02bae21bb` on macOS ARM64, install the tools above
and Python 3. Supply the original Gabriel `tak.sc` from the Stalin benchmark
distribution. Use fresh paths for the reference checkout and results.

```sh
make -j4 all
git worktree add --detach ../stage1-reference f5fe4e626
make bench-wpo-recursion ARGS="--reference-tools ../stage1-reference/tools --tak-source $HOME/Development/Projects/stalin/benchmarks/tak.sc --out build/paired"
```

In the [runner](../bench/wpo_recursion.py), `off`, `before` and `after`
correspond to the first three timing columns. The JSON records individual
milliseconds and unrounded medians. Compare like workloads within a run.

## Catalog and measurement scope

Read the [December 28 performance report](benchmark-history.md) for
the 25-mode comparison, SSA limitations, WPO measurement caveats and
proposed engineering targets. [All 2,000 cells](../bench/results/default-24d35b3f5/results.csv)
include unscored entries.

These AI-run results were collected under the project owner's direction.
The tables below link to complete recorded reports, not new measurements
from building the site. Read the matching rules before ranking a row:
some ports have different numeric, library, or scheduling semantics.

The [full 80-case runner and inventory](../bench/README.md) cover the standard
CPU suites and the Stalin old and FDLCC benchmarks. `make bench` runs eight
warm workloads across Bender Native, C, Rust, Julia, Go, SBCL, Chez Scheme, Zig and LuaJIT
for three blocks. `make bench ARGS="--deep"` runs the full catalog with five
blocks. Add `--list` to inspect coverage or `--wpo` to request experimental
native optimizations for Bender.

The runner now batches independent processes using up to four workers by
default. This speeds up coverage checks. Use `make bench ARGS="--jobs 1"`
on a quiet host for isolated timing. The historical tables below retain
their original measurement conditions.

## WPO comparison

### Stage 1 physical loops

The AI-run [SysV x86-64 comparison](../bench/results/wpo-sysv-rosetta-55c5409df.csv)
at `55c5409df` ran under **Rosetta on Apple Silicon**. The results below
describe translated execution only. Each row shows median milliseconds
for 64 warm calls with inputs 20,000 down to 19,937. Columns follow
order IDs 0–3; each appeared three times in each position over 12 blocks.

| Kernel | Existing native tier | Trained machine C | Static SysV | Trained SysV |
|---|---:|---:|---:|---:|
| Reduction | 6.4185 | 9.4225 | 22.7800 | 23.0165 |
| Midpoint integration | 10.0820 | 12.8035 | 24.3105 | 24.3345 |
| Swap | 5.6820 | 9.4460 | 22.7085 | 22.7300 |

All 9,216 timed calls hit their native entries with zero misses. Results
matched the VM. Training used 500, 1,500 and 3,000. Both SysV builds
spilled three values in reduction and midpoint and four in swap. Each
lost all 36 pairs against the existing native tier. The switch stays
off pending native x86-64 measurements. To repeat with Apple Clang and
Rosetta, run `make clean` then
`make NATIVE_EXECUTORS=1 bench-wpo-physical-rosetta`.

The AI-run [machine C poll comparison](../bench/results/wpo-c-polls-e7521352a.csv)
at `e7521352a` measured how much time the portable backend spends
calling back into the runtime. Direct reads of the VM's interrupt
state reduced elapsed time in all 12 blocks of each kernel, both with
and without a profile. Median milliseconds for 64 warm calls on macOS ARM64:

| Kernel | Static callback | Trained callback | Static poll view | Trained poll view |
|---|---:|---:|---:|---:|
| Reduction | 5.45 | 5.11 | 3.19 | 2.74 |
| Midpoint integration | 6.65 | 6.33 | 4.35 | 4.18 |
| Swap | 5.42 | 5.07 | 3.10 | 2.73 |

Columns correspond to order IDs 0–3. Each appeared in every position
three times per kernel. All 9,216 timed calls hit and all checksums
matched the VM. This run used the same kernels, inputs and order as
the AArch64 comparison below, in a separate process. Compare arms
within each run. The one-minute host load before the C run was 7.54
on 12 logical CPUs. Both comparisons disabled time slicing and excluded
compilation, training and installation. Neither measures application
speedups or active-quantum performance.

```sh
BENDER_BENCH_C_POLLS=1 make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
```

In the AI-run [balanced comparison](../bench/results/wpo-poll-view-a544f4f1e.csv)
at `a544f4f1e`, reading the VM's interrupt state directly let the
AArch64 allocator keep loop values in registers. This version checked
suspension and quantum at every original backedge. It beat existing
standalone C in all 12 blocks of each kernel. Median milliseconds per
64 calls on macOS ARM64:

| Kernel | Existing standalone C | Machine C | ARM64 callback | ARM64 poll view | Spills, callback → view |
|---|---:|---:|---:|---:|---:|
| Reduction | 4.62 | 5.00 | 6.90 | 3.10 | 3 → 0 |
| Midpoint integration | 7.28 | 6.16 | 9.17 | 5.39 | 3 → 0 |
| Swap | 3.85 | 4.99 | 6.61 | 2.80 | 4 → 0 |

The last three arms shared VM training inputs of 500, 1,500 and 3,000.
Timed inputs ranged from 19,937 through 20,000. Each native arm ran
in every position three times. All 9,216 timed calls hit, and every
input matched its untimed VM result before measurement. The reduction
object showed `fcmp` and `b.mi`, register moves for the two loop
values and direct loads for the poll. Its raw body made no calls or
stack accesses. These opt-in standalone results measure no change to
ordinary `--wpo` application performance.

Run on a little-endian AArch64 NANBOX64 build with Clang:

```sh
BENDER_BENCH_POLL_VIEW=1 make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
```

This command pins the machine C arm to callback polling even if the
shell enables the C poll view. The runner verifies each selected backend
and polling mode before timing.

The first AI-run [AArch64 loop comparison](../bench/results/wpo-machine-bd587c65c.csv)
at `bd587c65c` measured the cost of calling back into C to check interrupt
room on every backedge. The allocator spilled values live across those
calls. On macOS ARM64, the median milliseconds for 64 calls were:

| Kernel | Existing standalone C | Trained machine C | ARM64 | Trained ARM64 |
|---|---:|---:|---:|---:|
| Reduction | 4.83 | 5.13 | 10.09 | 10.02 |
| Midpoint integration | 7.17 | 6.05 | 9.79 | 9.81 |

Each backend ran separately over 12 blocks, alternating with VM execution.
All requested native calls hit and every block matched its VM checksum.
Changing block order using the profile did little to offset the cost of
the callback. These standalone measurements leave canonical scores unchanged.

Reproduce the four arms separately with a native executor build on an
AArch64 NANBOX64 host using Clang:

```sh
make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
BENDER_WPO_MACHINE_C=1 BENDER_WPO_MACHINE_TRAIN=1 make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
BENDER_WPO_MACHINE_ARM64_LOOPS=1 make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
BENDER_WPO_MACHINE_ARM64_LOOPS=1 BENDER_WPO_MACHINE_TRAIN=1 make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
```

### Stage 1 physical execution

The AI-run [live tier comparison](../bench/results/wpo-physical-4ea9afbe2.csv)
at `4ea9afbe2` on macOS ARM64 includes the boxed coordinator, argument
checks and entry guards. Installation and initial checks are outside the
timing window. The three arms ran in all six orders twice. The table gives
median milliseconds per block. Every requested native call hit.

| Case | Calls | VM | Existing standalone C | Candidate |
|---|---:|---:|---:|---:|
| Weighted sum | 16,384 | 3.26 | 6.90 | 7.74 |
| 22 live products | 16,384 | 4.78 | 7.48 | 7.84 |
| Reduction through a forwarding caller | 64 | 6.83 | 4.78 | 5.64 |

The first two candidates ran Bender-generated AArch64 instructions.
The allocator spilled ten values in the second case. The third candidate
used two separately lowered machine C bodies. All three took longer than
the previous standalone C path. The two short leaves also took longer
than the VM. These backends remain opt-in. This comparison does not
isolate instruction cost or change any scored benchmark.

A separate original-PC profile of the canonical JSON check found 990
dynamic string reads executed in the new WPO byte path. VM exits fell
from 2,950 to 1,873 and dispatches from 44,975 to 43,889. The coroutine
sieve still had 59,613 dispatches and zero native entries in both modes.

Use little-endian AArch64, NANBOX64, a system Clang compiler on macOS
or Linux and Python 3. Run separately:

```sh
make -j4 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-physical-arm64
make NATIVE_EXECUTORS=1 test-wpo-machine-c
make NATIVE_EXECUTORS=1 test-wpo-loop-array
make -s NATIVE_EXECUTORS=1 bench-wpo-physical
make NATIVE_EXECUTORS=1 test-wpo-sites ARGS="--all --extended"
```

### Stage 1 profile feedback

AI-run on macOS ARM64 at `06ed3d2be`. Each executable ran once per block,
in all six possible orders across six blocks. Training used N=1,000.
The timed runs used a different input, with profiling, JIT and incremental
compilation off. Each output matched the interpreter byte for byte, including
separate forced fallback checks. Times include process startup and writing
stdout to a file. These are unscored controls.

| Held-out workload | Native (ms) | Static production (ms) | Trained production (ms) | Accepted definitions | Emitted branch hints |
|---|---:|---:|---:|---:|---:|
| FASTA 700,000 | 915.10 | 735.62 | 743.36 | 9 | 6 |
| N-body 500,000 | 83.79 | 75.57 | 75.71 | 5 | 1 |

Static production uses `--production --no-pgo`. Profile feedback requires
the WPO scalar planner, so there is no independent PGO-only arm for this
path. The trained medians were slightly higher than static WPO on both rows.
The six blocks give no evidence of a further speedup from training.
[Samples and build hashes](../bench/results/wpo-feedback-06ed3d2be.json).

In a separate FASTA N=1,000 execution profile, WPO reduced VM dispatches
from 221,784 to 5,400 and exits from 16,604 to 737. The guarded indexed
tail return removed 8,000 exits in `select-char`. The caller needed a
second change to resume before a guarded core leaf call. Without it,
8,000 exits moved to `emit-random`. The two switches are
`BENDER_NATIVE_INDEX_TAIL` and `BENDER_NATIVE_LEAF_RESUME`. Each defaults
to the direct WPO pass setting; set either to `0` at build time to disable it.

The AI-run [standalone loop samples](../bench/results/wpo-machine-a139dc9ef.csv)
use the machine implementation at `a139dc9ef`. Each row times 64 calls
after warmup, paired with the VM over 12 blocks. Legacy, machine C and
trained machine C ran separately. Reduction medians were 4.55, 5.57 and
5.22 ms; midpoint integration medians were 7.08, 6.58 and 6.14 ms.
All native attempts hit. The opposite results on the two kernels are a
reason to keep machine C opt-in. The machine runs use host register allocation.

Run separately from a local executor-enabled build with Python 3.10+ and
Clang. Use a new `--out` directory for each comparison.

```sh
make NATIVE_EXECUTORS=1 bench-wpo-feedback ARGS="--out build/held-out"
make NATIVE_EXECUTORS=1 test-wpo-sites ARGS="--all --extended"
make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
BENDER_WPO_MACHINE_C=1 make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
BENDER_WPO_MACHINE_C=1 BENDER_WPO_MACHINE_TRAIN=1 make -s NATIVE_EXECUTORS=1 bench-wpo-semantic-loops
```

### Stage 1 linked AOT loops

The AI-run macOS ARM64 comparison at `561871994` timed 512 calls per
kernel after 64 warmup calls, cycling through inputs 19,937–20,000.
The Bender arms ran with JIT and time slicing off.
Each of the seven arms ran once per serial block, twice in each position
and twice immediately before every other arm across 14 blocks. Times are
in-process batch medians in milliseconds, including calls and checksum
accumulation. Build, startup and warmup are outside the timing window.
The trained machine build used 64 VM calls at nominal N=500.

| Kernel | Native, WPO off | Ordinary WPO | Machine | Trained machine | C | SBCL | Chez |
|---|---:|---:|---:|---:|---:|---:|---:|
| Reduction | 9.07 | 9.05 | 10.12 | 9.99 | 9.07 | 8.96 | 36.86 |
| Midpoint integration | 9.11 | 9.05 | 26.78 | 26.76 | 10.93 | 11.96 | 17.59 |
| Swap | 9.01 | 9.08 | 9.31 | 9.35 | 9.10 | 9.03 | 9.18 |

Every timed checksum matched the VM. Separate instrumented runs recorded
576 hits per kernel (64 warmup calls plus the same 512 calls used for
timing) and zero misses in both machine builds. Against ordinary WPO, both
machine builds won 0/14 reduction pairs and 0/14 midpoint pairs;
they won 1/14 and 2/14 swap pairs, respectively. `otool -tvV` showed nine
NaN bit checks and two division-by-zero checks per iteration in the
trained portable midpoint body (`_machine_fn_2`). Ordinary WPO's faster
midpoint executable had a separate loop strip. The disassembly describes
the generated code; the run did not isolate the cost of those checks.

The three kernels are unscored controls from one host, whose recorded
one-minute load was 3.83–3.85. A separate instrumentation probe before the
GC admission correction saw zero loop-machine attempts across all 14
canonical applications at check size with `BENDER_WPO_AOT_MACHINE=1`.
The canonical workloads and scores are unchanged; the results do not
support enabling the loop machine by default.
[Download all AOT loop samples, load, probes and build hashes](../bench/results/wpo-aot-loops-561871994.json).

#### Unboxed Booleans in portable machine C

The AI-run Apple Silicon comparison at `038e5765a` tested
`BENDER_WPO_MACHINE_PREDICATES=1`. With the closure already available,
one million calls passing a Boolean to a private child took **9.775 CPU ms**
boxed and **8.646 CPU ms** unboxed. The unboxed version won 12/12 alternating
rounds. That test excludes closure construction and VM dispatch.
[Download all 24 CPU samples](../bench/results/wpo-predicate-calls-038e5765a.csv).

For the three linked loops above, the runner used the same input sizes
and 18 balanced blocks with nine arms. These are medians in milliseconds
per 512-call batch. Each machine probe recorded 576 hits per kernel
and zero misses. Each trained image had five weighted sites per kernel.
Those are build counts; the hit counts refer to machine entry.

| Kernel | Native | WPO | Boxed | Unboxed | Trained boxed | Trained unboxed | C | SBCL | Chez |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Reduction | 9.4535 | 9.4450 | 10.1755 | 10.2345 | 10.2375 | 10.2925 | 9.4090 | 9.4050 | 38.1790 |
| Midpoint | 9.4625 | 9.4650 | 27.5505 | 27.4360 | 27.3825 | 27.5295 | 11.4565 | 12.4700 | 17.9480 |
| Swap | 9.4145 | 9.4340 | 9.5595 | 9.5150 | 9.4970 | 9.5550 | 9.4070 | 9.3755 | 9.3250 |

`otool -tvV` showed identical ARM64 instructions for each matched pair
of `_machine_fn_1`, `_machine_fn_2` and `_machine_fn_3` bodies (43, 98
and 42 instructions). This held with and without training. Unboxing won
10/18, 13/18 and 10/18 static pairs and 7/18, 6/18 and 5/18 trained
pairs in table order. Neither unboxed version beat ordinary WPO in any
reduction or midpoint block. The pass remains opt-in.
[Download all 486 linked samples](../bench/results/wpo-predicates-038e5765a.csv).

Reproduce on a Clang host with Python 3, SBCL and Chez Scheme:

```sh
make clean
make -j6 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-machine-predicates ARGS="250000 12"
make NATIVE_EXECUTORS=1 bench-wpo-aot-loops ARGS="--predicates --out ../predicate-loops"
python3 -B bench/wpo_predicate_report.py ../predicate-loops/results.json ../predicate-loops.csv
```

#### Physical AArch64 and NaN chaining follow-up

Two AI-run comparisons at `fb49580f0` on macOS 26.6.2 ARM64 added
untrained and trained physical AArch64 arms to the linked application.
In each run, nine arms ran in 18 serial blocks: each arm occupied each
position twice and immediately preceded each other arm twice. The timed
images had site instrumentation off. Each kernel timed 512 calls after
64 warmup calls, with JIT and time slicing off for Bender. The trained
builds used 64 VM calls at nominal N=500. The table gives in-process
batch medians in milliseconds, excluding build, startup and warmup.
Native without WPO, C, SBCL and Chez Scheme are also in the downloads.

| NaN chaining | Kernel | Ordinary WPO | Portable machine C | Trained portable C | Physical AArch64 | Trained physical AArch64 |
|---|---|---:|---:|---:|---:|---:|
| Off | Reduction | 9.04 | 9.98 | 10.04 | 24.04 | 24.14 |
| Off | Midpoint integration | 8.98 | 26.64 | 26.76 | 42.44 | 42.37 |
| Off | Swap | 9.01 | 9.31 | 9.31 | 21.75 | 21.59 |
| On | Reduction | 9.03 | 9.98 | 9.96 | 24.13 | 24.15 |
| On | Midpoint integration | 9.07 | 15.48 | 15.43 | 25.12 | 25.23 |
| On | Swap | 8.99 | 9.35 | 9.33 | 21.75 | 21.87 |

All timed checksums matched the VM in both runs. In separate instrumented
images, each of the four machine arms recorded 576 hits and zero misses
per kernel. The runner checked the linked calls to the physical poll-view
assembly in the timed and probe AArch64 images.

Ordinary WPO had lower medians than both machine backends, with or without
training, for every kernel in both runs. All four machine arms won 0/18
same-block pairs against WPO for reduction and midpoint. For swap, the
untrained and trained portable arms won 2/18 and 2/18 with chaining off,
and 3/18 and 2/18 with it on; both physical arms won 0/18 in either run.
Midpoint machine medians were lower in the chaining-on run, but the toggle
was measured in separate runs, not paired within blocks. Recorded
one-minute load was 2.65–2.71 with chaining off and 3.80–4.04 with it on.
The comparison does not isolate the cost of the NaN checks. These three
kernels are unscored controls from one host and do not support default
enablement of either machine backend.

[Download the chaining-off results](../bench/results/wpo-aot-arm-fb49580f0.json) ·
[Download the chaining-on results](../bench/results/wpo-aot-nan-fb49580f0.json).
Both downloads include the full arm order, timings, load, checksums,
probe counts and build identities.

To rerun, use a fresh checkout of `fb49580f0` on AArch64 macOS or Linux with Clang,
Python 3.10+, SBCL, Chez Scheme and an AArch64-capable `objdump` or
`llvm-objdump`. From that checkout's root, use a fresh output directory
for each run:

```sh
make -j6 NATIVE_EXECUTORS=1 all
python3 bench/wpo_aot_loops.py --arm64 --out build/arm-fb49580f0
python3 bench/wpo_aot_loops.py --arm64 --nan-chain --out build/nan-fb49580f0
```

#### Optimized physical AArch64 follow-up

The AI-run comparison at `24819837c` used the same nine arms and 18
balanced serial blocks on macOS 26.6.2 ARM64. NaN chaining was on for
both machine backends. The two physical arms also used compact AArch64
instruction selection (`--fast`) and raw copy propagation before register
allocation (`--copies`). Each in-process batch timed 512 calls after
64 warmup calls, cycling through N=19,937–20,000. The trained builds used
64 VM calls at nominal N=500. Bender ran with JIT and time slicing off.
Build, startup and warmup were outside the timing window.

| Kernel | Native, WPO off | Ordinary WPO | Portable machine C | Trained portable C | Optimized AArch64 | Trained optimized AArch64 | C | SBCL | Chez |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Reduction | 8.97 | 8.96 | 9.97 | 9.93 | 15.07 | 15.02 | 8.88 | 8.87 | 36.37 |
| Midpoint integration | 8.94 | 8.98 | 15.39 | 15.42 | 22.41 | 22.44 | 10.82 | 11.85 | 17.49 |
| Swap | 8.91 | 8.94 | 9.28 | 9.24 | 15.01 | 14.93 | 8.90 | 8.91 | 9.09 |

The table gives medians in milliseconds. All timed checksums matched the
VM bit for bit, and the VM checksum for each kernel was identical to the
earlier chaining-on run. Forced fallback also matched the VM. Separate
instrumented images recorded 576 hits and zero misses per kernel in all
four machine arms. Each optimized physical arm lost all 18 same-block
pairs to ordinary WPO and to its corresponding portable C arm for every
kernel. Its medians were roughly 1.7× WPO's for reduction and swap and
2.5× for midpoint. Training made little difference to those medians.

Compared with the earlier [chaining-on run](../bench/results/wpo-aot-nan-fb49580f0.json),
the physical medians were about 38% lower for reduction, 11% for midpoint
and 31–32% for swap. The runs used different revisions and were not
paired; one-minute load at block boundaries was 2.68–3.35 here versus
3.80–4.04 earlier. The comparison cannot isolate the effect of either
optimization. These three unscored controls do not support enabling the
physical backend by default.

The [optimized-run receipt](../bench/results/wpo-aot-fast-24819837c.json)
includes all samples, checksums, load readings, build hashes and
`linked_arm64` call targets in the timed and probe images. Their entry
instructions show direct `fmov` from `xzr` for zero rather than moving zero
through `x16` as in the earlier receipt. Swap also loads `1.0` and `2.0`
with immediate `fmov`, and reduction and midpoint branch directly on
`fcmp` flags with `b.pl`. Disassembling the linked timed midpoint body
also shows `fcmp` against `#0.0` followed by `b.eq` for division by zero,
and `fcmp` of a raw result against itself followed by `b.vs` for NaN.
The instructions confirm selection in the linked code; the timings
do not measure the cost of individual instructions.

To rerun, use the same prerequisites as above in a fresh checkout of
`24819837c`, with a fresh output directory:

```sh
make -j6 NATIVE_EXECUTORS=1 all
python3 bench/wpo_aot_loops.py --arm64 --nan-chain --fast --copies --out build/fast-24819837c
```

### Machine strips and helpers on applications

The AI-run linked Bender AOT comparison at
`a3d67422b64f531f6604781d0b5be9b0961fda48` used three Benchmarks Game
sources on macOS 26.6.2 ARM64 with one worker. The on arm enables machine
arithmetic in unboxed loop strips and guarded helpers together. Both arms
keep ordinary loop strips enabled. Each workload ran in eight serial pairs
at its larger held-out input, alternating which arm ran first.
Fresh-process wall time includes startup and output capture and excludes
compilation. The JIT-disabled VM matched the canonical check fixtures.
All linked outputs matched the VM byte for byte, including both arms in
forced-deoptimization checks with continuations disabled at both sizes.

| Workload | Held-out N | Off median (ms) | On median (ms) | Median paired on/off | On wins |
|---|---:|---:|---:|---:|---:|
| N-body | 900,000 | 132.39 | 132.89 | 1.0068 | 2/8 |
| Mandelbrot | 1,536 | 217.81 | 219.20 | 0.9951 | 5/8 |
| Spectral norm | 1,792 | 144.43 | 144.38 | 0.9985 | 5/8 |

The paired column takes the median of the eight within-pair on/off
ratios; below 1 means on was faster. The geometric mean of those three
paired medians was 1.0001. Dividing the arm medians instead gives a
geometric mean of 1.0033. The distinction is visible in Mandelbrot:
the on arm had the higher per-arm median (1.0064× off), even
though it was faster in five pairs and its median paired ratio was 0.9951.

Separate instrumented builds had the same selection plans as the timed
builds. The held-out probes validated these events against the selected
definitions and original bytecode PCs:

| Workload | `strip_ops` | `helper_ops` | `helper_returns` |
|---|---:|---:|---:|
| N-body | 261,000,030 | 0 | 0 |
| Mandelbrot | 0 | 575,829,200 | 2,359,296 |
| Spectral norm | 256,908,288 | 0 | 0 |

N-body's strip events came from `advance` and `offset-momentum`;
spectral norm's came from `Au`, `Atu` and `main`. Mandelbrot's helper
arithmetic and returns came from `mandel-iter`, with returns at its
original `JOP_RETURN` (PC 22). `helper_ops` includes arithmetic in helper
attempts that may later fall back. `helper_returns` counts successful
helper returns after executing machine arithmetic; the caller can
still decline. The off probes recorded zero for all three counters.

The recorded one-minute load ranged from 3.19 to 3.91 at pair boundaries.
Eight pairs per workload on one host with sub-percent median paired
differences do not establish a repeatable speedup. Toggling both switches
together cannot isolate their effects. This unscored comparison has no
cross-runtime peers or Game scores and provides no basis for changing the
defaults.
[Download the samples, probe counts, load readings and build hashes](../bench/results/wpo-machine-large-a3d67422b.json).

The [earlier AI-run comparison at `1ba4f6a5d`](../bench/results/wpo-machine-strips-1ba4f6a5d.json)
used smaller inputs and yielded a paired geometric mean of 1.0028. That
revision did not count helper returns separately and allowed the C
compiler to discard helper arithmetic whose result was overwritten.
The current build retains that arithmetic for its floating-point effects.
Stdout checks alone cannot detect a missing floating-point exception flag.

To rerun, use a fresh checkout of the measured revision on ARM64 macOS
with Clang, Python 3.10+, native executors and a fresh output directory. The
runner builds both arms with `--production --no-pgo --no-jit --no-incremental`
and keeps ordinary loop strips on (`BENDER_NATIVE_LOOP_STRIP=1`).
It sets `BENDER_WPO_AOT_STRIPS` and `BENDER_WPO_AOT_HELPERS` together to `0`
or `1`, with `BENDER_WPO_SITES=0` for timing and `1` for separate probes.
The fallback checks use `BENDER_NATIVE_FORCE_DEOPT=1` and
`BENDER_NATIVE_NO_CONTINUATION=1`.

```sh
make NATIVE_EXECUTORS=1 bench-wpo-machine-strips ARGS="--large --out build/strips-large-a3d67422b"
```

### Guarded loop arithmetic at 05d795ddf

An AI-run qualification of Bender `05d795ddf6ed216ad4e0b4938cd686571070b227`
on macOS 26.6.2 ARM64 compared guarded binary64 spans with ordinary WPO.
At the smaller check inputs, Fannkuch executed its span. N-body and
spectral norm emitted spans but registered **zero attempts with ordinary
loop strips enabled**. Both executed spans in the separate boxed controls.
None of the three workloads had a lower median with the loop-number
switches enabled. This is an unscored comparison.

| Workload and timed input | Native | WPO | WPO + loop numbers | Full write | Full write + loop numbers | C | SBCL | Chez | WPO + loop numbers wins vs. WPO |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Fannkuch 9 | 66.680 | 66.529 | 68.267 | 49.080 | 50.999 | 19.313 | 35.585 | 84.133 | 0/8 |
| N-body 300,000 | 59.765 | 55.256 | 55.789 | — | — | 18.491 | 34.032 | 178.376 | 3/6 |
| Spectral norm 800 | 38.574 | 38.111 | 38.882 | — | — | 27.633 | 52.150 | 202.989 | 2/6 |

Values are median elapsed milliseconds; lower is better. The medians of
the within-block loop-number/WPO ratios were 1.0276, 1.0037 and 1.0109
respectively. In Fannkuch, adding loop numbers to signed full write lost all
eight blocks (median paired ratio 1.0467). The signed full-write arms both
also enabled shared global arrays and signed array lengths. The fastest
Bender arm in that row was full write with the loop-number switches off.

**Timing conditions.** The runner used a native-executor build, disabled JIT
and automatic PGO, and set a single Bender worker with timeslicing disabled.
`native` uses native AOT with the runner's WPO passes disabled; `wpo`
enables the WPO pass set. `loops` changes three switches together:
`BENDER_WPO_LOCAL_NUMBERS`, `BENDER_WPO_AOT_LOCAL_NUMBERS` and
`BENDER_WPO_LOOP_NUMBERS`. Ordinary loop strips remain enabled for timing.
C used `-O3 -fno-fast-math -ffp-contract=off`. SBCL starts a fresh process
and loads a previously compiled FASL; Chez runs its source port with
`--script`. These peers are different ports measured as launched processes.
The run did not record their versions or the C compiler version.

Wall time includes process startup and captured stdout and stderr.
Compilation is outside the timed interval. One initial launch per arm is
retained as a warmup and excluded from the medians. There were eight
serial blocks for Fannkuch and six each for N-body and spectral norm;
each arm occupied each position once per workload. One-minute load at
block boundaries ranged from 2.31 to 2.49. The runner matched VM stdout
byte for byte for all warmup and timed launches and for the probes below.
It also matched the JIT-disabled VM's small outputs to the tracked check
fixtures. This short single-host series cannot isolate a switch or establish
a repeatable speedup, a general slowdown, or a peer ranking. N-body, for
example, had individual WPO and loop-number samples as high as 79.35 and
93.97 ms.

**Span execution.** These probes used separate, instrumented executables
at check sizes. "Boxed" disables ordinary loop strips
(`BENDER_NATIVE_LOOP_STRIP=0`), retaining the guarded span hooks in the
boxed executor. Forced mode uses `BENDER_NATIVE_FORCE_DEOPT=1`. Each
triple below is **hits / misses / arithmetic**; arithmetic sums successful
span hits times their bytecode width (`resume PC − start PC`).

| Workload and check input | Emitted spans | Ordinary | Ordinary, forced | Boxed | Boxed, forced |
|---|---:|---:|---:|---:|---:|
| Fannkuch 7 | 1 | 5,040 / 0 / 10,080 | 0 / 5,040 / 0 | — | — |
| N-body 1,000 | 18 | 0 / 0 / 0 | 0 / 80,060 / 0 | 95,015 / 0 / 290,030 | 0 / 95,075 / 0 |
| Spectral norm 100 | 4 | 0 / 0 / 0 | 0 / 400,000 / 0 | 400,200 / 0 / 800,400 | 0 / 400,200 / 0 |

Fannkuch hit `fannkuch-core` at PC 24 and resumed at PC 26. The boxed
N-body hits came from `advance` and `offset-momentum`; `energy` recorded
60 misses only in each forced probe. Boxed spectral norm hit spans in `Au`,
`Atu` and `main`. The ordinary small-input results show the N-body and
spectral norm hooks were skipped; their existing strip paths can execute
ahead of those hooks. The forced rows demonstrate rejection on the paths
they reached; changing the fallback path can expose additional sites.
The boxed probes establish execution with that configuration at check
size. No boxed timings or span counters for the timed inputs were collected.

**Static coverage.** A separate native-C census of nine Game and five
extended applications found no local spans with the three switches off.
With them on, it found the 1, 18 and 4 guarded spans above, plus 18 and 4
in extended N-body and extended spectral norm. The other nine applications
emitted none. The census emits C without linking or running the applications;
its span counts do not measure execution.

[Download all 156 elapsed samples, including 20 warmups](../bench/results/wpo-loop-numbers-05d795ddf.csv).
The local archive `Benchmark-results/bender-loop-numbers-05d795ddf.zip` has
SHA-256 `0667605adb3c4d4b9c056a337749fbac476f92a206875d55119531dd01fa108f`.
The AI-authored converter checks that digest, the receipt, both censuses,
emitted C and counters offline, then writes the CSV.
Use Python 3.10+ from this repository with the measured source files.
No Bender build or peer runtimes are needed to regenerate the CSV:

```sh
python3 -B bench/wpo_loop_report.py \
  --verify /path/to/Benchmark-results/bender-loop-numbers-05d795ddf.zip \
  --csv /path/to/wpo-loop-numbers-05d795ddf.csv
```

Use `--verify` without `--csv` to check only. An extracted capture root
containing `apps/`, `baseline/` and `panel/` can also be checked for
consistency. Offline verification cannot repeat the runner's stdout checks
for each launched process because the capture retains the VM output files,
not each process's stdout. The [archive digest and rerun commands](internals/wpo-spec-progress.md#guarded-loop-arithmetic)
record the source evidence.

### Guarded arithmetic inside raw loop strips at 2a0beccff

The AI-run `bench/wpo_loop_numbers.py --strips` capture at Bender
`2a0beccff41c598cf1097301d619cb69b23904da` on macOS 26.6.2 ARM64 put
SSA-planned arithmetic into the existing raw ARM64 loop strips.
The `loops` arm enables `BENDER_WPO_LOCAL_NUMBERS`, `BENDER_WPO_LOOP_NUMBERS`
and `BENDER_WPO_LOCAL_STRIPS`. Boxed span hooks
(`BENDER_WPO_AOT_LOCAL_NUMBERS`) are off throughout. The separate static
censuses in the archive use the boxed-span settings from the earlier
experiment and do not measure raw strip execution.

| Workload and timed input | Native | WPO | WPO + strips | Full write | Full write + strips | C | SBCL | Chez | Strips wins vs. WPO |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Fannkuch 9 | 67.575 | 67.261 | 67.352 | 49.548 | 49.406 | 19.439 | 36.632 | 83.546 | 4/8 |
| N-body 300,000 | 59.492 | 54.120 | 54.762 | — | — | 18.333 | 33.916 | 177.602 | 1/6 |
| Spectral norm 800 | 38.028 | 37.554 | 37.392 | — | — | 27.030 | 49.839 | 197.432 | 3/6 |

Values are median elapsed milliseconds. N-body slowed down despite
executing the strips; the median within-block strips/WPO ratio was
**1.0122**. Spectral norm's 0.163 ms lower median came with a paired ratio
of **1.0017** and an even split of block wins. Fannkuch selected no strips
and its two ordinary WPO arms had byte-identical generated native C.
The two full-write arms also had byte-identical generated native C; their
timing difference measures run variation with no strip selection. This
short single-host capture supplies no repeatable speedup or benchmark score.

Timing includes process startup and captured output. The runner used one
Bender worker, disabled JIT, automatic PGO and timeslicing, and excluded
compilation and one warmup per arm from the medians. Runs were serial, with
each arm taking each position once over eight blocks for Fannkuch and six
each for N-body and spectral norm. One-minute load ranged from 2.02 to 2.16.
C used `-O3 -fno-fast-math -ffp-contract=off`; SBCL loaded a precompiled
FASL and Chez ran its source port. The runner matched every launch and
probe to VM stdout, and checked the small VM outputs against tracked
fixtures. Compiler and peer versions beyond Bender's were not recorded.

**Execution and linked code.** The probe and timed strip builds selected
the same plans. The operation counts below come from separate instrumented
executables, at the original arithmetic bytecode PCs. The linked counts
sum static ARM64 instructions in the `_nxls_` symbols (including
variants), from `apps/*/{wpo,loops}.disassembly` in the archive.

| Workload | Check / timed input | Emitted strip fragments | Check ops | Forced check ops | Large ops | Linked strip symbols | Linked instructions, WPO → strips |
|---|---:|---:|---:|---:|---:|---:|---:|
| Fannkuch | 7 / 9 | 0 | 0 | 0 | 0 | 18 | 9,719 → 9,719 |
| N-body | 1,000 / 300,000 | 102 | 290,030 | 30,030 | 87,000,030 | 22 | 24,524 → 24,199 |
| Spectral norm | 100 / 800 | 18 | 800,400 | 400 | 51,203,200 | 15 | 8,901 → 9,014 |

`BENDER_NATIVE_FORCE_DEOPT=1` forces inline guards; raw strips can still
run. Forced N-body retained 30,000 ops in `advance` and 30 in
`offset-momentum`; forced spectral norm retained 400 in `main` and none
in `Au` or `Atu`. The forced probes checked output parity with that mix
of paths. They do not establish that all raw strips deoptimized. There
were no forced probes at the timed inputs. Linked instruction counts
describe code size, not dynamically executed instructions.

[Download all 156 elapsed samples, including 20 warmups](../bench/results/wpo-loop-strips-2a0beccff.csv).
The local archive `Benchmark-results/bender-strip-execution-2a0beccff.zip`
contains 486 files and has SHA-256
`ba523379d19b1f4bf8afed8ba7c0d2625a950ab852e9392881f41aeb311d6b68`.
The strip qualification and application runs passed. A separate linked
full-write test failed at a late floating-point replay assertion on the
archived revision; `f9dd217f1` corrected the test. The archived
measurements are from `2a0beccff`.

Use Python 3.10+ from this repository to verify the archive digest,
build identity, fixtures, counters, linked counts and timings, and to
regenerate the CSV with the AI-authored converter:

```sh
python3 -B bench/wpo_loop_report.py --strips \
  --verify /path/to/Benchmark-results/bender-strip-execution-2a0beccff.zip \
  --csv /path/to/wpo-loop-strips-2a0beccff.csv
python3 -B bench/test_wpo_loop_report.py
```

Omit `--csv` to verify only. An extracted archive root can also be
checked for internal consistency. Offline verification reads the VM
outputs but cannot repeat the runner's per-launch parity checks, since
the launched processes' individual stdout files were not retained.

### Stage 1 held-out feedback follow-up

A separate AI-run comparison at `561871994` used the same three arms as
the earlier held-out study: native without WPO, static production WPO,
and trained production WPO. Training used N=1,000. Each held-out
application ran in all six arm orders, with startup and stdout writes
included. Every timed output and each forced fallback preflight matched
the interpreter.

| Held-out workload | Native (ms) | Static (ms) | Trained (ms) | Trained wins vs. static | Accepted definitions | Branch hints |
|---|---:|---:|---:|---:|---:|---:|
| FASTA 700,000 | 936.57 | 756.61 | 743.95 | 5/6 | 9 | 6 |
| N-body 500,000 | 87.12 | 79.36 | 79.08 | 4/6 | 5 | 1 |

Both WPO arms beat native in all six paired blocks for each application.
The trained medians were 1.7% and 0.35% lower than static, respectively.
These small differences come from six blocks per application on one host
without recorded load for this run; they do not establish a repeatable
training benefit or qualify the loop machine. These comparisons are unscored.
[Download all feedback samples, output and build hashes](../bench/results/wpo-feedback-561871994.json).

To rerun the two comparisons at the measured revision, use a Clang host
with native executors and Python 3.10+; the loop comparison also needs
SBCL and Chez Scheme. Use fresh output directories:

```sh
make NATIVE_EXECUTORS=1 bench-wpo-aot-loops ARGS="--out build/aot-loops"
make NATIVE_EXECUTORS=1 bench-wpo-feedback ARGS="--out build/held-out"
```

### Serial panel at 6a754c702

The AI-run macOS ARM64 comparison accepted all 84 Native, WPO and C
cells. Each cell is the median of five samples. **19 of 28** WPO medians
fell relative to Native, eight rose and one tied. Fifteen fell by more
than 1% and four by more than 5%. WPO beat C on three rows.

| Suite | Faster | Slower | Tied | WPO change vs. Native | WPO time / C time |
|---|---:|---:|---:|---:|---:|
| Warm microbenchmarks | 4 | 3 | 1 | −0.08% | 1.32 |
| Extended | 11 | 0 | 0 | −3.04% | 3.62 |
| Benchmarks Game | 4 | 5 | 0 | −3.48% | 2.35 |
| All 28 | 19 | 8 | 1 | −2.34% | 2.36 |

The last two columns use geometric means. In Game, FASTA fell from
953.73 to 792.32 ms and N-body from 833.37 to 733.50 ms. Spectral norm
had the largest absolute regression, from 1,320.84 to 1,342.25 ms.
Game load warnings affected 31 of 45 Native and 22 of 45 WPO blocks.
The timings include those blocks. The earlier `cfd899cfe` panel had
22 faster medians and a 2.16% geometric-mean reduction. Neither panel
controls for host drift between releases.

The seven requested passes exclude the separate integer write,
counted transfer and mixed length experiments. The 28-workload panel
uses in-process timing for the warm rows and whole-process timing
elsewhere. It covers fewer rows than the historical 35-row target.

[Download all medians, samples and Game load flags](../bench/results/wpo-panel-6a754c702.csv).
The local archive `Benchmark-results/bender-28-ms-6a754c702.zip`
contains the original run reports and compiler hashes. Running the
reducer on the extracted archive reproduced the CSV byte for byte.
Archive SHA-256: `6a7796c8a527b8f4377ff52f4963416621a1a4541acdca220a55c0647be34182`.

### Rechecking the 28-workload Native and WPO comparison

Use a clean checkout on macOS ARM64 with Apple Clang and Python 3,
and a fresh output directory outside the checkout. Run each command
after the previous one finishes:

```sh
out=$(mktemp -d ../wpo-panel.XXXXXXXX)
out=$(cd "$out" && pwd)
make clean
make -j6 NATIVE_EXECUTORS=1 all
common="--no-build-bender --blocks 5 --jobs 1"
make -s NATIVE_EXECUTORS=1 bench ARGS="$common --suites eight-row --out $out/micro-off --arms bender-aot-native,c"
make -s NATIVE_EXECUTORS=1 bench ARGS="$common --suites eight-row --out $out/micro-on --arms bender-aot-native --wpo"
make -s NATIVE_EXECUTORS=1 bench ARGS="$common --suites extended,game --out $out/panel-off --arms bender-aot-native,c"
make -s NATIVE_EXECUTORS=1 bench ARGS="$common --suites extended,game --out $out/panel-on --arms bender-aot-native --wpo"
python3 -B bench/wpo_panel.py "$out" "$out/comparison.csv"
```

The AI-authored reducer checks the four configurations and recomputes
the accepted timings from `panel/results.json` and `game/results.json`.
It compares five-sample medians by suite and workload. For Game it
keeps the first attempt of each block, including load warnings, and
checks that both modes used the same output oracle. Missing timings
stay unscored. The reported ratio is the geometric mean of matched
elapsed-time ratios. These sequential runs can include host drift.
They do not count paired wins or establish which passes executed.
The historical 35-row target has different coverage.

### Serial panel at 31b2bb9d1

The AI-run [five-block panel](../bench/results/wpo-panel-31b2bb9d1.csv)
predates the profile feedback experiments. Each ratio is the geometric mean of
Bender Native elapsed time divided by the named peer's elapsed time, on
their matched rows only. Each cell gives WPO off → on, with the number
of matched workloads in parentheses. Lower is faster.

| Suite | C | SBCL | Chez |
|---|---:|---:|---:|
| Warm microbenchmarks | 1.31 → 1.29 (8) | 0.36 → 0.35 (8) | 0.39 → 0.39 (8) |
| Extended | 3.79 → 3.67 (11) | 2.27 → 2.20 (9) | No matched ports |
| Benchmarks Game | 2.26 → 2.25 (9) | 2.11 → 2.10 (9) | 0.80 → 0.78 (5) |

One worker ran each suite. Warm elapsed time fell 1.77% and then rose
0.37% in reverse order. Extended elapsed time fell 3.10%; Game fell
0.51% under contention. All nine Game comparisons had load warnings.
The [alternating Game pairs](../bench/results/wpo-repeat-31b2bb9d1.json)
also encountered contention; pair −1 is warmup. The initial
reverse-complement slowdown did not reproduce. The supplemental Go LRU
run used `orderedmap` v1.8.0 and had a 1,751.83 ms median. The original
missing-module failure remains in the panel. Missing ports, unavailable
Natalie and ClojureNative executables and build failures are unscored.

### Serial follow-up: recursive regressions

On 28 December 2026 the AI-run serial comparison used one compiler
(`8ee304cd7`, Apple M2 Pro) with five samples per configuration, first
with the seven experimental passes disabled and then enabled. Both arms
accepted the same 41 of 80 rows. Elapsed time fell on 31 and rose on 10.
The geometric mean of enabled / disabled median times **increased 7.77%**.

| Suite | Matched | Elapsed time change |
|---|---:|---:|
| Warm microbenchmarks | 8 | +7.70% |
| Extended | 11 | −2.02% |
| Benchmarks Game | 9 | +1.19% |
| Startup, primes and Fibonacci | 5 | +35.22% |
| Stalin | 8 | +14.52% |

| Workload | Native WPO off (ms) | Native WPO on (ms) |
|---|---:|---:|
| Warm Fibonacci | 0.033 | 0.089 |
| Fibonacci, one worker | 105.85 | 283.50 |
| Fibonacci, twelve workers | 22.85 | 46.30 |
| Tak | 534.82 | 1623.10 |
| FASTA | 951.65 | 1111.51 |

The four recursive rows selected a different recursive executor. The
[later comparison](#stage-1-recursion) covers three of them. Serial scheduling still encountered
load: 45/45 original Game blocks were flagged with WPO off and 15/45 with
it on. The arms ran in fixed order; small differences are inconclusive.
Neither experiment establishes an overall speedup. These runs measured
only Bender Native, so no same-run C, SBCL or Chez ratios are available.

[WPO off](../bench/results/wpo-serial-8ee304cd7/off.csv) ·
[WPO on](../bench/results/wpo-serial-8ee304cd7/on.csv) ·
[Per-workload changes](../bench/results/wpo-serial-8ee304cd7/comparison.csv)

### Earlier four-worker comparison

On 28 December 2026 the AI-run comparison used four workers on an Apple
M2 Pro, five samples per cell and the same Bender Native binary in both
runs. The runner started at `5d46eba68`; the existing compiler reported
`1.0.0-ff42a1dc0`. WPO ran first. The bounds fixture emitted six guards
with WPO enabled and zero with it disabled.

**System load differed substantially.** Across 45 original Game blocks,
the median one-minute load average at block start was 4.35 with WPO enabled
and 16.65 with it disabled. These results cannot establish a WPO speedup.
The table shows the geometric mean of enabled / disabled median elapsed
times as a percentage change. Negative values mean lower elapsed time.

| Suite | Matched | Elapsed time change |
|---|---:|---:|
| Warm microbenchmarks | 8 | +12.84% |
| Extended | 11 | −42.07% |
| Benchmarks Game | 9 | −55.74% |
| Startup, primes and Fibonacci | 5 | −29.71% |
| Stalin | 8 | +2.02% |
| All matched workloads | 41 | −28.89% |

Of 80 catalog rows, 37 lacked a native port and two lacked an output
oracle. The [per-workload comparison](../bench/results/wpo-screen-5d46eba68/comparison.csv)
retains unscored rows. Repeat both configurations with `--jobs 1` on a
quiet machine before drawing conclusions about individual regressions or gains.

## Pre-WPO baseline

On 27–28 December 2026, the AI-run baseline measured `db4b19936` on an
Apple M2 Pro running macOS ARM64. Bender Native used ahead-of-time
compilation with runtime JIT and automatic PGO disabled. These 33 completed
workloads exclude the Stalin suite. They establish a reference before the
new WPO passes; they do not measure the effect of enabling them.

Numbers are **median milliseconds across five runs**, rounded for display.
Lower is better. A dash means no accepted timing. The
[sample file](../bench/results/baseline-db4b19936/samples.csv) includes
all 587 accepted workload/mode combinations across the broader panel.
The tables focus on the eight daily development modes. Ratios use the
geometric mean of per-workload Bender Native / C medians at full precision.
Library choices and implementations differ across languages.

### Warm microbenchmarks

**Bender Native / C: 1.31×** across eight rows. Each process reports its
best in-process repetition. Launch and offline compilation are excluded.

| Workload | Bender Native | C | Rust | Julia | Go | SBCL | Zig | LuaJIT |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Fibonacci | 0.032 | 0.01843 | 0.01783 | 0.02425 | 0.02175 | 0.039 | 0.01853 | 0.041 |
| Parse integers | 0.066 | 0.05787 | 0.03132 | 0.04308 | 0.04942 | 0.086 | 0.05608 | 0.059 |
| Mandelbrot | 0.047 | 0.03815 | 0.03829 | 0.03996 | 0.04208 | 0.047 | 0.03791 | 0.071 |
| Quicksort | 0.356 | 0.242 | 0.2491 | 0.2549 | 0.2679 | 0.318 | 0.2449 | 0.34 |
| Pi sum | 4.369 | 4.478 | 4.459 | 4.282 | 4.354 | 4.282 | 4.275 | 4.338 |
| Matrix statistics | 3.861 | 2.152 | 2.629 | 3.18 | 4.278 | 139.7 | 1.908 | 4.592 |
| Matrix multiply | 90.4 | 40.88 | 41.82 | 39.81 | 44.65 | 5931 | 41.9 | 44.4 |
| Print to file | 5.037 | 8.051 | 2.704 | 5.589 | 7.35 | 6.188 | 8.052 | 4.977 |

### Extended and startup workloads

These whole-process timings include startup and exclude offline builds.
**Bender Native / C: 3.74×** for the first eleven rows and **2.35×** for
the five startup, primes and Fibonacci rows. The suffixes on primes and
Fibonacci identify the requested worker counts.

| Workload | Bender Native | C | Rust | Julia | Go | SBCL | Zig | LuaJIT |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Binary trees | 734.5 | 237.5 | 312.7 | 583.1 | 301.1 | 396.2 | 301.9 | 532.4 |
| Merkle trees | 938.7 | 323.7 | 324.3 | 681.9 | 482.3 | 226.4 | 297.5 | 2267 |
| N-body | 1238 | 335.9 | 249.7 | 1090 | 543.2 | 477.1 | 200.8 | 661.1 |
| Spectral norm | 360.5 | 288 | 285.4 | 866.8 | 293.5 | — | 286.7 | 349.2 |
| Fannkuch redux | 620 | 174 | 151.5 | 799.3 | 47.89 | — | 202.7 | 286.1 |
| Nsieve | 580.4 | 243 | 259 | 757.8 | 259.4 | 904 | 249.5 | 1052 |
| LRU | 4449 | 336.5 | 545.1 | 1121 | — | 1058 | 200.3 | 8632 |
| Coroutine prime sieve | 189.1 | 15.07 | 219.4 | 31,250 | 127.3 | 40.27 | 16.78 | 63.61 |
| JSON serialization | 772.4 | 211 | 108.2 | 1131 | 101.9 | 325.9 | 200.6 | 487.8 |
| SHA-256 | 1258 | 199.7 | 211.2 | 873.1 | 200.4 | 410.6 | 186.4 | 279.9 |
| OpenSimplex | 334 | 225.9 | 212 | 925.7 | 199.5 | 450 | 210.2 | 288.5 |
| Hello | 13.53 | 3.175 | 3.752 | 90.87 | 6.941 | — | — | — |
| Primes-1 | 151.2 | 79.7 | 87.12 | 310.7 | 69.07 | — | — | — |
| Primes-12 | 33.45 | 14.6 | 16.11 | 388.1 | 15.23 | — | — | — |
| Fibonacci-1 | 104.9 | 60.59 | 59.53 | 315.8 | 69.02 | — | — | — |
| Fibonacci-12 | 25.5 | 11.49 | 10.38 | 375.8 | 16.5 | — | — | — |

### Benchmarks Game

**All 45 original timed blocks were load-flagged.** The preliminary
Bender Native / C ratio was **2.39×**. Each median uses the original five
whole-process attempts with verified output. Retries and warm-ups are
excluded. Small differences such as reverse complement are inconclusive.

| Workload | Bender Native | C | Rust | Julia | Go | SBCL | Zig | LuaJIT |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| FASTA | 947.4 | 130.3 | 133.5 | 1313 | — | 132.3 | — | — |
| Binary trees | 734.7 | 243.4 | 294.3 | 514.8 | — | 129.7 | — | 781.6 |
| Mandelbrot | 296.7 | 189.1 | 185.7 | 675.7 | — | 237.6 | — | 460.4 |
| Reverse complement | 186.1 | 188.6 | 21.36 | 297.7 | — | 79.08 | — | — |
| K-nucleotide | 1604 | 239 | 242.9 | 1344 | — | 2033 | — | — |
| Regex redux | 1114 | 1378 | 297.6 | 680.7 | — | 625.4 | — | — |
| N-body | 823.6 | 236.3 | 238.6 | 1054 | — | 293.4 | — | 463.5 |
| Spectral norm | 1334 | 1110 | 1117 | 1800 | — | 1531 | — | 1226 |
| Fannkuch | 619.3 | 189.1 | 188.3 | 767 | — | 239.4 | — | 341.3 |

## Per-program JIT, AOT, and language results

The complete per-program milliseconds are here, not only the suite totals:

- [Warm CPU micros: each of the eight programs](../bench/results/cpu-refresh-ccdb102e0/README.md#warm-micros)
- [Extended workloads: all eleven programs](../bench/results/cpu-refresh-ccdb102e0/README.md#extended)
- [Benchmarks Game: all nine programs](../bench/results/cpu-refresh-ccdb102e0/README.md#benchmarks-game)
- [Apple matrix: CPU, Metal, MPS, first call, and transfers](../bench/results/cpu-refresh-ccdb102e0/README.md#apple-matrix-hardware)

Each CPU row lists source with the opt-in loop JIT, source with it off,
native AOT, Julia, C, Rust, and SBCL where available. The parentheses in
peer cells are the JIT-minus-peer difference. The Game timings are
**load-flagged**, and stock ports can do different work; consult the
[method and comparability notes](../bench/results/cpu-refresh-ccdb102e0/NOTES.md)
before interpreting a difference.

## First call versus warm execution

This is a **separate**, matched two-workload test on an Apple M2 Pro,
not the stock multilingual panel above. Eight rotated fresh-process
launches per arm; times are medians in milliseconds. All outputs matched.
The host was not qualified as quiet. AOT build time is excluded.

| Workload | Mode | Launch to ready | First call | Launch to first result | Warm call |
|---|---|---:|---:|---:|---:|
| Pi sum | Bender VM | 7.839 | 45.937 | 54.019 | 45.917 |
| Pi sum | Bender loop JIT | 8.325 | 5.391 | 13.774 | 5.332 |
| Pi sum | Bender native AOT | 8.416 | 4.522 | 13.017 | 4.606 |
| Pi sum | Julia | 97.333 | 8.439 | 155.249 | 4.583 |
| Scalar Mandelbrot | Bender VM | 7.903 | 0.381 | 8.384 | 0.379 |
| Scalar Mandelbrot | Bender loop JIT | 8.210 | 0.126 | 8.439 | 0.100 |
| Scalar Mandelbrot | Bender native AOT | 8.378 | 0.055 | 8.432 | 0.048 |
| Scalar Mandelbrot | Julia | 89.139 | 8.733 | 154.379 | 0.051 |

Julia's first-call timer includes kernel compilation. Bender's JIT entered
native code on both first calls. Launch-to-result includes setup and
printing; these are separate medians, so subtracting columns does not
measure a startup or JIT phase. The single offline AOT builds took
812.768 ms for pi sum and 435.352 ms for Mandelbrot.
[Full method, matching, receipts and rerun command](../bench/results/loop-startup-590193fc0/README.md).

## Later indexed-JIT spectral-norm screen

The older Game table above predates the opt-in indexed-reduction JIT.
The AI-run candidate `5801c6b68` was measured separately on the same M2
Pro: two discarded launches, then median of three fresh processes per arm.
Times include launch and JIT compilation but not offline builds. All 65
outputs matched. The host was not qualified as quiet, and these results
must not be paired with the earlier Game table.

| Mode | N=600 ms | N=5500 ms |
|---|---:|---:|
| Bender indexed JIT | 40.041 | 2,184.258 |
| Bender native AOT | 25.386 | 1,289.700 |
| Julia | 308.697 | 1,749.443 |
| SBCL | 40.202 | 1,454.003 |
| C | 17.211 | 1,087.499 |
| Rust | 17.197 | 1,086.218 |
| Bender interpreter | 780.288 | not run |

The single Bender AOT build took 910.474 ms offline. This narrowly guarded
pilot does not read persisted PGO, and this screen does not establish
general JIT performance. [Details and retained receipts](recovery/source-jit-indexed.md#matched-multilingual-cpu-screen).
The separate [SBCL/Clang code-generation audit](../bench/results/spectral-codegen-590193fc0/README.md)
and [two-observation AOT PGO experiment](../bench/results/spectral-warmup-pgo/README.md)
document which changes actually affected execution.

## 26 December 2026: native hotpath optimizations (Benchmarks Game)

A separate **3-arm screen** (`bender-native`, `c`, `rust`) was run at
`67ab761df` (the same four native-hotpath commits `76c8df9e5..d3b37e4f5` plus
regenerated `linalg_native_gen.c`, rebased onto `master` `000b7f623` as
`711c73944..63d620748`). Five interleaved pairs per program; all 12/12
attempts per program were load-flagged because external benchmark work was
active on other cores. Deterministic `/usr/bin/time -l` instruction counts
cover all nine canonical programs plus the three `-tvec` variants.

| Program | Bender wall (s) | C wall (s) | Bender / C (95% CI) | Bender instrs (B) | C instrs (B) |
|---|---:|---:|---:|---:|---:|
| `revcomp` | 0.134 | 0.184 | 0.730 [0.715, 0.984] | 3.009 (1.23x C) | 2.450 |
| `regex-redux` | 1.104 | 1.377 | 0.803 [0.796, 0.808] | 18.884 (0.96x C) | 19.685 |
| `spectralnorm` | 1.322 | 1.157 | 1.140 [1.137, 1.146] | 4.121 (3.39x C) | 1.214 |
| `mandelbrot` | 0.294 | 0.187 | 1.573 [1.554, 1.646] | 3.938 (4.12x C) | 0.956 |
| `binary-trees` | 0.777 | 0.241 | 3.219 [3.033, 3.319] | 12.401 (2.46x C) | 5.049 |
| `fannkuch` | 0.621 | 0.184 | 3.341 [3.314, 3.454] | 10.861 (9.67x C) | 1.123 |
| `nbody` | 0.826 | 0.241 | 3.469 [3.260, 3.503] | 17.212 (7.12x C) | 2.418 |
| `fasta` | 0.944 | 0.132 | 7.126 [7.048, 7.407] | 16.596 (64.82x C) | 0.256 |
| `k-nucleotide` | 1.699 | 0.237 | 7.165 [7.005, 7.511] | 30.578 (10.89x C) | 2.807 |

Geometric mean across all nine programs: Bender **`2.327x` C**, Rust
`0.689x` C. Track 4 also cut `k-nucleotide 400000` VM exits from `4,000,107`
to `108` (`31.72B -> 30.60B` instrs) and `fannkuch-tvec 10` from `187.67B`
(`off`) / `16.11B` (Track 3 alone) to `13.15B` instrs (`13.136B` in the
cross-language run).
[Full report, `-tvec` counts, remaining gaps, and reproduction commands](../bench/results/native-hotpaths-67ab761df/README.md).

## Archived comparison panels

For new CPU reports, use the [Natalie and ClojureNative recipe](../bench/micro/ruby-native/README.md)
on the same host. It covers the eight warm micros, eleven extended workloads,
nine Benchmarks Game programs, and the five Ruby compiler blog workloads.

| Report | What is included |
|---|---|
| [26 Dec 2026: native hotpath optimizations (Benchmarks Game)](../bench/results/native-hotpaths-67ab761df/README.md) | Separate 3-arm (`bender-native`, C, Rust) 5-pair load-caveated screen at `67ab761df` (rebased as `63d620748`), plus deterministic `/usr/bin/time -l` instruction counts including `-tvec` variants, `k-nucleotide`/`fannkuch-tvec` Track 4 deltas, and remaining `fasta` hotpath analysis. |
| [18 Dec 2026: fresh million-hop wave at the 128-byte GC pace](../bench/results/wave-refresh-ccdb102e0/README.md) · [per-launch CSV](../bench/results/wave-refresh-ccdb102e0/milliseconds.csv) | Five rotated, exact-output launches each for eleven modes: Bender fibers and actors, Go, Erlang, Rust/Tokio, Python asyncio and Ruby. Separate spawn, handoff, whole process, and offline-build times. The earlier [96-byte baseline](../bench/results/wave-refresh-534d1a714/README.md) is retained for the GC comparison. |
| [18 Dec 2026: CPU comparison and Apple matrix hardware](../bench/results/cpu-refresh-ccdb102e0/README.md) · [CSV](../bench/results/cpu-refresh-ccdb102e0/milliseconds.csv) · [notes](../bench/results/cpu-refresh-ccdb102e0/NOTES.md) | Warm microbenchmarks, extended workloads, and the Benchmarks Game at `ccdb102e0`. Bender source loop-off/on and verified native AOT versus Julia, C, Rust, and SBCL. Metal/MPS timings have separate resident and transfer-inclusive rows; ANE was not run. All Game blocks were load-flagged. |
| [17 Dec 2026: loop-JIT comparison](../bench/results/hot-loop-ef017bec6/README.md) · [CSV](../bench/results/hot-loop-ef017bec6/milliseconds.csv) | Previous CPU panel at `766ed4f10`/`590193fc0`, retained for the loop-JIT coverage history. |
| [17 Dec: first-call and warm JIT versus AOT](../bench/results/loop-startup-590193fc0/README.md) | Matching pi sum and scalar Mandelbrot computations in fresh Bender and Julia processes, including launch markers and separate offline build times. |
| [16 Dec 2026: extended language panel](../bench/results/languages-4863bde4a/README.md) · [all tables](../bench/results/languages-4863bde4a/tables.md) · [CSV](../bench/results/languages-4863bde4a/milliseconds.csv) | All measured languages, per-program timing and gaps, raw five-sample series, representation variants, PGO versus no PGO, and the million-hop wave. |

## Earlier comparisons

| Report | What is included |
|---|---|
| [6 Dec 2026: broad language panel](../bench/micro/results/2026-12-06/table.md) · [scope caveats](../bench/micro/results/2026-12-06/comparability.md) · [JSON](../bench/micro/results/2026-12-06/results.json) | Classic and extended workloads, multiple Bender execution tiers, and language columns including Zig, Go, Swift, Java, JavaScript, Lua, Python, and Haxe where ports were available. Historic matrix rows have a thread-count caveat. |
| [Historical actor and fiber waves](../bench/results/cross-runtime-wave-dd1d66e8/README.md) · [December 3 mode matrix](../bench/micro/trampoline-wave-screen/README.md#historical-cross-runtime-comparison) · [JSON](../bench/micro/trampoline-wave-screen/million-hop-matrix-6e798421.json) | Bender fibers beat single-scheduler Go and Erlang in the December 3 run; Rust/Tokio was faster. The December 16 runner did not pin the reference schedulers the same way. These are serial-latency workloads, not parallel throughput. |
| [28 Nov 2026: ttfx terminal effects](internals/ttfx-results-2026-11-28-b08173f0a.md) | Five effects against Rust, Lua, LuaJIT, and Chez; whole processes, byte-matched output, and a busy-host caveat. |

## How to read the timings

- **Warm kernel** excludes launch. **Whole process** includes startup and
  any runtime compilation the process took on. Neither includes an offline
  build unless a report explicitly says so.
- In the stock warm CPU micro panel, the Bender and Julia ports discard
  an initial run and report their fastest of five timed in-process runs;
  the table reports the median across three process launches. Other
  language ports may have different internal timing conventions.
- Build, profiling, transfer, first call, and warm execution costs are not
  interchangeable. An unreported phase is unknown, not zero.
- A Bender win on one kernel is not a universal speedup. The reports include
  regressions, invalid or missing ports, and output-matching checks.
