# Portable `bender.clj.core`

The first AI-authored slice of Bender's Clojure-style core library, following
the user's requirement that the library be independent of the host backend.
It runs as ordinary Bender on the interpreter and AOT images. It imports
no Java, Dart, native library, or GUI code and changes no default Bender
bindings or reader syntax.

The module exports 23 bindings. It is loaded only on import, not at boot.
Prefer existing Bender functions when their behavior matches; give separate
modules to broader functionality instead of cloning all of `clojure.core`.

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

The rest of `clojure.core` was not implemented by this work. Many useful
forms already exist as [regular Bender bindings](clojure-style.md).
The remaining portable-core work includes a broader sequence and
transducer API, collection contracts, and deciding which names to expose
without changing their Bender meanings. There is no separate Clojure reader
or Java interoperability layer.

## Where UI, ML, and hardware belong

| API | Responsibility |
|---|---|
| `bender.clj.core` | Portable language and collection APIs. No UI or accelerator dependency. |
| `bender.ui` | Reserved and importable; no widgets, lifecycle, or renderer yet. |
| [`bender.ml`](ml.md) | Model operations, losses, gradients, and optimizers. |
| [`bender.math.linalg`](ml.md) | Tensors, numerical operations, transfers, and device capabilities. |

Dialect code imports the same [ML and linear algebra modules](ml.md) as
ordinary Bender. Nothing in this core library imports them.

## Verification

`make NATIVE_EXECUTORS=1 test` discovers `test/suite-clj-portable.ben`.
`make NATIVE_EXECUTORS=1 test-aot-clj` also checks parity across the
interpreter, plain AOT, and native AOT; it needs a working native C toolchain.
`make NATIVE_EXECUTORS=1 test-install-aot` checks the same public import
from a staged Make installation on POSIX hosts.
