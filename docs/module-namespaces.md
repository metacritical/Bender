# Modules, namespaces, and calls

Bender uses **dots in public library names** and **a slash to qualify a binding**.
This AI-authored convention follows the project owner's direction: a library
name is a logical identifier, not a directory tree.

```bender
(import bender.clj.core :as clj)
(clj/mapv inc [1 2 3])  # => [2 3 4]
```

- `bender.clj.core` is a registered library name. `module/namespaces` lists
  the names Bender ships. The registry maps exact names to loader targets;
  there is no general dot-to-slash conversion.
- [Structural specs](clj-spec.md) are another opt-in library:
  `(import bender.clj.spec.alpha :as s)`.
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
