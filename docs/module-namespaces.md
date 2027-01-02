# Modules, namespaces, and calls

Bender uses **dots in public library names** and **a slash to qualify a binding**.
This AI-authored convention follows the project owner's direction: a library
name is a logical identifier, not a directory tree.

## Names available at startup

Every ordinary module inherits the built-in core. Use `nth`, `vector`,
`transduce`, `read-string` and `push!` directly. The original qualified
operations such as `array/push`, `string/trim` and `math/sqrt` also work.

```bender
(def items (into-array [1 2]))
(push! items 3)
(array/push items 4)
(import array)                  # the existing array/ bindings stay in place
(import bender.array :as a)
(a/peek items)                  # => 4
(import bender.core :as core)
(core/nth items 0)              # => 1
```

`bender.core` exposes the unqualified core. `bender.array`, `bender.string`
and `bender.math` expose the corresponding qualified groups. Bare imports
of `array`, `string` and `math` fall back to those groups after ordinary
module lookup. Repeated imports reuse their bindings.

For a file, `(use ./helpers)` imports its public names without a prefix.
`(import ./helpers :prefix "" :only [score])` limits that to `score`.
Unqualified imports can shadow existing names. In particular, use an alias
for the Clojure variants to keep Bender's ordinary `map`, `let` and `fn`.

## Qualified calls

```bender
(import bender.clj.core :as clj)
(clj/mapv inc [1 2 3])  # => [2 3 4]
```

- `bender.clj.core` is a registered library name. `module/namespaces` lists
  the names Bender ships. The registry maps exact names to loader targets;
  there is no general dot-to-slash conversion.
- `src/boot/module-namespaces.ben` holds the registry. For example,
  `(import bender.plot :as plot)` resolves to `bender/plot` and makes
  `plot/histogram` available. The [ML guide](ml.md) explains how the
  tensor, training, differentiation and plotting libraries fit together.
- [Structural specs](clj-spec.md) are another opt-in library:
  `(import bender.clj.spec :as s)`. Use `(import bender.reader :as reader)`
  for experimental source parsing, `(import bender.spec.stateful :as st)`
  for operation traces, `(import bender.spec.modes :as modes)` for
  execution-mode comparison and `(import bender.spec.tester :as t)`
  for [generated functional tests](clj-spec.md#generated-functional-tests).
- `clj` is the local alias. `clj/mapv` is one symbol. A call has the usual
  `(callee arg …)` syntax; `/` is qualification, not a separate call
  operation. It works the same for functions and macros.
- Without `:as`, an import of a registered name uses the full name as
  its qualifier, for example `(bender.clj.core/mapv inc [1 2 3])` after
  `(import bender.clj.core)`. The API search uses these full names; the
  individual library pages show the alias used by their examples.

## Loading a file

Use paths when you mean files. Dots in actual filenames remain literal.

```bender
(import ./data.cleaner :as cleaner)
(cleaner/trim-row [" Ada "])
```

Extensionless `./` and `../` paths resolve relative to the importing source.
For an exact file, pass its absolute path including the extension. The same
resolver serves `(require "bender.clj.core")` and `(require "./data.cleaner")`.
`require` returns the module environment; `import` adds its bindings to the
current environment. A registered name and a legacy loader path that resolve
to the same file share the existing module cache. Use dotted names in new
code that imports Bender's public libraries; older slash paths remain
supported for compatibility. Project files can use path imports and choose
logical local aliases, such as `:as acme.cleaning`, regardless of file
layout. There is no project-wide namespace registry or manifest format yet.

## No dot-based call syntax

`clj.mapv` is not a qualified call. Bender also does not use dot syntax for
instance methods. A receiver method is `(:method receiver args…)`; a field
read is `(get receiver :field)`. Those are operations on values, not
namespace lookups. Built-in bindings such as `math/abs` follow the same
slash convention and need no import.
