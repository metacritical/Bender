# Portable `bender.clj.core`

The first AI-authored slice of Bender's Clojure-style core library, following
the user's requirement that the library be independent of the host backend.
It runs as ordinary Bender on the interpreter and AOT images. It imports
no Java, Dart, native library, or GUI code and changes no default Bender
bindings or reader syntax.

```bender
(import bender/clj/core :as clj)

(clj/vec (clj/take 5 (clj/map inc (clj/range))))
# [1 2 3 4 5]

(def xf (comp (clj/map inc) (clj/filter even?) (clj/take 3)))
(clj/transduce xf (clj/completing +) (clj/range))
# 12
```

From the source checkout, use `build/bender --syspath "$PWD/lib" script.ben`.
An installed Bender can find the module directly.

## What's in this slice

| Area | Names |
|---|---|
| Sequence access | `seq`, `first`, `rest`, `next`, `empty?`, `count` |
| Lazy operations and sources | `map`, `filter`, `take`, `drop`, `range`, `repeat`, `repeatedly` |
| Strict tuple results | `vec`, `mapv`, `filterv` |
| Reduction | `reduce`, `reduced`, `reduced?`, `ensure-reduced`, `unreduced` |
| Transducers | `map`, `filter`, and `take` in their one-argument forms; `completing`, `transduce` |

`map`, `filter`, and `take` produce lazy results even over ordinary Bender
tuples. Maps contribute `[key value]` entries. A `nil` element is not the
end of a sequence. `seq` returns nil for empty input; `rest` returns an
empty iterable instead. `reduce` supports two and three arguments, calls
the zero-argument reducer for empty input with no initial value, and
stops on `reduced`. Stateful transducers get their own state each time
they are applied to a reducing function.

## Compatibility boundaries

This is not a port of the full `clojure.core` namespace. It deliberately
uses Bender's lazy sequence and tuple values. It does not implement
Clojure's persistent lists, vectors, sets, or map equality and nil-key
semantics. Ranges use Bender binary64 numbers rather than arbitrary
precision, and bytes are Bender bytes, not JVM characters. Lazy sequences
are memoized per VM; mutable inputs are not converted into persistent
snapshots. Don't mutate an input while traversing a lazy view of it.

## Where UI, ML, and hardware belong

| API | Responsibility |
|---|---|
| `bender.clj.core` | Portable language and collection APIs. No UI or accelerator dependency. |
| `bender.ui` (proposed) | Widget syntax and lifecycle, with renderer adapters such as `bender.ui.headless`. A future Metal renderer would be separate from Metal compute. |
| `ml/` (existing) | Model operations, losses, gradients, and optimizers; for example, `ml/linear`, `ml/value-and-grad`, and `ml/adam-step`. |
| `linalg/` (existing) | Tensors, numerical operations, transfers, and device capabilities; for example, `linalg/matmul`, `linalg/to`, and `linalg/devices`. |

Dialect code should call the same `ml/` and `linalg/` APIs, not a second
implementation. CPU is the default even with `:auto`. Explicit `:metal`
and `:mps` select the [custom Metal kernel](internals/metal-f32-backend.md)
and [Apple's MPS matrix multiplication](internals/mps-f32-backend.md),
respectively, on supported macOS builds. These paths need `:f32`; not every
tensor or training operation runs on both backends. An unsupported explicit
device request fails rather than silently changing devices or precision.
`ml/compile-step` already supports CPU Float64 training and a resident
MPS Float32 graph for supported operations.

The [ANE prototype](internals/linalg-ane-prototype.md) has separate
`linalg/ane-info` and `linalg/ane-matmul` entry points. It is opt-in, uses
private APIs, and does not independently verify execution on the Neural
Engine. General tensor placement on `:ane` is not supported. `:cuda` is
currently capability metadata only.
The experimental `ml/compile-step` policy `:ane-hybrid` keeps state and
non-projection work on CPU, using the private bridge for eligible linear
products. It is not resident ANE training.

## Verification

`make NATIVE_EXECUTORS=1 test` discovers `test/suite-clj-portable.ben`.
`make NATIVE_EXECUTORS=1 test-aot-clj` also checks parity across the
interpreter, plain AOT, and native AOT; it needs a working native C toolchain.
`make NATIVE_EXECUTORS=1 test-install-aot` checks the same public import
from a staged Make installation on POSIX hosts.
