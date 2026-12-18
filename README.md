# Bender

<img src="https://static.wikitide.net/greatcharacterswiki/thumb/c/c5/BenderBendingRodr%C3%ADguez.png/600px-BenderBendingRodr%C3%ADguez.png" alt="Bender Bending Rodríguez" width="168" align="right">

Bender is a dynamic Lisp with a bytecode VM, a native compiler, and
Clojure-inspired library forms. Write and debug code in the REPL, run `.ben`
scripts directly, or ship a standalone executable. Fibers, actors, C FFI,
and numeric libraries are part of the runtime.

Bender is maintained by Pankaj Doharey and forks [Janet](https://janet-lang.org),
created by Calvin Rose. It retains Janet's roots, not a promise of full
Janet, Clojure, or JVM compatibility.

**[Cheat sheet](docs/bender-cheatsheet.md) · [Printable PDF](docs/bender-cheatsheet.pdf) ·
[Getting started](docs/getting-started.md) · [Examples](#examples) ·
[Benchmarks](#benchmarks)**

## Get started

```sh
make
build/bender                                  # REPL
build/bender examples/quickstart/scores.ben    # prints 16
```

In the REPL, try `(+ 2 3)`, `(doc map)`, or `(all-bindings)`.
On macOS and Unix-like systems the Make build needs a C toolchain and GNU
make. See [build and install](docs/building.md) for Meson, Windows, and other
platforms.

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

### Opt into the portable Clojure-style core

```clojure
(import bender.clj.core :as clj)

(def xf (comp (clj/map inc) (clj/filter even?) (clj/take 3)))
(print (clj/transduce xf (clj/completing +) (clj/range)))  # 12
```

From the checkout, run `build/bender -m "$PWD/lib" examples/quickstart/lazy-pipeline.ben`.
[`bender.clj.core`](docs/clj-core.md) reuses Bender functions and adds opt-in
collection, transducer, and syntax helpers. Programs that don't import it
keep the same default bindings.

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
   type analysis and can use profile data from real runs. In one matched
   record N-body comparison, integrated changes cut retired instructions
   from **171.48 billion to 30.64 billion**. The same panel found instruction
   regressions in record Merkle trees and LRU. These were counts, not elapsed
   times. [Record results](docs/recovery/goose.md#2).
3. **Guarded specialization at runtime.** On supported builds, a small JIT
   handles eligible hot arithmetic functions not already covered by AOT.
   The experimental ARM64 loop JIT is opt-in. Verified AOT takes priority,
   and unsupported code or failed guards continue in the VM.

See the [compiler walkthrough](docs/compiler.md) for examples next to the C
the compiler actually emitted, or the [JIT guide](docs/jit.md) for policies
and backend support. Compiler/runtime work and measurements cited here
are AI-authored or AI-run, under the project maintainer's direction.

## Benchmarks

Selected rows from the **17 December 2026** [CPU comparison](bench/results/hot-loop-ef017bec6/README.md)
on an Apple M2 Pro. Values are medians in **milliseconds**, lower is better.
The two Bender source modes use the same build and differ only in the loop
JIT setting. Native AOT is prebuilt and runs with the JIT hard-disabled.
Warm rows exclude launch; whole-process rows include it. The machine was
not quiet, and all timed Benchmarks Game blocks were load-flagged. These
are coverage and cost measurements, not quiet-host language rankings.

| Workload | Scope | Loop off | Loop JIT | Native AOT | Julia | C | Rust | SBCL |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Pi sum | Warm | 45.666 | 5.249 | 4.478 | 4.477 | 4.631 | 4.687 | 4.535 |
| Scalar Mandelbrot | Warm | 0.379 | 0.100 | 0.048 | 0.042 | 0.041 | 0.039 | 0.048 |
| Float64 matrix multiply | Warm | 94.322 | 92.885 | 93.288 | 42.555 | 43.287 | 43.828 | 6,306.470 |
| Game Mandelbrot | Whole process | 1,719.827 | 607.899 | 288.076 | 1,094.816 | 181.818 | 182.752 | 234.539 |
| Extended nsieve | Whole process | 3,625.836 | 1,963.500 | 619.779 | 1,025.362 | 285.922 | 318.806 | 1,013.730 |
| Game fannkuch | Whole process | 3,237.295 | 3,899.665 | 662.239 | 495.732 | 182.063 | 232.727 | 236.962 |

Pi sum shows why specialization helps a covered loop. Fannkuch shows why
the loop JIT is still opt-in: it compiled none of that workload, and a
separate paired check attributed **28.02% more retired instructions** to the
opt-in path overall. The stock Float64 matrix kernel remains substantially
slower than the Julia, C, and Rust references. See the full tables and
[reproduction instructions](bench/results/hot-loop-ef017bec6/NOTES.md)
for all workloads, port differences, and timing boundaries.

**Apple GPU, separately:** For a 1000 × 1000 **Float32** product in the
[companion test](bench/results/hot-loop-ef017bec6/README.md#apple-matrix-hardware),
warm Metal took **6.704 ms** resident and **16.461 ms** with upload and
readback; MPS took **2.010 ms** resident and **5.277 ms** with transfers.
This is not the CPU Float64 workload above. ANE was not run in that test.

**Million-hop trampoline wave, December 18:** On the same M2 Pro, with
fresh processes and five runs per mode, native-image Bender fibers took
**2,461 ms** in-process, versus **2,346 ms** for single-scheduler Go,
**2,995 ms** for Erlang, and **878 ms** for Rust/Tokio. Bender's source
fibers with auto JIT took **2,514 ms**, and the audit found zero JIT
entries. The lower Bender AOT median does not by itself show a native-code
speedup. This is a serial chain on a non-quiet host, not parallel throughput.
[All modes, phase timings, and samples](bench/results/wave-refresh-534d1a714/README.md).

Historical comparisons: [December 6 full language panel](bench/micro/results/2026-12-06/table.md) ·
[ttfx terminal rendering](docs/internals/ttfx-results-2026-11-28-b08173f0a.md) ·
[million-hop fiber wave](bench/micro/trampoline-wave-screen/README.md).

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
