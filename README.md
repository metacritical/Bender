# Bender

<img src="https://static.wikitide.net/greatcharacterswiki/thumb/c/c5/BenderBendingRodr%C3%ADguez.png/600px-BenderBendingRodr%C3%ADguez.png" alt="Bender Bending Rodríguez" width="168" align="right">

**A dynamic Lisp for scripts, native applications and numerical computing.**
Explore an idea in the REPL, check it against an executable specification,
then compile the same `.ben` file to a standalone program.

**Under 5.4 MiB on Apple Silicon.** The stripped Bender compiler packs
the REPL, bytecode VM, core image and runtime into one 5.34 MiB executable.
See the [size measurements](docs/building.md#what-the-compiler-binary-contains)
and [three compilation routes](#compiler-architecture).

> Lisp readability. Rust-class performance. Spec-driven correctness. Garbage-collected memory safety.

[Documentation](https://selfdotsend.com/Bender/) ·
[Getting started](docs/getting-started.md) ·
[Cheat sheet](docs/bender-cheatsheet.md) ([PDF](docs/bender-cheatsheet.pdf)) ·
[Compiler](docs/compiler.md) · [Architecture](docs/architecture.md#how-an-application-reaches-machine-code) ·
[Benchmarks](docs/benchmarks.md)

```clojure
(defn total-score [{:keys [scores]}]
  (->> scores
       (filter pos?)
       (reduce + 0)))

(print (total-score {:scores [3 -1 9 4]}))  ; 16
```

Bender infers representations from the program and checks assumptions at
runtime. You can write ordinary functions like [this one](examples/quickstart/scores.ben)
without type declarations. The [design philosophy](docs/design-principles.md)
sets the performance goal; the measurements below show where the compiler stands.

## Build and run

For the compiler and libraries described here, build `master` with GNU Make
and a C toolchain on macOS or Linux. On macOS, install the Xcode command-line
tools first. Use a fresh checkout:

```sh
git clone https://github.com/metacritical/Bender.git
cd Bender
make -j4 NATIVE_EXECUTORS=1 all
export BENDER_PATH="$PWD/lib"
build/bender -v
build/bender examples/quickstart/scores.ben
build/bender build examples/quickstart/scores.ben -o build/scores
./build/scores
```

Both runs print `16`. Start the REPL with `build/bender` and try `(doc map)`.
The checkout commands below use that same compiler.

### Install on macOS

Homebrew builds the pinned release. Its features can lag behind `master`.

```sh
brew tap metacritical/bender https://github.com/metacritical/Bender.git
brew install metacritical/bender/bender
bender --version
```

The [build guide](docs/building.md) covers the user-local installer,
Windows, Meson and embedding. See [releases](https://github.com/metacritical/Bender/releases)
for packaged builds and checksums.

## Examples

### Work with collections

`[]` and `{}` create immutable values. Use `@[]` and `@{}` for mutable
arrays and tables. The built-in core includes destructuring, threading,
transducers and checked `recur`. Ordinary `map` on an array is eager.
For a lazy source and a bounded reduction, use the qualified library:

```clojure
(import bender.clj.core :as clj)

(def xf (comp (clj/map inc) (clj/filter even?) (clj/take 3)))
(print (clj/transduce xf (clj/completing +) (clj/range)))  ; 12
```

[Run the pipeline](examples/quickstart/lazy-pipeline.ben) ·
[Core collections](docs/clj-core.md) · [Module names](docs/module-namespaces.md)

### Check a function against a Spec

```clojure
(import bender.clj.spec :as s)
(import bender.spec.tester :as t)

(def inputs (s/tuple (t/integers -10 10)))
(def report (t/check inc inputs :ret int?
               :property (fn [[x] y] (= (- y x) 1))))
(assert (report :pass?))
(print (report :tested))  ; 21
```

This checks every integer in the stated interval. For larger domains, the
tester can sample with a seed, shrink a failure and save a replayable input.
It also supports permutations, pairwise combinations, nested values, typed
vectors and [state-machine tests](docs/spec-stateful.md).

[Function contracts and replay](docs/clj-spec.md#function-contracts-and-replay)
show how to compare against a reference implementation. The
[cross-mode runner](docs/clj-spec.md#compare-a-contract-across-vm-aot-and-wpo)
checks the same fixtures in the VM and two native builds. Passing tests
provide evidence for the inputs exercised. Compiler optimizations still
need independent analysis and runtime guards.

### Send a value between fibers

```clojure
(def inbox (ev/chan 1))
(ev/go (fn [] (ev/give inbox "hello from a fiber")))
(print (ev/take inbox))
```

This channel lives in one VM. Explore [actor mailboxes](examples/mailbox.ben),
[parallel map](docs/parallel-map.md), [records](docs/records.md),
[typed vectors](docs/typed-vectors.md) and [tensors and ML](docs/ml.md).

## Choose an execution mode

| Command | What runs |
| --- | --- |
| `bender app.ben` | Bytecode VM with automatic JIT on supported hosts |
| `bender --no-jit app.ben` | Interpreter reference |
| `bender build app.ben --dev` | Packaged bytecode with the runtime |
| `bender build app.ben` | Default release: native ahead-of-time (AOT) compilation with VM fallback |
| `bender build app.ben --wpo` | Release plus experimental whole-program optimization (WPO) |
| `bender build app.ben --production` | WPO with a larger scalar budget, guarded table updates and checked integer array fills |
| `bender build app.ben --production --backend direct --no-jit` | Experimental ARM64 objects for eligible functions, with generated C and VM fallback on supported macOS and Linux builds |

Stage 1 is the everyday compiler. It emits C for eligible code and keeps
the original bytecode available for recovery. A native image can still use
the JIT. `--no-jit` omits that tier; `--no-pgo` ignores saved profile
observations. Builds can execute macros, so use trusted sources.

**For production, start with `--backend c`** (the default) and an
optimizing C compiler. On ARM64, `--backend direct` lets Bender choose
registers and encode instructions for selected functions. Both routes
use `CC` to build the launcher and drive the final link. See
[what the compiler and linker each do](docs/architecture.md#who-generates-the-instructions)
and [the installation requirements](docs/building.md#what-the-compiler-binary-contains).

```sh
BENDER_WPO_NOTES=1 build/bender build examples/quickstart/scores.ben --production -o build/scores-prod
./build/scores-prod
```

Use the [architecture guide](docs/architecture.md) to follow a function
from source to native code. It explains inference, bytecode loop patterns,
guarded calls and recovery. [Stage 2](docs/compiler.md#how-bender-compiles-part-of-its-own-optimizer)
is an experimental build of the compiler itself. For a C host, see
[library exports](docs/compiler.md#build-a-library-without-main) and
[FFI examples](examples/ffi).

## Compiler architecture

The 5.34 MiB figure measures the compiler executable alone. The
installation also supplies Bender modules, headers and runtime archives.
Clang, LLD and the experimental libtcc driver are separate.

Bender can generate C or encode ARM64 instructions itself. The third
route uses **libtcc** to compile generated C and link the application.
That prototype can also link Bender's direct ARM64 code.

```text
             Source → bytecode → whole-program analysis
                  Proofs + profile-guided selection
                 /               |                 \
          Generated C       Direct ARM64        Generated C
               |                 |                  |
             Clang         Bender encoder        libtcc
               |                 |                  |
           C objects        ARM64 object         C objects
               |            /          \            |
        System linker or LLD           libtcc linker (prototype)
                        \                /
                   Executable + Bender runtime
                 Native code → VM fallback → optional JIT
```

Use **C + Clang** for production. **Direct + Clang** is experimental
on ARM64 macOS and Linux. **C + libtcc** and **direct + libtcc** were
tested with a separate driver and platform adaptations. Both direct
combinations still compile C for the launcher, guards and fallback code.
See the [four build combinations](docs/architecture.md#four-application-builds)
and [libtcc platform requirements](docs/building.md#experimental-libtcc-builds).

## Benchmarks

The [ARM64 loop comparison](docs/benchmarks.md#arm64-code-generation)
times numerical work inside a running process. The [application
comparisons](docs/benchmarks.md#production-wpo-and-c) below include
startup and I/O. A third measurement, [building an executable](docs/building.md#experimental-libtcc-builds),
ends before the program starts.

### Warm numerical loops

On an Apple M2 Pro at `9b0f2b94d`, generated C with Apple Clang 21
was the fastest Bender configuration on all three loops. Median
milliseconds per batch over 26 rounds, with JIT and PGO disabled:

| Production WPO | Reduction | Midpoint | Swap |
|---|---:|---:|---:|
| Generated C | 15.97 | 16.10 | 15.95 |
| Direct ARM64 | 51.40 | 79.22 | 48.65 |
| Direct ARM64 with three experimental passes | 26.66 | 30.16 | 26.41 |

See [the C, SBCL and VM controls](docs/benchmarks.md#arm64-code-generation)
for the workload, compiler switches and execution checks.

### Whole applications

Bender draws inspiration from other language implementations. These measurements
show where its compiler spends time and where different choices pay off.
On an Apple M2 Pro, Stage 1 [`4c22f9112`](https://github.com/metacritical/Bender/commit/4c22f9112b4c9d0e415284564f711fbd49560853)
ran the following output-checked comparisons. Ratios are geometric means
of **Bender elapsed time divided by peer elapsed time**. Lower is better.

| Whole-process comparison | Bender time relative to peers |
| --- | --- |
| [Production WPO, nine programs](docs/benchmarks.md#production-wpo-and-c) | 1.637× C |
| [Same production binaries, five programs](docs/benchmarks.md#go) | 0.973× Go |
| [Native AOT with twelve WPO switches, five programs](docs/benchmarks.md#seven-runtime-comparison) | 1.128× C · 1.122× Rust · 1.018× SBCL-best · 0.377× Chez Scheme · 0.951× Bun · 0.567× LuaJIT |

Production WPO finished within 5% of C on N-body and spectral norm. It
took 9.6 times as long on FASTA. In a [matched comparison with `3ec1a423f`](docs/benchmark-performance.md#guarded-updates-and-array-fills),
guarded table updates cut K-nucleotide time by 32.7% and checked array
fills cut Fannkuch time by 38.8%. The host was shared. In the seven-runtime
run 20 of 25 measured groups triggered a load warning. The
[opt-in permutation template](docs/benchmarks.md#permutation-experiment)
is measured separately and excluded from these figures.

In a separate [FASTA source comparison](docs/benchmarks.md#fasta-source-comparison)
at `93369de99`, keeping the seed local and filling one output buffer cut
median time from **824.44 to 293.20 ms** with the same production C backend.
The new variant used 7.12 MB for the output and took 2.67× the time of
optimized SBCL. The nine-program figures above use the original source.
The [bytecode and ARM64 comparison](docs/benchmark-performance.md#what-ran-in-fasta)
shows where the remaining divisions and index checks occur.

The [warm Lisp comparisons](docs/benchmarks.md#bender-and-sbcl) at `688345da3` include
both default and declared SBCL. See also [Spec testing costs](docs/benchmarks.md#spec-tester),
[startup, SQLite and local networking](docs/benchmarks.md#runtime-tasks),
[compiler diagnostics](docs/benchmark-performance.md) and the
[raw data and rerun instructions](bench/results/stage1-688345da3/README.md).

## Development

Run these commands separately from the checkout. The focused parity checks
require Python 3 and a host with native executors.

```sh
make NATIVE_EXECUTORS=1 test
make NATIVE_EXECUTORS=1 test-spec-permutation-parity
make NATIVE_EXECUTORS=1 test-spec-modes
make test-stage1-report
make NATIVE_EXECUTORS=1 test-bender-doc
make NATIVE_EXECUTORS=1 docs
```

See [Contributing](CONTRIBUTING.md) for project practices. Ordinary Bender
values are garbage-collected; explicit unsafe operations and foreign code
have their own safety requirements.

## Origins and license

Pankaj Doharey directs and maintains Bender as a one-developer,
AI-assisted project. AI agents contribute implementations, tests,
documentation and measurements under his direction.

Bender is a fork of [Janet](https://janet-lang.org), created by Calvin Rose.
It builds on the work of Janet's contributors and borrows forms and library
ideas from Clojure. Compatibility is partial; see the
[language guide](docs/clojure-style.md) and [Janet upstream](https://github.com/janet-lang/janet).
The project is distributed under the [MIT license](LICENSE).
