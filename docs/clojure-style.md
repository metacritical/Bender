# Clojure-style forms in Bender

AI-authored (agent-implemented). Direction and requirements came from the
user; the code is in `src/clj/*.ben`, `src/core/lazyseq*.c` and
`src/core/fn_multi.c`. Unqualified examples use the bootstrapped core.
For `clj/` examples, import `(import bender.clj.core :as clj)`.

The rule behind all of it: Clojure's look and API, Bender's semantics. Nothing
that existed changed meaning. Where a Clojure name collides with an existing
Bender name, the Bender meaning wins and the Clojure behaviour has a different
name (listed at the end).

For lazy sequence variants, transducers, and additional destructuring,
see [the extended `bender.clj.core` library](clj-core.md). Ordinary binding
forms below still use the original Bender `let`, `fn`, and `defn`.

## Core helpers without imports

| Task | Names | Example |
|---|---|---|
| Read data | `read-string` | `(read-string "[1 2]")` returns a tuple |
| Create or copy mutable arrays | `into-array`, `aclone` | `(into-array [1 2])` returns `@[1 2]` |
| Access arrays | `alength`, `aget`, `aset` | `(aget [[3]] 0 0)` returns `3`; `aset` takes one index and returns the stored value |
| Change an array | `push!`, `pop!`, `insert!`, `remove!` | `(push! xs 4)` appends to `xs`; `(pop xs)` instead returns a copy for arrays |
| Work with strings | `trim`, `starts-with?`, `ends-with?`, `includes?`, `upper-case`, `lower-case` | `(starts-with? "Bender" "Ben")` is true; case conversion is ASCII |

