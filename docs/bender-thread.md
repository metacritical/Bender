# Threading values through a pipeline

Use the core threading macros directly. Choose `some->` when a missing
value should stop the pipeline and `cond->` when each step has its own test.

```clojure
# :enabled can legitimately be false. A missing key yields nil.
(some-> {:enabled false} (get :enabled) not)  # true
(some-> {}               (get :enabled) not)  # nil

(defn scale [x center? double?]
  (cond-> x
    center? (- 10)
    double? (* 2)))
(scale 13 true true)  # 6
```

`some->` inserts the value first; `some->>` inserts it last. Both stop on
**nil only**. The seed, each reached step, and its other arguments are
evaluated once; skipped steps do not evaluate their arguments. A bare
function name is a one-argument step. Core `-?>` / `-?>>` currently
short-circuit on false as well as nil, so these forms aren't aliases.

`cond->` and `cond->>` take test/form pairs. Tests run once from left to
right. A false test skips its own form, not the subsequent tests. Tests are
ordinary expressions: the value is threaded into the form, not the test.
With no steps, all four macros return the original value.

These macros expand to ordinary bindings, tests and calls. They do not add
a runtime pipeline object or require a JIT.

**Migration:** The separate `bender.thread` library was removed. Delete
its import and drop the alias from these four macros. For example,
`(thread/some-> x inc)` becomes `(some-> x inc)`. Keep `thread/new`
and `thread/join` qualified when working with OS threads.
