# Core collections and lazy sequences

This AI-authored extended core follows the user's direction: reuse Bender's
existing functions and macros, add portable operations where they differ or
are missing, and keep host libraries separate. It runs as ordinary Bender in
source and AOT images. The bootstrap installs missing public helpers at
top level. Existing names keep their Bender behavior, including eager
`map` on arrays. The compiler special form `fn` stays intact.

```bender
(nth (vector 10 20) 1)              # => 20
(transduce (dedupe) + 0 [1 1 2])    # => 3
(read-string "(+ 1 2)")             # => the form (+ 1 2), unevaluated
```

Use a qualified call when the contracts differ. For example, `clj/map`
can produce a lazy sequence or a transducer:

```bender
(import bender.clj.core :as clj)

(clj/vec (clj/take 5 (clj/map inc (clj/range))))
# [1 2 3 4 5]

(def xf (comp (clj/map inc) (clj/filter even?) (clj/take 3)))
(clj/transduce xf (clj/completing +) (clj/range))
# 12
```

The registered core is embedded, so `build/bender script.ben` works from
the checkout without a library-path override. Both spellings of `reduced`
share the same marker, so `(clj/reduced? (reduced 1))` returns `true`.
See [modules and calls](module-namespaces.md) for the library-name and alias rules.

## How the extended core is built

`core.ben` is a small facade. `reuse.ben` exports existing bindings such as
`assoc`, `str`, `deref`, `comp`, and `->>` without wrapping or duplicating
them. `base.ben`, `sequences.ben`, `transducers.ben`, `collections.ben`,
and `functions.ben` implement the distinct contracts. The syntax macros
in `syntax.ben` lower to ordinary Bender forms.

| Area | Names |
|---|---|
| Sequence access | `seq`, `first`, `rest`, `next`, `nth`, `nthnext`, `second`, `last`, `empty?`, `count` |
| Lazy operations | `concat`, `interleave`, `split-at`, `split-with`, `drop-last`, `reductions`, `tree-seq`, `flatten`, `range`, `repeat`, `repeatedly` |
| Composable transforms | `map`, `map-indexed`, `mapcat`, `cat`, `filter`, `remove`, `keep`, `keep-indexed`, `take`, `drop`, `take-while`, `drop-while`, `take-nth`, `distinct`, `dedupe`, `interpose`, `partition-all`, `partition-by` |
| Running transforms | `reduce`, `reduced`, `unreduced`, `completing`, `transduce`, lazy `sequence`, and `into` |
| Collections | `vector`, `list`, `conj`, `contains?`, `find`, `keys`, `vals`, `peek`, `pop`, `update`, `update-in`, `update-keys`, `update-vals`, `merge-with`, `reduce-kv`, `group-by`, `frequencies`, `replace` |
| Higher-order functions | `constantly`, `juxt`, `fnil`, `every-pred`, `some-fn`, `memoize` |
| Qualified syntax variants | `let`, `fn`, `defn`, `if-let`, `when-let`, `if-some`, `when-some`, `for`, `doseq`, `loop` |
| Also available directly | `condp`, `when-first`, `when-not` |

`clj/map`, `clj/filter`, and `clj/take` produce lazy results even over ordinary Bender
tuples. Maps contribute `[key value]` entries. A `nil` element is not the
end of a sequence. `seq` returns nil for empty input; `rest` returns an
empty iterable instead. Stateful transducers get fresh state for each
application. `transduce` and transducing `into` run through completion.
Lazy `sequence` buffers the outputs of each reducer step; an individual
step must finish before it can expose its outputs. In particular, use the
collection arity of `mapcat` to stream an unbounded inner sequence, or
use a downstream `take` inside the transducer. If a lazy transducer fails,
it retains prior realized output but rethrows rather than replaying a step
that may already have mutated its state.

## Use plain Bender syntax where it already works

Use ordinary `let` for normal bindings. Use `clj/let` when you need the
portable binding patterns: positional `&` and vector `:as`, or associative
`:keys`, `:strs`, `:syms`, `:or`, `:as`, and `{local key}`. Patterns may
nest. The initializer is evaluated once. Defaults follow Bender's eager
`get` arguments and nil-as-absence rule.

```bender
(import bender.clj.core :as clj)
(clj/let [[x & tail :as whole] [1 2 3]
          {:strs [label]} {"label" "sample"}]
  [label x (clj/vec tail) whole])
# => ["sample" 1 [2 3] [1 2 3]]

(clj/into [] (clj/for [x [1 2] y (clj/range) :while (< y 2)] [x y]))
# => [[1 0] [1 1] [2 0] [2 1]]
```

The qualified `fn` and `defn` support these patterns, arity clauses, and
`:pre`/`:post` checks. `clj/doseq` shares `clj/for`'s modifiers but runs
eagerly for effects.

<!-- AI-authored by OpenAI GPT-6.3 Astra. -->