`read-string` uses the Bender reader. Like [Clojure's reader](https://clojure.org/reference/reader),
it returns data before evaluation. Use `parse-all` for multiple forms.
The symbol in `array/push` retains its slash; `/` alone is division.
Existing Bender reader syntax, including `|(* $ $)` for a short function,
continues to work.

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

```bender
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

Each clause is compiled as an ordinary closure. The function itself is a
dispatcher holding a table of those closures indexed by argument count, plus
the variadic clause for counts past the table (`src/core/fn_multi.c`). The VM
routes a call on the dispatcher straight to the clause: one table load, an
ordinary frame for the clause, and no allocation. This applies to every call
path (calls, tail calls, `apply`, method calls, C callbacks, fiber and ev
entry). A call whose callee is known when it is compiled, such as a top-level
`defn` called from later code, calls the clause directly. Single-arity calls
take exactly the path they took before. Stack traces show the clause's frame
and line, and calls between clauses keep their tail-call behaviour.
Multi-arity functions marshal and go into images like any function, and
`(fn/multi? f)` tells them apart. `(disasm f)` keeps the dispatcher's raw
`:min-arity 1 :max-arity 0` (no argument count enters it directly). It also
has `:multi-arity true` and `:takes`, for example `"1 or 2"`.

Entry points that choose the argument count themselves start the 0-arity
clause, or the 1-arity clause when there is no 0-arity one. Those entry
points are `fiber/new`, `ev/go`, `ev/thread` and `proc/spawn`, where
`proc/spawn` takes 0 arguments only. A function with neither clause raises
the usual catchable "must accept 0 or 1 arguments" error. `trace` on a
multi-arity function traces calls that reach it at run time. A call whose
callee is known at compile time goes straight to the clause, so it is traced
only if that clause is traced.

Limits: `&opt` and `&named` are not available in multi-arity clauses; use
`& more`. The expansion is `fn/multi`, a reserved name that cannot be rebound.

## Tail calls and recur

<!-- AI-authored by OpenAI GPT-6.3 Astra. -->

Bender supports **full proper tail calls** between Bender functions. When a
function returns a call's result directly, the callee takes over its frame.
This works for named self calls, calls through a function value and mutual
recursion. Both branches of a final `if` are in tail position. Here the two
functions alternate without growing the call stack:

```bender
(letfn [(even-step [n] (if (= n 0) true  (odd-step (- n 1))))
        (odd-step  [n] (if (= n 0) false (even-step (- n 1))))]
  (even-step 100000))
# => true
```

Bender supports full tail recursion without `recur`. The form is available
for backward compatibility with Clojure-style code and adds compile-time
checks for a **self tail call**. It also works in an anonymous function:

```bender
((fn [n total]
   (if (= n 0) total (recur (- n 1) (+ total n))))
 5 0)
# => 15
```

* The target is the innermost enclosing function, including the function
  created by `clj/loop`. A nested `fn` starts a new target. In a multi-arity
  function, `recur` stays in the current clause. Call the function by name
  to switch clauses.
* The compiler requires tail position and exactly one argument per fixed
  positional parameter or `clj/loop` binding pair. A destructuring pattern
  counts once. It rejects top-level `recur`, argument splicing, variable
  arity and calls such as `(+ 1 (recur n))` that still have work to do.
  Use ordinary calls with `&opt`, `&`, `&keys` or `&named` parameters.
* A local or environment binding named `recur` takes precedence. Calls to
  that binding follow ordinary call rules.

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
| `@a` / `(deref a)` | same | `@a` reads as `(deref a)`; `@` directly before a literal delimiter still introduces a mutable literal |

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
| `vec` | `vec` | tuple of any iterable; realizes lazy sequences |
| `str` | `str` | `nil` contributes nothing |
| `some?` | `some?` | |
| `rest` | `rest` | tuple stays a tuple, array gives an array, bytes give a string, lazy gives lazy, other iterables go through `drop`; `(rest nil)` is `[]` |
| `second` | `second` | |
| `sort-by` | `sort-by` | now also takes a tuple and returns a new sorted tuple; on arrays it still sorts in place |
| `distinct` | `distinct` | already worked on tuples |

Bender has no list type, so `conj` always appends (Clojure appends to vectors
too, but prepends to lists).

## Lazy sequences

`core/lazy-seq` is an abstract type. It is **iterable** through Bender's `next`/`in`
protocol, so everything that walks an iterable accepts one: `each`, `loop :in`,
`reduce`, `take`, `take-while`, `find`, `all`, `count`, `first`, `(s 3)`, and so on.
It is **cached**: each element is computed once, on first demand, and kept, so a
seq can be walked any number of times. It never holds more than it has realized.

| Clojure | Bender |
|---|---|
| `(lazy-seq (cons x (f ...)))` | same; the body returns any iterable (or nil), and runs once, when first needed |
| `cons` | `(cons x coll)` gives a lazy seq |
| `iterate` | `(iterate f x)` |
| `repeatedly` | `(repeatedly f)` endless, `(repeatedly n f)` |
| `(repeat x)` | **`(replicate x)`** / `(replicate n x)`: `repeat` already exists as the run-a-body-n-times macro |
| `cycle` | `(cycle coll)` |
| `(range)` | **`(ints)`**, `(ints start)`, `(ints start step)`: `(range)` is still an arity error and `range` is unchanged |
| `doall`, `dorun`, `realized?` | same; `realized?` is true once the end has been reached |

These existing functions keep a lazy seq lazy. Given a lazy seq as the
sequence argument they return a lazy seq. For every other argument they work
exactly as before (eager, with an array result). The functions are `map`
(including several collections), `filter`, `keep`, `mapcat`, `drop`,
`drop-while` and `drop-until`. The test is `(lazy-seq? x)`, which compiles to a
single VM instruction (`lazyp`).
Each cursor advances only after the mapped function or predicate succeeds, so
an error never costs an element. `take`, `take-while` and `take-until` return
arrays, so they are the usual way to turn an endless sequence into a finite
one:

```bender
(take 5 (filter even? (map inc (ints))))      # @[2 4 6 8 10]
(defn fibs [a b] (lazy-seq (cons a (fibs b (+ a b)))))
(take 8 (fibs 0 1))                           # @[0 1 1 2 3 5 8 13]
```

`(lazy-seq/new step)` is the primitive: `step` is called as `(step self)` for
each new element. It returns the element, or `self` to end. `lazy-seq/realized`
and `lazy-seq/done?` report progress, and `lazy-seq?` tests the type.

### How steps run

A step runs as an **ordinary call on the demanding fiber**. When the
interpreter reads an element that is not realized yet (`next`, `get`, `in`,
`first`, ...), it calls `lazy-seq/pull` in place of the read. That is a small
built-in function that calls the needed steps and then answers the read. As a
result:

* the step sees the caller's dynamic bindings (`with-dyns`, `*out*`);
* the GC runs normally while a step runs, so a sparse `filter` search uses
  about as much memory as a plain loop;
* a step can yield, sleep or be preempted by the `ev` scheduler like any other
  code; inside a coroutine, the element is stored when the coroutine resumes;
* a step that pulls from another lazy seq nests ordinary frames, not C frames,
  so deep chains work (5000 nested `map`s, a lazy prime sieve past the
  5000th prime);
* errors raised by a step propagate with their stack to whoever demanded the
  element. The seq keeps what it had computed and runs the step again on the
  next demand.

A read that arrives from C (a cfunction calling `bender_get`, or `apply` on
`get`/`next`) calls `lazy-seq/pull` through `bender_call`. That costs one C
level per such entry.

A seq whose step is running is *busy*. A step that demands its own seq is an
error, not a hang. While one fiber is suspended in a seq's step, demanding
that seq from another fiber raises `lazy-seq is being realized by another
fiber`. Once the owner finishes the step, or is unwound by an error, the seq
is usable again. A coroutine can yield inside a step and then never be
resumed. The seq would then stay busy for good, so `(lazy-seq/release seq)`
abandons that step and lets the next demand run it again. If the old
coroutine is resumed after all, its step's result is refused with an error.

**Forcing elements.** A read whose value is never used, such as `(get s 5)` or
`(in s 5)` on its own line, may be removed by the compiler. That was already
true for every pure read, and it means such a line realizes nothing. Use the
value, or force with `doall`/`dorun` (`(dorun (take 6 s))`). The read stays
an ordinary pure read because keeping it for every value that might be lazy
would cost every program.

A lazy seq holds closures, so it cannot be marshaled or sent across processes.
Realize it first (`vec`, `take`). Coroutines, generators and fibers are
unchanged. A fiber is one-shot; a lazy seq can be walked again.

The recursive idiom `(defn nat [n] (lazy-seq (cons n (nat (inc n)))))` is linear.
When a `lazy-seq` body or the tail of a `cons` is itself a lazy seq, the outer
seq adopts it (`lazy-seq/splice`) and keeps its own cache. It does not pull
element by element through a nest of seqs. A step made with `lazy-seq/new` may
return `(lazy-seq/splice self tail)` to do the same by hand. That call is only
allowed inside the seq's own step. A seq defined as itself, such as
`(def a (lazy-seq b)) (def b (lazy-seq a))`, raises `lazy-seq splice cycle`.

## What is deliberately different

* **`(:k m)` is a method call**, not a lookup: it calls the function stored under
  `:k`, passing `m` first. Look up with `(m :k)` or `(get m :k)`.
* **[Proper tail calls](#tail-calls-and-recur)** work with ordinary function
  calls. Use `recur` when you want the compiler to check a self tail call.
* **`loop`, `for`, `seq`, `set`, `next`, `range`, `update`, `merge`, `keep`,
  `partition`, `every?`, `count`, `repeat`, `first`** keep their existing Bender
  meanings: `loop` is the multi-verb loop macro, `for` is the C-style counting
  loop, `seq` is the comprehension macro, `set` is assignment, `next` is the
  iteration-protocol function, `update` mutates, `keep` is map-and-drop-nil,
  `every?` takes one collection, `count` takes a predicate. Clojure's
  versions are reached through the names above (`doseq`, `dotimes`, `adjust`,
  `adjust-in`, `ints`, `replicate`).
* **No persistent structures.** Structs and tuples are the immutable values;
  `assoc` and friends copy. Cost is O(size) per call.
* **`conj` appends** to tuples (no list type).
* **Tables are copied** by `assoc`/`conj`/`adjust`; use the mutating functions
  when you mean to mutate.
