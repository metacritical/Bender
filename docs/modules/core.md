The core names need no prefix: `map`, `assoc`, `defn`, `str` and the rest are
available in every program. Special forms (`def`, `fn`, `if`, `do`, `set`,
`while`) are here too. Structs (`{:k v}`) and tuples (`[x y]`) are immutable.
Tables (`@{}`) and arrays (`@[]`) are mutable and change in place.

Use `nth`, `vector`, `transduce`, `read-string` and `push!` directly.
`(import bender.core :as b)` also gives you `b/nth` and `b/map`.
For entries marked `clj/`, use `(import bender.clj.core :as clj)`.
Only distinct variants have separate entries: `map` eagerly returns an
array for array input, while `clj/map` returns a lazy sequence. Shared
helpers such as `clj/nth` are documented once under `nth`.

`some->`, `some->>`, `cond->` and `cond->>` need no import. Existing
programs using `(import bender.thread :as thread)` can keep their
qualified calls. `thread/new` and `thread/join` operate on OS threads.

The Clojure-style forms are part of the core too: `defn` with several arities,
`letfn`, `doseq`, `dotimes`, `cond->`, `some->`, `when-some`, `if-some`,
`assoc`, `adjust`, `into`, `conj`, `select-keys` and the other names in the
Clojure-style reference (docs/clojure-style.md). The rule behind them is
Clojure's look and API with Bender's semantics. Map lookup is `(m :k)` or
`(get m :k)`, never `(:k m)`. The immutable update is `adjust`, because
`update` mutates in Bender. Recursion is a real tail call and there is no
`recur`.

Here is a short cart summary built from core forms and the threading macros:

```bender
(defn order-total [lines]
  (->> lines
       (map |(* ($ :qty) ($ :price)))
       (reduce + 0)))

(def cart
  [{:sku "A1" :qty 2 :price 250}
   {:sku "B2" :qty 1 :price 1200}])

(cond-> {:items (length cart)}
  (> (order-total cart) 1000) (assoc :discount :bulk)
  true (assoc :total (order-total cart)))
```
