# Bender

<img src="assets/bender.png" alt="Bender Bending Rodríguez" width="168" align="right">

**Rust for breakfast. Tensors for lunch.**

Bender is a [Clojure dialect](docs/getting-started.md) that began as a fork of Janet. On an Apple
M2 Pro it beat Rust on [five of five comparable main inputs](docs/benchmarks.md#main-inputs).
Explore an idea in the REPL, check it against an executable specification,
or [train a model](docs/ml-tutorials.md) with the bundled tensor kernels
and automatic differentiation. Compile the same `.ben` file to a
standalone program.

The Bender compiler packs the REPL, bytecode VM, core image and runtime
into one executable. See [how to measure it](docs/building.md#what-the-compiler-binary-contains)
and [three compilation routes](#compiler-architecture).

> Lisp readability. C-like performance. Spec-driven correctness. Garbage-collected memory safety.

[Documentation](https://selfdotsend.com/Bender/) ·
[Getting started](docs/getting-started.md) ·
[Ways of the Bender](docs/ways-of-the-bender.md) ·
[ML tutorials](docs/ml-tutorials.md) ·
[Cheat sheet](docs/bender-cheatsheet.md) ([PDF](docs/bender-cheatsheet.pdf)) ·
[Compiler](docs/compiler.md) · [Architecture](docs/architecture.md#how-an-application-reaches-machine-code) ·
[Benchmarks](docs/benchmarks.md)

[Latest stable release](https://github.com/metacritical/Bender/releases/latest) ·
[All releases and previews](https://github.com/metacritical/Bender/releases)

<!-- release-packages -->
**[Bender v1.0.0](https://github.com/metacritical/Bender/releases/tag/v1.0.0)** · [macOS Apple silicon](https://github.com/metacritical/Bender/releases/download/v1.0.0/bender-v1.0.0-macos-arm64.tar.gz) ([SHA-256](https://github.com/metacritical/Bender/releases/download/v1.0.0/bender-v1.0.0-macos-arm64.tar.gz.sha256)) · [macOS Intel](https://github.com/metacritical/Bender/releases/download/v1.0.0/bender-v1.0.0-macos-x86_64.tar.gz) ([SHA-256](https://github.com/metacritical/Bender/releases/download/v1.0.0/bender-v1.0.0-macos-x86_64.tar.gz.sha256))
<!-- /release-packages -->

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
Supported interactive terminals [highlight syntax as you type](docs/getting-started.md#terminal-editing).
The checkout commands below use that same compiler.

### Learn by building

- [Ways of the Bender](https://selfdotsend.com/Bender/g-ways-of-the-bender.html):
  turn hourly readings into a tested command-line program in twelve lessons.
- [Five machine learning tutorials](https://selfdotsend.com/Bender/g-ml-tutorials.html):
  calibrate a thermometer, check a derivative and train a two-layer network.
  All five [example programs](examples/ml) run on the CPU with the included libraries.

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
transducers and full tail recursion. Named calls in tail position reuse
the frame. `recur` is optional compatibility syntax with extra checks.
Ordinary `map` on an array is eager.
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

### Train a model

Each row below holds a sensor reading and a constant `1`. The two
weights represent the slope and offset of a calibration line.

```clojure
(import bender.math.linalg :as la)
(import bender.ml :as ml)

(def rows (la/from-array [-2 1  0 1  2 1] 3 2))
(def weights (la/from-array [2 3] 2 1))
(pp (la/to-array (ml/linear rows weights)))  # @[-1 3 7]
```

To **learn** those weights from five observations, run:

```sh
build/bender examples/ml/regression.ben
```

The loss drops from `17.00` to `2.25` on the first update. After 24
updates the model predicts `9.000` for a new reading of `3`.
[Follow the gradient calculation](docs/ml-tutorials.md#gradients) or
[train a classifier with Adam](docs/ml-tutorials.md#a-two-layer-network).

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

The installation also supplies Bender modules, headers and runtime archives.
Clang, LLD and the experimental libtcc driver are separate.

Bender can generate C or encode ARM64 instructions itself. The third
route uses **libtcc** to compile generated C and link the application.
That prototype can also link Bender's direct ARM64 code.

![Bender compiles through Clang, direct ARM64 or the libtcc prototype. The direct object can feed either linker.](docs/compiler/flow-routes.svg)

Use **C + Clang** for production. **Direct + Clang** is experimental
on ARM64 macOS and Linux. **C + libtcc** and **direct + libtcc** were
tested with a separate driver and platform adaptations. Both direct
combinations still compile C for the launcher, guards and fallback code.
See the [four build combinations](docs/architecture.md#four-application-builds)
and [libtcc platform requirements](docs/building.md#experimental-libtcc-builds).

## Benchmarks

On an Apple M2 Pro, production Bender at `15a83767d` led Rust on **5/5
comparable main inputs** and **3/5 small inputs**. Geometric mean process
time was 27.55% and 24.23% lower respectively. Bender led Clang `-O2`
on seven of seven at both sizes, taking 49.05% and 41.22% less time.
Rust led eleven of twelve in a separate [high-load screen](docs/benchmarks.md#wider-workloads).
Download the [application trial data](bench/results/application-trials-2027-01.csv)
or compare the [experimental compiler options](docs/benchmarks.md#compiler-experiments).

The [million-hop trampoline wave](https://selfdotsend.com/Bender/g-benchmarks.html#million-hop-trampoline-wave)
at `3d85e8dc6` measured how long it took to build a chain and pass one
token through it. Medians in milliseconds over ten balanced rounds:

| Runtime | Create chain | Handoff | In program | Launch to exit |
|---|---:|---:|---:|---:|
| Rust/Tokio | 208.0 | 419.0 | 627.0 | 648.1 |
| Bender fibers, production WPO | 1,328.5 | 476.0 | 1,797.5 | 2,046.0 |
| Bender fibers, native AOT | 1,346.0 | 521.5 | 1,867.5 | 2,089.8 |
| Go | 1,444.5 | 561.0 | 1,982.0 | 2,027.9 |
| Erlang | 1,535.5 | 1,431.5 | 2,994.0 | 3,138.4 |

Each column has its own median. The WPO build accepted the training
profile and ran the wave bodies as bytecode. See the [full results and methods](docs/benchmarks.md),
[fiber trials](bench/results/wave-3d85e8dc6-game-fibers.csv),
[separate actor trials](bench/results/wave-3d85e8dc6-game-actors.csv) and
[Stage 2 research note](docs/compiler.md#future-stage-2-experiment-fiber-creation).

## Development

Run these commands separately from the checkout. The focused parity checks
require Python 3 and a host with native executors.

```sh
make NATIVE_EXECUTORS=1 test
make NATIVE_EXECUTORS=1 test-spec-permutation-parity
make NATIVE_EXECUTORS=1 test-spec-modes
make test-stage1-report
make NATIVE_EXECUTORS=1 test-ways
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
