# Structural parsing with `bender.clj.spec`

This AI-authored, opt-in library validates Bender values and parses **sequences
of data**. It is modeled on part of `clojure.spec.alpha`, not a Clojure runtime
or an EDN reader. The compiler does not evaluate the input forms.

```bender
(import bender.clj.spec :as s)
(import bender.clj.core :as clj)

(s/def :example/defn-args
  (s/cat :name symbol?
         :doc (s/? string?)
         :params (s/coll-of symbol? :kind clj/vector?)
         :body (s/+ clj/any?)))

(def tokens '(add "Adds two numbers" [x y] (+ x y)))
(def parsed (s/conform :example/defn-args tokens))
# {:name add :doc "Adds two numbers" :params [x y] :body [(+ x y)]}
(s/unform :example/defn-args parsed)
# [add "Adds two numbers" [x y] (+ x y)]

(s/explain-data :example/defn-args '(add 42 [x y] (+ x y)))
# The :path points to :params and :in points to token 1.
```

- `s/cat` names captures with keywords. An unmatched `s/?` field is omitted.
  `s/alt` tries branches in order and returns `[tag value]`. `s/*` and `s/+`
  capture repeated values into tuples. They try longer matches first but can
  give back tokens needed by later parts. A match must consume the whole input.
- `s/conform` returns `s/invalid` on mismatch; `s/valid?` tests the result.
  `s/explain-data` returns a diagnostic with a spec path (`:path`) and an input
  path (`:in`); `s/explain` returns a readable string. Both return `nil` for
  valid input. Predicate functions should be pure; their errors propagate.
- `s/unform` reconstructs the token sequence as a bracket tuple, not its
  original outer array or list type. A Bender struct cannot hold a `nil`
  field; use a tagged value or a non-`nil` sentinel if the grammar needs to
  capture `nil` by name. Custom `:into` conversions on `s/coll-of` are not
  automatically reversible.
- Prefer explicit qualified keywords such as `:example/defn-args` in the
  registry. `::` is not resolved using the importing namespace. Unregistered
  spec names are errors.

## Experimental source reader

The AI-authored `bender.reader` library uses Spec twice. A stack tracks open
delimiters. On each close, `s/cat` and `s/*` match the children, including
key/value pairs for maps. `deconstruct` then matches a selected function
form and returns its fields. Neither step evaluates code.

```bender
(import bender.reader :as reader)
(def forms (reader/read-all "(defn square [x] (* x x))"))
(reader/deconstruct (first forms))
# {:op defn :name square :params [x] :body [(* x x)]}
```

`read-all` returns an array. It handles lists, vectors, maps, mutable
collections, comments, quotes, dereference, short functions, discard and
splice. It delegates individual atoms and string decoding to the native
reader. Syntax errors report zero-based byte offsets. Reader conditionals
(`#?` and `#?@`) require `parse-all`. The experimental reader lacks
incremental input and tuple source maps. The compiler and REPL continue
to use the native reader.

`deconstruct` accepts simple single-arity `defn` and `defmacro` forms
with an optional docstring, or anonymous `fn` forms. Supply a bracketed
parameter list of symbols and at least one body form. The grammar checks
shape only; it does not resolve names or check arity. Unsupported shapes
raise an error. Quoted forms stay data.

**Migration:** Change `bender.clj.spec.alpha` imports to `bender.clj.spec`.
Use `s/invalid?` to test failures instead of comparing a literal keyword.
From a checkout set `BENDER_PATH="$PWD/lib"` when running the examples.

## Reproduce the checks

Run `make -j4 all`, `build/bender test/suite-spec-reader.ben` and
`make test-aot-clj` from the project root. The reader suite compares
forms against `parse-all`, including the bootstrap and reader sources.
For isolated builds, Docker needs network access for Debian packages and
emulation support when the host and target architectures differ:

```sh
bash test/reader-docker.sh linux-arm64
bash test/reader-docker.sh linux-amd64
bash test/reader-docker.sh windows-amd64
```

The Windows target cross-compiles with MinGW-w64 and runs the executable
under Wine. The Windows CI jobs cover MSVC on Windows hosts.