Bender has [proper tail calls](clojure-style.md#tail-calls-and-recur),
including named and mutually recursive calls. A nonempty `:post` check
needs the result of the body, so a call producing that result is outside
tail position.

For Clojure compatibility, `clj/loop` creates a local function that
`recur` can call in tail position. Initializers run in order. Supply one
new value per binding pair, even when a pattern binds several names:

```bender
(clj/loop [n 5 total 0]
  (if (= n 0) total (recur (- n 1) (+ total n))))
# => 15
```

The optional `recur` form also targets the current fixed-arity function
or clause. The compiler checks tail position and arity and rejects spliced
arguments. A nested function introduces its own target. A binding named
`recur` shadows the special form. Unqualified `loop` keeps Bender's
iteration syntax.

## Compatibility boundaries

This is an extended Bender core, not an exhaustive `clojure.core` port.
The remaining gaps are intentional boundaries or separate projects:

| Clojure feature | Bender status |
|---|---|
| `;` comments, `#_`, `#?` / `#?@`, `@x` | Supported by the default reader. Conditionals select the first `:bender` or `:default` branch; other branches must still be readable. Mutable literals such as `@[]` keep their Bender meaning. |
| `#(...)`, `#{…}`, syntax quote, `^` metadata | Still Bender reader syntax: `|` for shorthand functions, `~` for quasiquote, `,` for unquote, and `#@` for splice. |
| `ns`/`:require`, namespaced auto-resolving keywords | Use Bender `import` with a [registered library name or file path](module-namespaces.md); there is no Clojure `ns` form or auto-resolving keyword syntax. |
| Persistent lists, vectors, sets, sorted maps, transients | Not implemented; use tuples, dictionaries, and memoizing sequences. `clj/list` returns a lazy sequence, not a separate list type. |
| Nil keys or stored nil map values, structural equality across collection types | Bender dictionaries and equality keep their existing rules. Lazy views do not snapshot mutable collections. |
| `defprotocol`, `deftype`, `reify`, JVM interop, STM and Vars | Not implemented by this library. Bender records, exact-key multimethods, and same-VM atoms have separate documented contracts. |
| JVM numeric classes, arbitrary precision, character and regex contracts | Keep Bender numbers, bytes, and parsing libraries. |

When you pass a file path directly to `bender`, `.ben`, `.clj`, and `.cljc`
all use the same reader. The extension does not select a Clojure evaluator
or add those extensions to Bender's module lookup.

See [built-in Clojure-style forms](clojure-style.md) for existing Bender
counterparts. Use an import alias (`:as clj`) rather than replacing the bare
default names in a Bender module.

### Evaluation on demand

Bare `map` returns a fully computed array for ordinary collections and stays
lazy when its first input is a lazy sequence. Use `clj/map`, `clj/filter`,
and `clj/take` to defer work even for ordinary collections. For example,
`(clj/vec (clj/take 3 (clj/map f xs)))` calls `f` at most three times.
When the consumer is a reduction, compose the transducer arities and call
`clj/transduce` to avoid materializing intermediate sequences.

## Where UI, ML, and hardware belong

| API | Responsibility |
|---|---|
| `bender.clj.core` | Portable language and collection APIs. No UI or accelerator dependency. |
| `bender.ui` | Reserved and importable; no widgets, lifecycle, or renderer yet. |
| [`bender.ml`](ml.md) | Model operations, losses, gradients, and optimizers. |
| [`bender.math.linalg`](ml.md) | Tensors, numerical operations, transfers, and device capabilities. |

Dialect code imports the same [ML and linear algebra modules](ml.md) as
ordinary Bender. Nothing in this core library imports them.

## Reader migration

Replace the old `;form` splice with `#@form`. In a quasiquote, replace
`,;forms` with `,#@forms`. The long spelling `(splice form)` also works.
`;` now starts a comment anywhere outside literals. Existing `#` comments
still work except for the reserved `#@`, `#_`, and `#?` dispatch prefixes.
Rename bare symbols that start with `@`: `@value` now means `(deref value)`.
In a `match` pattern, use `@name` in place of `(@ name)`.

## Verification

`make NATIVE_EXECUTORS=1 test` discovers the portable, extended, and syntax
regressions (`test/suite-clj-{portable,extended,syntax}.ben`), the
[checked `recur` cases](../test/suite-recur.ben) and the
[small-stack tail-call tests](../test/suite-self-tail-jump.ben).
`make NATIVE_EXECUTORS=1 test-aot-clj` also checks parity across the
interpreter, plain AOT, and native AOT; it needs a working native C toolchain.
`make NATIVE_EXECUTORS=1 test-install-aot` checks the same public import
from a staged Make installation on POSIX hosts.

`make test-clojure-compat` uses Python 3, `curl`, and GitHub access to run six unchanged
`.cljc` namespaces from a pinned revision of the
[Clojure test suite](https://github.com/clojurenative/clojure-test-suite).
The AI-authored runner in `test/clojure-compat/` verifies the upstream files and
supplies a test-local `ns` / `clojure.test` adapter. To run offline, pass
`CLOJURE_TEST_FILES=/path/to/test/clojure/core_test` from that revision.
This gate covers `and`, `or`, `if-not`, `if-some`, `when-some`, and `loop`.
