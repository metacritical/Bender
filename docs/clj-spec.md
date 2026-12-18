# Structural parsing with `bender.clj.spec.alpha`

This AI-authored, opt-in library validates Bender values and parses **sequences
of data**. It is modeled on part of `clojure.spec.alpha`, not a Clojure runtime
or an EDN reader. The compiler does not evaluate the input forms.

```bender
(import bender.clj.spec.alpha :as s)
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

For raw text, use Bender's `peg` module or tokenize first. Use specs once
you have tuples or arrays to validate. There is no generation, function
instrumentation, or Clojure-compatible reader in this library.
