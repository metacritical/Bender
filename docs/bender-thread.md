# Pipeline macros in `bender.thread`

The AI-authored `bender.thread` library exports four macros. The examples
use `thread` as the local alias. None of the four names shadows a
builtin; `thread/new` and `thread/join` still operate on OS threads.

```clojure
(import bender.thread :as thread)

# :enabled can legitimately be false. A missing key yields nil.
(thread/some-> {:enabled false} (get :enabled) not)  # true
(thread/some-> {}               (get :enabled) not)  # nil

(defn scale [x center? double?]
  (thread/cond-> x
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
a runtime pipeline object or require a JIT. From a source checkout, use
`BENDER_PATH="$PWD/lib"` to try the installed import spelling.

**Migration:** Use `(import bender.thread :as thread)` to keep existing
`thread/` call sites. The older `bender/thread` path still loads the same file.
