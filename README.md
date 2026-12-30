# Bender

> “Lisp readability. Rust-class performance. Lean-inspired verification. Garbage-collected memory safety.”
>
> — [Bender’s design philosophy](docs/design-principles.md)

<img src="https://static.wikitide.net/greatcharacterswiki/thumb/c/c5/BenderBendingRodr%C3%ADguez.png/600px-BenderBendingRodr%C3%ADguez.png" alt="Bender Bending Rodríguez" width="168" align="right">

Bender is a dynamic Lisp with a bytecode VM, a native compiler, and
Clojure-inspired library forms. Write and debug code in the REPL, run `.ben`
scripts directly, or ship a standalone executable. Fibers, actors, C FFI,
and numeric libraries are part of the runtime.

Bender is maintained by Pankaj Doharey and forks [Janet](https://janet-lang.org),
created by Calvin Rose. It retains Janet's roots, not a promise of full
Janet, Clojure, or JVM compatibility.

The default reader adopts Clojure-style forms (`;` line comments, `#@`
splices, `@` deref, `#_` discard, `#?(...)` reader conditionals) and
checked `recur` over tail calls in fixed-arity functions and loops; all
`143/143` assertions in the pinned six-file upstream Clojure core-test
pilot pass (`make test-clojure-compat`). On macOS ARM64 (`63d620748`),
`build/bender` is **5,527,160 bytes** (~5.3 MiB) unstripped and
**5,150,736 bytes** (~4.9 MiB) stripped (`build/libbender.a`: 6,485,328 bytes).

**[Install](#install-on-macos) · [Documentation site](https://selfdotsend.com/Bender/) ·
[Cheat sheet](docs/bender-cheatsheet.md) · [Printable PDF](docs/bender-cheatsheet.pdf) ·
[Getting started](docs/getting-started.md) · [Examples](#examples) ·
[Benchmarks](#benchmarks)**

## Install on macOS

With [Homebrew](https://brew.sh/), tap the Bender repository and install the
stable release:

```sh
brew tap metacritical/bender https://github.com/metacritical/Bender.git
brew install metacritical/bender/bender
bender --version
```

No Homebrew? Install Apple's command-line tools (`xcode-select --install`),
then build and install to your user account:

```sh
git clone --branch v1.0.0 https://github.com/metacritical/Bender.git
cd Bender
sh scripts/install-macos.sh
export PATH="$HOME/.local/bin:$PATH"
bender --version
```

Both install the compiler, runtime libraries, and AOT tools from source.
There is no Homebrew bottle yet. See [build and install](docs/building.md)
for prerequisites, custom prefixes, upgrades, and other platforms, or
[Bender releases](https://github.com/metacritical/Bender/releases) for the
macOS archives and checksums. For third-party taps or package managers, see
[packaging Bender](docs/releasing.md#package-bender-in-another-tap-or-package-manager).

## Try it from a checkout

Use **Stage 1** (`build/bender`) for everyday development and release builds.
The [Stage 1 recommendation update](docs/internals/wpo-stage1-recommendation.md)
summarizes measured gains, regressions and which experiments remain opt-in.
With `--wpo`, eligible calls can keep intermediate arithmetic in doubles,
and small local arrays can avoid allocation across forward branches,
including writes through local aliases.
[Stage 2](docs/compiler.md#how-bender-compiles-part-of-its-own-optimizer)
is an experimental compiler built separately with `make wpo-stage2`.
The [Stage 1 optimization guide](docs/compiler.md#what-stage-1-can-specialize)
shows where `--wpo` can specialize numeric branches, closure calls and
temporary collections. Run `BENDER_WPO_NOTES=1 build/bender build app.ben --wpo`
to see which operands or joins still require generic VM operations. A
guarded native path can still specialize those operations at runtime.
[Function contracts and replay](docs/clj-spec.md#function-contracts-and-replay)
let you test functions against saved inputs. [Typed vector fixtures](docs/clj-spec.md#typed-vector-fixtures)
give the target and reference independent copies of each input. On supported targets,
`--wpo` can use literal vector and integer Specs to select guarded loop code.
The [storage comparison](docs/benchmarks.md#guarded-vector-reads-and-table-updates)
shows where opt-in vector reads and string-key table updates helped. Ordinary
arrays still won seven of eight N-body comparisons.
In a [guarded return test](docs/benchmarks.md#guarded-return-predictions),
a correct double-vector prediction cut two million updates from 93.58 to
19.26 ms. Returning an ordinary array instead raised the time from 11.06
to 21.83 ms. A separate [alternate-layout test](docs/benchmarks.md#alternate-receiver-layouts)
reduced the ordinary-array time from 21.90 to 11.01 ms by selecting
a matching loop at entry. This experiment remains opt-in.
With [named Specs](docs/benchmarks.md#layout-selection-with-named-predictions),
entry dispatch cut ordinary-array updates from 25.67 to 10.39 ms for
arguments and 21.79 to 11.15 ms for returns. Matching double vectors
showed no consistent gain.
[Reusing index checks](docs/benchmarks.md#reusing-checks-and-vector-reads)
helped short loops, but the long-loop variant still took 10.21 ms
against ordinary WPO's 7.89 ms.
In a [follow-up with local slots](docs/benchmarks.md#keeping-loop-slots-in-c-locals),
the long loop took 7.88 ms versus 8.49 ms for ordinary WPO and 3.98 ms
for C. This opt-in path publishes the full frame on recovery.
On a [nested version](docs/benchmarks.md#eliminating-arrays-across-nested-loops),
eliminating arrays alone slowed long loops from 8.39 to 10.76 ms.
With local slots the same workload took 7.74 ms, versus 4.29 ms for C.
On the flat loop, [proving the remaining two indices](docs/benchmarks.md#proving-alternating-indices)
slowed short batches from 10.87 to 11.09 ms and left long batches at 7.24 ms.
The [experimental call adapter](docs/benchmarks.md#arithmetic-after-two-vm-calls)
also regressed: 26.40 ms versus 15.14 ms for the VM. Both stay off by default.
In a [guarded tuple test](docs/benchmarks.md#scalar-fields-at-a-branch-join),
eliminating one allocation per call inside an existing AOT frame cut
20,000 calls from 2.15 to 1.31 ms. The standalone tier took 6.86 ms
against 3.60 ms for the VM. The optimization remains opt-in.
In a [nested-loop experiment](docs/benchmarks.md#signed-vector-induction),
checking vector bounds once per inner loop slowed size-10 Fannkuch
from 539.30 to 603.12 ms. In a separate AI-run comparison, reusing
the comparison's exact integer endpoints reduced that loop's whole-program
time from 606.15 to 543.94 ms. Both switches stay off by default.
On the [unchanged ordinary-array program](docs/benchmarks.md#ordinary-array-induction),
hoisting index checks reduced WPO time from 607.28 to 570.70 ms in
an AI-run comparison. Native took 594.47 ms and C took 162.16 ms.
The pass remains opt-in pending broader application measurements.
In a separate [FP guard comparison](docs/benchmarks.md#speculative-integer-checks),
preserving floating-point status cost 3.44% on N-body. The correction
stays enabled to preserve VM behavior.
An AI-run [follow-up](docs/benchmarks.md#decoding-integer-bounds) measured
709.66 to 686.55 ms on N-body and 598.59 to 591.90 ms on Fannkuch with
direct integer decoding. It remains opt-in; both application targets
are still out of reach in these runs.
An AI-run [ordinary-array read reuse test](docs/benchmarks.md#reusing-ordinary-array-reads)
slowed N-body from 707.37 to 760.72 ms in eight paired runs. It stays off
by default. In a follow-up, moving overlap checks to loop entry reduced
the reuse time from 768.53 to 741.00 ms. Ordinary WPO won all eight
pairs at 709.49 ms.
On a [local tuple benchmark](docs/benchmarks.md#length-of-a-local-pair),
the AI-authored pair-count experiment reduced WPO time from 21.879 to
14.487 ms. C took 0.2055 ms, SBCL 0.540 ms and Chez 1.220 ms.
When a [branch selected the pair](docs/benchmarks.md#length-after-a-branch),
the guarded version took 14.0805 ms against 23.355 ms for ordinary WPO.
An AI-run [array-length call benchmark](docs/benchmarks.md#calling-array-length-helpers)
fell from 14.3135 to 7.8605 ms. The compiler found no eligible calls in
the 14 applications checked, so the result applies only to the control.
In the AI-run [ordinary-array WPO comparison](docs/benchmarks.md#ordinary-array-wpo),
Fannkuch 10 took 608.637 ms with transfers off and 600.348 ms with
transfers on (7/8 paired wins). In a separate comparison, guarded writes
slowed it from 612.818 to 719.684 ms (0/8 wins). The
[read-only loop control](docs/benchmarks.md#read-only-array-length-loops)
fell from 20.3235 to 9.8025 ms, but the compiler emitted no read-only
loop sites in the 14 applications checked. All three passes are opt-in.
In a separate [checked integer comparison](docs/benchmarks.md#checked-integer-array-writes),
Fannkuch 10 fell from 621.830 to 535.759 ms. A clean repeat fell from
601.442 to 517.381 ms (8/8 wins), versus 161.793 ms for C. The two
runs disagreed on the smaller size-7 input.
In a separate [shared array storage test](docs/benchmarks.md#shared-array-storage),
the compiler checked semantic receiver information against bytecode.
Fannkuch 10 took 646.091 ms with WPO, 777.600 ms with binary64 and
567.837 ms with checked integers. Only Fannkuch used the new helper
among 14 applications. Both storage options remain experimental.
Later [linked call experiments](docs/benchmarks.md#guarded-calls-and-caller-results)
also reached N-body. Updating six arrays through a guarded helper took
4,058.99 ms versus 811.36 ms for ordinary WPO. Extending the signed
Fannkuch helper into its caller took 641.93 ms versus 627.94 ms with
the helper alone. Both extensions stay off by default.
In a follow-up, dense binary64 storage cut the six-array helper's
N-body time from 4,038.79 to 1,730.23 ms. Ordinary WPO still won all
eight comparisons at five million steps, with a median of 770.30 ms.

On Fannkuch 10, proving that a loop [initializes every array element](docs/benchmarks.md#complete-array-initialization)
cut the signed helper's whole-program time from 554.33 to 436.34 ms.
Ordinary WPO took 634.25 ms and C took 176.52 ms. The optimization
remains opt-in. Size 7 showed no consistent improvement.

On K-nucleotide (FASTA 400,000), a [guarded table update](docs/benchmarks.md#guarded-updates-on-existing-string-keys)
cut whole-process time from 1,846.15 to 1,248.63 ms on macOS ARM64.
It won all eight paired runs, while C took 215.26 ms. The new path
remains opt-in and keeps the original string keys and collection points.
A clean repeat took 1,250.07 ms versus 1,831.27 ms for ordinary WPO.

For [Mandelbrot at size 1,600](docs/benchmarks.md#captured-machine-frames),
ordinary WPO took 255.50 ms. With its usual inline helper disabled,
the boxed control took 336.73 ms, the portable captured frame 409.72 ms
and the ARM64 frame 710.17 ms. The inline helper keeps priority.

Across [nine Game inputs](docs/benchmarks.md#one-policy-across-nine-game-inputs),
one experimental policy reduced the geometric mean of elapsed time by
8.44% versus ordinary WPO. Fannkuch and K-nucleotide won all eight
pairs each. Spectral norm lost all eight and ran 9.21% slower. With
[only integer bounds decoding changed](docs/benchmarks.md#spectral-norm-with-only-the-decoder-changed),
it ran 9.12% slower and lost all 12 follow-up pairs. The
experiment still took 2.29 times C time. It stays opt-in.
Separately, [reusing ARM64 argument registers](docs/benchmarks.md#arm64-argument-registers)
cut the captured Mandelbrot frame from 714.07 to 606.41 ms at size
1,600. Ordinary WPO took 252.32 ms.

On a smaller input (Fannkuch 9), the opt-in ARM64
[array-copy JIT](docs/benchmarks.md#counted-array-copies-in-the-jit)
cut VM time from 410.06 to 383.34 ms. Profile seeding took 382.71 ms.
Static WPO took 68.08 ms. The combined native run had zero JIT entries.
A later [linked-copy comparison](docs/benchmarks.md#using-the-jit-inside-a-native-executor)
confirmed both tiers running on Fannkuch 9. Trained WPO took 65.20 ms
and trained WPO with JIT took 85.47 ms. The handoff stays off by default.
In a [Boolean storage experiment](docs/benchmarks.md#unboxed-booleans-in-portable-machine-c),
one million private calls fell from 9.775 to 8.646 CPU ms. The three
linked loop bodies compiled to identical instructions in both versions.
Under [Rosetta](docs/benchmarks.md#stage-1-physical-loops), the experimental
SysV loops lost all 36 comparisons with the existing native tier. Native
x86-64 timings remain unverified.
For [profile-guided builds](docs/internals/pgo-auto.md#successive-wpo-feedback),
run a `--production` binary on a training input with `BENDER_WPO_TRAIN_VM=1`,
then rebuild at the same path to use observed branch and call frequencies.
Use `--no-pgo` for a static build and `BENDER_NO_PROFILE=1` for timed runs.
See the [capability review](docs/internals/wpo-stage1-coverage.md) for
remaining limits and the [workload diagnostics](docs/benchmarks.md#workload-diagnostics)
for unscored LRU, coroutine sieve and matrix comparisons.

```sh
make
build/bender                                  # REPL
build/bender examples/quickstart/scores.ben    # prints 16
```

In the REPL, try `(+ 2 3)`, `(doc map)`, or `(all-bindings)`.

## Examples

The snippets and linked quickstart files are AI-authored and tested. They
use Bender syntax; GitHub highlights it as Clojure.

### Shape data with a pipeline

```clojure
(defn total-score [{:keys [scores]}]
  (->> scores
       (filter pos?)
       (reduce + 0)))

(print (total-score {:scores [3 -1 9 4]}))  # 16
```

The literals above are immutable. Use `@[]` and `@{}` for mutable arrays and
tables. `(:k obj)` dispatches a method; `(get obj :k)` looks up a key.
[Run the example](examples/quickstart/scores.ben) or see
[Clojure-style forms](docs/clojure-style.md).

### Use the built-in core

Threading macros live in core. If upgrading from `bender.thread`, remove
the import and call `some->`, `some->>`, `cond->` and `cond->>` directly.
See [pipeline examples](docs/bender-thread.md).

```clojure
(def scores (into-array [1 2 2]))
(push! scores 3)
(print (transduce (dedupe) + 0 scores))  # 6
(print (nth scores 1))                   # 2
```

These names work in a fresh REPL or script. `array/push` still works.
Ordinary `map` stays eager on arrays. Import the qualified library for
lazy `clj/map` and its one-argument transducer form:

```clojure
(import bender.clj.core :as clj)

(def xf (comp (clj/map inc) (clj/filter even?) (clj/take 3)))
(print (clj/transduce xf (clj/completing +) (clj/range)))  # 12
```

From the checkout, run `build/bender examples/quickstart/lazy-pipeline.ben`.
See [the core compatibility rules](docs/clj-core.md) and
[qualified and unqualified imports](docs/module-namespaces.md).
For validation and parsing token sequences,
see [`bender.clj.spec` and the experimental `bender.reader`](docs/clj-spec.md).

### Check a function over a range

```clojure
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)
(def inputs (s/tuple (t/integers -10 10)))
(def report (t/check inc inputs :ret int?
               :property (fn [[x] y] (= (- y x) 1))))
(assert (report :pass?))
```

This checks all 21 inputs. See [generated functional tests](docs/clj-spec.md#generated-functional-tests)
for larger ranges, seeds and replaying failures.

### Send a message between fibers

```clojure
(def inbox (ev/chan 1))
(ev/go (fn [] (ev/give inbox "hello from a fiber")))
(print (ev/take inbox))
```

This is a same-VM channel. For actors, start with
[mailboxes](examples/mailbox.ben) and the [messaging guide](docs/internals/messaging-guide.md).
[Run the fiber example](examples/quickstart/channel.ben).

### Multiply tensors and apply a model operation

```clojure
(import bender.math.linalg :as la)
(import bender.ml :as ml)

(def a (la/from-array [1 -2 -3 4] 2 2 :dtype :f32))
(def p (la/matmul a (la/eye 2 :dtype :f32)))
(pp (la/to-array (ml/relu p)))  # @[1 0 0 4]
```

Run with `build/bender -m "$PWD/lib" examples/quickstart/matrix.ben`.
[`bender.math.linalg` and `bender.ml`](docs/ml.md) are the public modules.
CPU is the default; Metal and MPS are explicit Float32 device choices.
`bender.ui` is importable but reserved: it has no widgets or renderer yet.

Library names use dots; qualified calls use a slash, as in `la/matmul`.
An import such as `./helper` names a file instead.
See [modules and calls](docs/module-namespaces.md).

## How Bender got faster

<img src="assets/bender.svg" alt="Bender compiler mascot" width="112" align="right">

Bender doesn't translate every dynamic operation into a C equivalent. The
compiler keeps VM bytecode as the common representation, proves which
regions it can specialize, and leaves other operations in the VM.

1. **Less interpreter work.** Eligible self-tail calls become parameter
   moves and a jump. Bytecode inlining and fast paths avoid dispatch without
   taking away proper tail calls.
2. **Cheaper data and native code.** Flat typed vectors store raw numbers;
   records can place numeric fields directly in the object. Native AOT uses
   type analysis and can use profile data from real runs. Tier-B executors
   keep non-rehashing `table` inserts/`nil` removals, `string/slice`,
   in-capacity `buffer/push-byte`, `jmp`-terminated continuation tails, and
   proven monomorphic typed-vector ops (`:f64`, `:f32`, `:s32`) native
   (`perf/native-hotpaths`, `711c73944..63d620748`). In one matched
   record N-body comparison, integrated changes cut retired instructions
   from **171.48 billion to 30.64 billion**. The same panel found instruction
   regressions in record Merkle trees and LRU. These were counts, not elapsed
   times. [Record results](docs/recovery/goose.md#2).
3. **Guarded specialization at runtime.** On supported builds, a small JIT
   handles eligible hot arithmetic functions not already covered by AOT.
   The experimental ARM64 loop JIT is opt-in. Verified AOT takes priority,
   and unsupported code or failed guards continue in the VM.

The [compiler architecture](docs/architecture.md) follows a call from
bytecode through type analysis, guarded native execution and VM recovery.
It explains where the direct JIT assigns physical registers and where
the host C compiler does that work. See the [compiler walkthrough](docs/compiler.md) for examples next to the C
the compiler actually emitted, or the [JIT guide](docs/jit.md) for policies
and backend support. Compiler/runtime work and measurements cited here
are AI-authored or AI-run, under the project maintainer's direction.

## Benchmarks

### VM, JIT and native feedback · 29 December 2026

In an AI-run [held-out comparison](docs/benchmarks.md#vm-and-native-feedback-on-held-out-inputs),
VM + JIT reduced spectral norm at size 800 from 1,747.86 to 66.92 ms.
Native WPO took 38.49 ms. VM + JIT was fastest on the float-vector
update loop at 11.80 ms. In that run, only the separate synthetic control
recorded both JIT and trained native execution in one process. The loop JIT
remains opt-in.

### Startup, HTTP, SQLite, local installs and CPU · 29 December 2026

On an M2 Pro, Bender took 2.23 s from source, 1.16 s with native AOT
and 1.27 s with whole-program optimization for 100 million dependent
arithmetic steps. The minimal GET handler showed overlapping throughput
ranges across modes. See the [runtime comparison](docs/benchmarks.md#runtime-comparison)
for Bun, Deno and Node.js controls, raw measurements and reproduction steps.

### Stage 1 physical loops · 29 December 2026

In an [AI-run ARM64 comparison](docs/benchmarks.md#stage-1-physical-loops),
direct interrupt checks kept loop values in registers. Median time for
64 calls fell from 4.62 to 3.10 ms for reduction and from 7.28 to
5.39 ms for midpoint integration versus existing standalone C.
In a separate machine C run, the trained reduction took 5.11 ms with
callback polling and 2.74 ms with direct interrupt checks.
These [standalone backends](docs/compiler.md#trying-ssa-on-a-standalone-function)
remain opt-in. The results do not change the application benchmark scores.

### Stage 1 Native and WPO · 30 December 2026

In the AI-run [28-workload panel](docs/benchmarks.md#serial-panel-at-6a754c702),
19 medians fell, eight rose and one tied. WPO reduced geometric-mean
elapsed time by 2.34% relative to Native. It took 2.36 times as long
as C across the same rows. All 11 extended workloads improved; 53 of
90 Benchmarks Game blocks had load warnings. The panel excludes the
separate checked integer experiment.

### Stage 1 profile feedback · 29 December 2026

In an [AI-run held-out comparison](docs/benchmarks.md#stage-1-profile-feedback)
at `06ed3d2be`, static WPO reduced FASTA time from 915 to 736 ms and
N-body from 83.8 to 75.6 ms. Training selected branch hints but added
no measurable benefit on these two workloads. The earlier
[full panel](docs/benchmarks.md#serial-panel-at-31b2bb9d1) still shows
substantial gaps to C on extended and Benchmarks Game workloads.

### Stage 1 mutual recursion

In the AI-run ARM64 [Takr comparison](docs/benchmarks.md#stage-1-mutual-recursion)
at `c376c0929`, ordinary WPO took 1,482 ms. Guarded raw-double calls
took **560 ms**, versus 2,400 ms for tagged light frames and 61 ms for C.
Both experiments remain opt-in with `--wpo`: `BENDER_WPO_RAW_MUTUAL=1`
for raw doubles or `BENDER_WPO_MUTUAL=1` for tagged slots.

### Stage 1 recursion · 28 December 2026

At `02bae21bb`, whole-program optimization (WPO) brought three recursive
workloads back within **1.9% of ordinary native time**. The earlier planner
selected a slower executor. These AI-run medians include process startup
and exclude the build. Apple M2 Pro, macOS ARM64, milliseconds, lower is better.

| Workload | Native | WPO at `f5fe4e626` | WPO at `02bae21bb` | C | SBCL | Chez |
|---|---:|---:|---:|---:|---:|---:|
| Tak | 526.72 | 1621.81 | 526.59 | 54.83 | 187.99 | 146.93 |
| Fibonacci, 1 worker | 102.75 | 280.42 | 103.24 | 57.60 | — | — |
| Fibonacci, 12 workers | 21.33 | 43.09 | 21.73 | 10.14 | — | — |

Both WPO builds used the same Stage 1 executable with different planner
tools. Dashes indicate unavailable worker ports. The comparison covers
three cases; the full panel still needs a rerun.
[Method and limitations](docs/benchmarks.md#stage-1-recursion) ·
[100 timed launches](bench/results/stage1-recursion-02bae21bb/results.json) ·
[Published benchmarks](https://selfdotsend.com/Bender/g-benchmarks.html)

### Earlier WPO comparisons · 28 December 2026

The serial follow-up on `8ee304cd7` found **7.77% higher geometric-mean
elapsed time** with the experimental passes enabled across 41 matched
workloads. Tak and Fibonacci regressed substantially. System load and
fixed run order limit interpretation. [Serial results and samples](docs/benchmarks.md#wpo-comparison).

In a separate four-worker screen, Bender Native recorded lower median times on 35 of 41
matched workloads with `--wpo`, higher times on five and one tie.
**The WPO-off run faced much heavier system load.** The measured difference
cannot establish a compiler speedup. See the [suite results and load measurements](docs/benchmarks.md#wpo-comparison).

### Pre-WPO baseline · 27–28 December 2026

This AI-run snapshot covers 33 workloads on an Apple M2 Pro using
`db4b19936`, before the new whole-program optimization passes. Each ratio
is the geometric mean of Bender Native elapsed time divided by C elapsed
time across the indicated rows. Lower is better.

| Workloads | Rows | Timing boundary | Bender Native / C |
|---|---:|---|---:|
| Warm microbenchmarks | 8 | In process | 1.31× |
| Extended workloads | 11 | Whole process | 3.74× |
| Startup, primes and Fibonacci | 5 | Whole process | 2.35× |
| Benchmarks Game | 9 | Whole process | 2.39× |

**All 45 timed Game blocks were load-flagged.** Treat those results as
preliminary. These ratios describe the baseline only; measuring WPO gains
requires matched runs with the passes disabled and enabled. See the
[per-workload tables](docs/benchmarks.md#pre-wpo-baseline),
[accepted samples](bench/results/baseline-db4b19936/samples.csv) and
[benchmark guide](https://selfdotsend.com/Bender/g-benchmarks.html).

### Earlier CPU measurements

Selected rows from the **18 December 2026** [CPU refresh](bench/results/cpu-refresh-ccdb102e0/README.md)
on an Apple M2 Pro. Values are medians in **milliseconds**, lower is better.
The two Bender source modes use the same build and differ only in the loop
JIT setting. Native AOT is prebuilt and runs with the JIT hard-disabled.
Warm rows exclude launch; whole-process rows include it. The machine was
not quiet, and all timed Benchmarks Game blocks were load-flagged. These
are coverage and cost measurements, not quiet-host language rankings.

| Workload | Scope | Loop off | Loop JIT | Native AOT | Julia | C | Rust | SBCL |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Pi sum | Warm | 41.945 | 5.379 | 4.629 | 4.607 | 4.793 | 4.772 | 4.625 |
| Scalar Mandelbrot | Warm | 0.368 | 0.103 | 0.049 | 0.042 | 0.041 | 0.040 | 0.050 |
| Float64 matrix multiply | Warm | 93.234 | 92.878 | 94.040 | 42.096 | 42.783 | 43.654 | 6,321.268 |
| Game Mandelbrot | Whole process | 1,598.763 | 558.846 | 296.434 | 295.226 | 185.080 | 182.373 | 186.019 |
| Extended nsieve | Whole process | 3,110.448 | 1,793.483 | 570.102 | 713.812 | 248.655 | 261.752 | 905.577 |
| Extended spectral norm | Whole process | 23,426.531 | 23,849.837 | 356.042 | 885.367 | 285.960 | 289.658 | — |
| Extended SHA-256 | Whole process | 36,297.982 | 36,366.991 | 1,278.731 | 850.904 | 197.665 | 203.826 | 409.800 |
| Game fannkuch | Whole process | 3,075.174 | 3,765.430 | 645.471 | 522.980 | 192.163 | 190.102 | 260.477 |

Relative totals (sum of per-program medians on each peer's reviewed subset):
excluding matrix multiply, warm loop JIT took **21.132 ms** versus Julia
**14.154 ms** (+6.978), while native AOT took **14.463 ms** (+0.309 versus
Julia, −1.475 versus C, +3.706 versus Rust). Native AOT had the lower median
than loop JIT on **23 of 28** comparable rows. In the extended suite AOT
trailed Julia by **4,560.732 ms** over six shared rows and C by
**8,343.265 ms** over eight; in the Game it trailed Julia by only
**351.203 ms** over seven reviewed rows, but C by **1,869.263 ms** over four
and Rust by **4,534.555 ms** over eight. Pi sum shows why specialization
helps a covered loop. Fannkuch shows why the loop JIT is still opt-in: it
compiled none of that workload, and a separate paired check attributed
**28.02% more retired instructions** to the opt-in path overall. The stock
Float64 matrix kernel remains substantially slower than the Julia, C, and
Rust references. See the full per-program tables and
[reproduction instructions](bench/results/cpu-refresh-ccdb102e0/NOTES.md)
for port differences, timing boundaries, and the earlier panel.

**26 December 2026 native-hotpaths Benchmarks Game screen:** On a separate
3-arm run (`bender-native`, `c`, `rust`; 5 interleaved pairs, all 12/12
attempts load-flagged because external benchmark work shared cores) at
`67ab761df` (rebased onto `master` `000b7f623` as `63d620748`), geometric
mean across all nine canonical programs was **2.327× C** (Rust `0.689×` C):
`revcomp` **0.134 s** (`0.730×` C), `regex-redux` **1.104 s** (`0.803×` C),
`spectralnorm` **1.322 s** (`1.140×` C), `mandelbrot` **0.294 s** (`1.573×` C),
`binary-trees` **0.777 s** (`3.219×` C), `fannkuch` **0.621 s** (`3.341×` C),
`nbody` **0.826 s** (`3.469×` C), `fasta` **0.944 s** (`7.126×` C; `64.82×`
C instructions due to captured-env continuation refusal), and `k-nucleotide`
**1.699 s** (`7.165×` C; VM exits cut `4,000,107 → 108`). In deterministic
`/usr/bin/time -l` counts, `fannkuch-tvec 10` dropped from `187.67B` (`off`)
to **`13.136B`** instructions (`11.69×` C). Do not mix this 3-arm screen
with the 18 December multi-language panel above.
[Full report, retired-instruction table, and rerun commands](bench/results/native-hotpaths-67ab761df/README.md).

**Stage 1 semantic SSA:** The opt-in standalone tier now executes verified
scalar loops. In an AI-run ARM64 qualification, reduction and midpoint
integration ran 1.73× and 4.46× faster than the JIT-disabled VM.
[Scope and measurements](docs/benchmarks.md#stage-1-semantic-ssa-loops).

**Stage 1 linked AOT loops and feedback:** In an AI-run macOS ARM64 screen
at `561871994`, trained portable midpoint took **26.76 ms** versus
**9.05 ms** for ordinary WPO and lost all 14 pairs. A separate check-size
probe recorded zero loop-machine attempts across 14 canonical applications.
These results do not support enabling the loop machine by default.
[Loop measurements](docs/benchmarks.md#stage-1-linked-aot-loops).
In a separate [held-out WPO feedback test](docs/benchmarks.md#stage-1-held-out-feedback-follow-up),
training beat static WPO in 5/6 FASTA pairs and 4/6 N-body pairs. The
incremental effects were small, and the canonical scores are unchanged.

**Stage 1 linked machine strips and helpers:** The AI-run ARM64 comparison
at `a3d67422b` enabled both switches together. The geometric mean of the
three median paired on/off ratios was **1.0001×**. Separate probes confirmed
**261,000,030** N-body and **256,908,288** spectral norm strip operations,
and **575,829,200** Mandelbrot helper arithmetic events with **2,359,296**
successful helper returns. The unscored comparison did not establish a
repeatable speedup.
[Results and rerun instructions](docs/benchmarks.md#machine-strips-and-helpers-on-applications).

**Guarded loop arithmetic:** In the AI-run `05d795ddf` comparison, Fannkuch
executed its guarded span at the check input. N-body and spectral norm
recorded zero span attempts with ordinary loop strips enabled and executed
spans in separate boxed controls. None had a lower median with loop numbers
enabled. [Full results and offline verification](docs/benchmarks.md#guarded-loop-arithmetic-at-05d795ddf).

**Stage 1 FASTA:** In an AI-run ARM64 qualification at `75c3bee90`
(N=700,000), WPO reduced paired elapsed time by 8.3% versus native
without WPO and 23.1% versus the previous WPO build. See the
[12-block comparison](docs/benchmarks.md#stage-1-fasta-qualification).

**Stage 1 N-body:** In an AI-run ARM64 qualification at `591194daf`
(500,000 steps, 12 blocks), native WPO reduced paired elapsed time by
10.1%. Medians were 83.25 ms off, 74.74 ms on and 25.13 ms for C.
[Qualification data](bench/results/stage1-nest-591194daf.json) are separate
from the canonical Game scores.

**First call versus warm:** In a separate matched fresh-process test,
pi-sum first/warm calls were loop JIT **5.391/5.332 ms**, native AOT
**4.522/4.606 ms**, and Julia **8.439/4.583 ms**; scalar Mandelbrot was
**0.126/0.100**, **0.055/0.048**, and **8.733/0.051 ms**. Bender's JIT
entered native code on both first calls (publish ≈0.007 ms); AOT's offline
builds (812.768 ms and 435.352 ms) are excluded there.
[Full startup study](bench/results/loop-startup-590193fc0/README.md).

**Indexed-JIT spectral norm, separately:** With the opt-in indexed pilot at
N=5500, whole-process medians were Bender indexed JIT **2,184.258 ms**,
native AOT **1,289.700 ms**, Julia **1,749.443 ms**, SBCL **1,454.003 ms**,
C **1,087.499 ms**, and Rust **1,086.218 ms**.
[Screen and retained receipts](docs/recovery/source-jit-indexed.md#matched-multilingual-cpu-screen).

**Apple GPU, separately:** For a 1000 × 1000 **Float32** product in the
[companion test](bench/results/cpu-refresh-ccdb102e0/README.md#apple-matrix-hardware),
warm Metal took **11.345 ms** resident and **16.508 ms** with upload and
readback; MPS took **2.002 ms** resident and **4.666 ms** with transfers.
Julia's one-worker Float32 CPU warm median was **21.239 ms**. This is not
the CPU Float64 workload above. ANE was not run in that test.

**Million-hop trampoline wave, December 18:** On the same M2 Pro, with
fresh processes and five runs per mode, Bender's fastest fiber image took
**1,820 ms** in-process, versus **2,343 ms** for single-scheduler Go,
**2,952 ms** for Erlang, and **690 ms** for Rust/Tokio. Source fibers took
**2,344 ms** with JIT off and **2,369 ms** with auto JIT; the audit found
zero JIT entries, so the image difference is not a JIT speedup. This is a
serial chain on a non-quiet host, not parallel throughput.
[All modes, phase timings, and samples](bench/results/wave-refresh-ccdb102e0/README.md).

Historical comparisons: [17 December loop-JIT panel](bench/results/hot-loop-ef017bec6/README.md) ·
[16 December extended language panel](bench/results/languages-4863bde4a/README.md) ·
[6 December full language panel](bench/micro/results/2026-12-06/table.md) ·
[ttfx terminal rendering](docs/internals/ttfx-results-2026-11-28-b08173f0a.md) ·
[mode matrix and older waves](bench/micro/trampoline-wave-screen/README.md).

## Build a standalone program

```sh
build/bender --aot examples/quickstart/scores.ben -o build/scores
build/bender --aot examples/quickstart/scores.ben --native --no-jit -o build/scores-native
build/scores-native
```

Plain AOT packages VM bytecode. `--native` additionally lowers eligible
regions through a C compiler (`$CC`, or `cc`). To train explicitly, add
`--pgo "representative-arguments"` to a native build. For a benchmark
unaffected by automatic profile collection, use `--no-auto-pgo` when
building. Native coverage is workload-dependent; use the VM and AOT modes
as separate baselines.

## Build a library without `main`

Stage 1 accepts explicit exports from a single source file or a manifest
describing multiple units. For example, from a checkout on macOS or Linux:

```sh
build/bender build test/fixtures/wpo-units/common.ben --export twice --shared -o build/common-api
```

The output directory contains a C header and a shared library for a host
that initializes the Bender VM. See [library builds](docs/compiler.md#build-a-library-without-main)
for `.o`, `.a`, `.dylib` and `.so` output and current limitations.

## Documentation and development

- [Documentation site](https://selfdotsend.com/Bender/),
  [language quick reference](docs/bender-cheatsheet.md), and
  [full benchmark reports](docs/benchmarks.md). Build the local site with `make docs`.
- [Records](docs/records.md), [typed vectors](docs/typed-vectors.md),
  [parallel map](docs/parallel-map.md), and [C FFI examples](examples/ffi).
- [Embedding and platform builds](docs/building.md). The Make and Meson
  installs include the public library modules.
- Run `make test` to test the compiler and runtime; see [CONTRIBUTING.md](CONTRIBUTING.md)
  for project practices and [todos.md](todos.md) for active work.
- [Bender repository](https://github.com/metacritical/Bender) ·
  [Janet upstream](https://github.com/janet-lang/janet) · [License](LICENSE).
