# Clojure-style forms in Bender

AI-authored (agent-implemented). Direction and requirements came from the
user; the code is in `src/clj/*.ben`, loaded into the
core image at boot, so every name below is available with no import.

The rule behind all of it: Clojure's look and API, Bender's semantics. Nothing
that existed changed meaning. Where a Clojure name collides with an existing
Bender name, the Bender meaning wins and the Clojure behaviour has a different
name (listed at the end).

## Immutable and mutable: the one rule

Structs and tuples are immutable; tables and arrays are mutable. The new
functions never mutate their first argument and return a collection of the same
family:

| first argument | result |
|---|---|
| struct | new struct |
| tuple | new tuple |
| table | **a new table** (a copy, prototype kept). It is never frozen, so the result is mutable like the input |
| array | a new array (a copy) |
| nil | a struct for `assoc`/`dissoc`, a tuple for `conj`/`into` |

Copying tables is deliberate: `assoc` behaves the same on every type and you
never have to ask whether the argument was changed. If you want to change a
table in place, use `put`, `update`, `update-in`, `put-in`, which are
unchanged. As everywhere in Bender, a nil value means "absent": `(assoc m :k nil)`
removes `:k`.

## Destructuring

| Clojure | Bender |
|---|---|
| `(let [{:keys [a b]} m] ...)` | same (already worked) |
| `(let [{:keys [a] :or {a 5}} m] ...)` | same (already worked) |
| `(let [{:keys [a] :as whole} m] ...)` | same; `:as` binds the whole value in `let`, `fn` params and `defn` params. It accepts a pattern too. |
| `(let [[x & more] v] ...)` | same (already worked) |

`:as` is the whole-value binding only when the same pattern has a `:keys`
vector. A pattern without `:keys` keeps the older meaning, "bind `(get m :as)`",
because `import*` relies on `(def {:as as :prefix p} args)`.

## Multi-arity `defn` and `fn`

```
(defn f
  ([x] ...)
  ([x y] ...)
  ([x y & more] ...))

(fn self ([n] (self n 1)) ([n acc] ...))
```

A clause is a parenthesized form led by a bracketed parameter vector. A form is
multi-arity only when EVERY form from the parameter position on is a clause and
there are at least two of them, so an old-style `(defn f ([a b] c) body)` (a
parenthesized parameter list with a destructured first parameter) and a lone
`(fn ([a b]))` keep their old meaning. Calls are routed on argument count: a
fixed clause wins on an exact count, otherwise the variadic clause (`& rest`)
with the largest fixed prefix that fits. A count nobody accepts raises
`arity mismatch in f: got 3 arguments, takes 1 or 2`. Two clauses of the same
arity are an error at expansion time, and a clause with an empty body returns
nil. Destructuring parameters and tail calls work in clauses. Single-arity
`defn` and `fn` expand and compile exactly as before.

Limits: `&opt`, `&named` and `^type` hints are not available in multi-arity
clauses (use `& more`). The expansion is `fn/multi`, a reserved name; one
function receives its arguments as a tuple and a `case` on the count selects
the clause. That costs a tuple per call, so a multi-arity call is about three
times a single-arity call (tens of nanoseconds); hot inner loops should call a
single-arity function.

## Definitions and binding forms

| Clojure | Bender | Notes |
|---|---|---|
| `declare` | `declare` | makes vars bound to nil, marked as declared. The first `def`/`defn` of that name in the same scope fills the var (plain or multi-arity; at top level it keeps its `:private`, docstring and hints). The same scope means the same environment at top level, or the same body when `declare` is used inside a function or a whole file is compiled as one unit by `--aot`. so `(declare f) (defn g [] (f)) (defn f [] 1) (g)` is 1. After that one fill the name behaves like any other: a later `defn` makes a fresh binding, as all Bender redefinitions do. A local `defn` inside a function body, and a definition in a module that imported the name, never fill it. Declaring a name the environment already defines leaves its value alone. |
| `letfn` | `letfn` | `(letfn [(f [x] ...) (g [y] ...)] body)`, mutually recursive; specs may be multi-arity |
| `doseq` | `doseq` | `(doseq [x coll y other :when t :while t :let [a 1]] body)`; dictionaries yield `[k v]`; returns nil |
| `dotimes` | `dotimes` | `(dotimes [i n] body)` |
| `when-some`, `if-some` | same | test is `(not (nil? v))`, so `false` and `0` count as present |
| `cond->`, `cond->>` | same | |
| `some->`, `some->>` | same | |
| `atom`, `swap!`, `reset!`, `compare-and-set!` | same (already existed) | atoms are tables |
| `@a` / `(deref a)` | `(deref a)` | `@` is Bender's mutable-literal reader (`@[]`, `@{}`), so deref is a function only |

## Map functions

| Clojure | Bender | Notes |
|---|---|---|
| `assoc`, `dissoc`, `assoc-in` | same | never mutate; see the table above |
| `update` | **`adjust`** | `(adjust m k f & args)`. `update` already exists and mutates its argument, and keeps doing so |
| `update-in` | **`adjust-in`** | `update-in` already exists and mutates tables and arrays, and keeps doing so |
| `get`, `get-in` | same (already existed) | |
| `select-keys` | `select-keys` | struct in, struct out; table in, new table out |
| `zipmap` | `zipmap` | gives a struct (`zipcoll` gives a table) |
| `reduce-kv` | `reduce-kv` | `(f acc k v)`; indexed values give `[index value]` |
| `hash-map` | `hash-map` | gives a struct |
| `merge` | `merge` (unchanged) | gives a new table, as before |

## Collection functions

| Clojure | Bender | Notes |
|---|---|---|
| `conj` | `conj` | tuple gives a tuple with the items **appended**; array gives a new array with them pushed (the original is untouched); struct and table accept `[k v]` pairs or dictionaries; nil gives a tuple |
| `into` | `into` | two arguments only; same families as `conj`; a dictionary source gives `[k v]` pairs when the target is not a dictionary |
| `mapv`, `filterv` | same | return tuples |
| `vec` | `vec` | tuple of any iterable |
| `str` | `str` | `nil` contributes nothing |
| `some?` | `some?` | |
| `rest` | `rest` | tuple stays a tuple, array gives an array, bytes give a string, other iterables go through `drop`; `(rest nil)` is `[]` |
| `second` | `second` | |
| `sort-by` | `sort-by` | now also takes a tuple and returns a new sorted tuple; on arrays it still sorts in place |
| `distinct` | `distinct` | already worked on tuples |

Bender has no list type, so `conj` always appends (Clojure appends to vectors
too, but prepends to lists).

## What is deliberately different

* **`(:k m)` is a method call**, not a lookup: it calls the function stored under
  `:k`, passing `m` first. Look up with `(m :k)` or `(get m :k)`.
* **No `recur`.** Bender has real tail calls; write the call.
* **`loop`, `for`, `seq`, `set`, `next`, `range`, `update`, `merge`, `keep`,
  `partition`, `every?`, `count`, `repeat`, `first`** keep their existing Bender
  meanings: `loop` is the multi-verb loop macro, `for` is the C-style counting
  loop, `seq` is the comprehension macro, `set` is assignment, `next` is the
  iteration-protocol function, `update` mutates, `keep` is map-and-drop-nil,
  `every?` takes one collection, `count` takes a predicate. Clojure's
  versions are reached through the names above (`doseq`, `dotimes`, `adjust`,
  `adjust-in`).
* **No lazy sequences yet.** Clojure's lazy sequences (`lazy-seq`, `cons`,
  `iterate`, endless ranges) are being finished separately and are not part of
  this library yet; `map`, `filter` and the other sequence functions are
  unchanged and eager.
* **`deref` is a function**; `@` is the mutable-literal reader.
* **No persistent structures.** Structs and tuples are the immutable values;
  `assoc` and friends copy. Cost is O(size) per call.
* **`conj` appends** to tuples (no list type).
* **Tables are copied** by `assoc`/`conj`/`adjust`; use the mutating functions
  when you mean to mutate.
