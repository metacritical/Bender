# Bender cheat sheet

## 01 · The language

**Quick reference** · Bender forms look like Clojure. The reader, collections,
and runtime are Bender's. Examples are AI-authored.

### Start here

```sh
make
build/bender                # REPL
build/bender example.ben    # run source
build/bender -e '(+ 2 3)'   # evaluate
```

In the REPL: `(doc map)`, `(all-bindings)`. Source files use `.ben`.

### Values and literals

```bender
[1 2]       # immutable tuple
@[1 2]      # mutable array
{:k 1}      # immutable struct
@{:k 1}     # mutable table
@"abc"      # mutable byte buffer
:k          # keyword
```

`nil` and `false` are falsey. Strings are immutable bytes. `;` and `#` start line
comments; `#@`, `#_`, and `#?` are reader prefixes.

### Look up and update

```bender
(def m {:score 1})
(def newer (adjust m :score inc))
[(m :score) (get newer :score)]
# => [1 2]
```

`assoc` and `adjust` copy; `put` and `update` mutate. `(:k obj)` calls a method,
not a map lookup. Map values of `nil` behave as absent.

### Functions and arity

```bender
(defn bonus
  ([x] (bonus x 1))
  ([x n] (+ x n)))
[(bonus 4) (bonus 4 3)]
# => [5 7]
```

Use `& more` for rest args, `&opt` for optional positions, or `&named` for
keyword args in single-arity functions.

### Bind and destructure

```bender
(let [{:keys [x] :or {x 5} :as m}
      {:name "Ada"}
      [y & more] [2 3 4]]
  [x (m :name) (+ y (length more))])
# => [5 "Ada" 4]
```

`def` and `let` bind without reassignment. `var` binds a name that `set` can change.

### Control flow

```bender
(var total 0)
(for i 1 5 (+= total i))
(if (> total 9) :large :small)
# => :large
```

`for` excludes the upper bound. `each` iterates values. Named and mutual
tail calls reuse the frame. Optional `recur` checks tail position and
arity for the current fixed-arity function or `clj/loop`.

### Pipelines and collections

```bender
(->> (range 1 6)
     (filter odd?)
     (map |(* $ $))
     (reduce + 0))
# => 35
```

`->` inserts first; `->>` inserts last. `|` makes a short function (`$` is its first argument).

### Code as data

```bender
(defmacro unless-zero [n body]
  ~(if (not (zero? ,n)) ,body))
(unless-zero 2 (+ 3 4))
# => 7
```

`'` quotes, `~` quasiquotes, `,` unquotes, and `#@` splices. A backtick delimits
a long string.

### Coming from Clojure?

- `@a` reads as `(deref a)`. `@[...]`, `@{...}`, and other mutable literals
  still work; use `@ (expr)` to dereference the result of a call.
- Tuples and structs are immutable but aren't persistent trees.
- `(map f xs)` is eager for ordinary collections. For an always-lazy map,
  import `bender.clj.core` and use its `map`.
- `&named` uses keywords: `(render "hi" :width 80)`.

## 02 · Libraries and execution

**Built-in core** · Use `(nth [2 4] 1)`, `(push! xs 3)` and
`(transduce (dedupe) + 0 [1 1 2])` directly. `array/push` remains available.
Imports choose local aliases for qualified variants and other libraries.

### Modules

```bender
(import bender.math.linalg :as la)
(import bender.ml :as ml)
(la/shape (la/eye 2))
# => [2 2]
```

Dots name registered libraries; slash qualifies calls: `la/shape`.
`(import ./helper :as h)` names a file. From a checkout, add `-m "$PWD/lib"`.

### Lazy sequences

```bender
(import bender.clj.core :as clj)
(->> (clj/range)
     (clj/map inc)
     (clj/take 4)
     (clj/vec))
# => [1 2 3 4]
```

Portable core runs on Bender without a host, UI, or accelerator dependency.

### Transducers

```bender
(import bender.clj.core :as clj)
(def xf (comp (clj/map inc)
              (clj/filter even?)
              (clj/take 3)))
(clj/transduce xf (clj/completing +)
               (clj/range))
# => 12
```

`clj/reduced` lets a reducer stop early without realizing the rest of the source.

### Records

```bender
(defrecord Point [x :f64 y :f64])
(def p (Point 2 3))
(put p :x 5)
[(Point? p) (p :x)]
# => [true 5]
```

Fields are mutable. Typed fields keep unboxed storage. Records compare by
identity with `=`; use `deep=` for field comparison.

### Typed vectors

```bender
(def xs (tvec/from :f64 [1 2 3]))
(tvec/set xs 0 9)
(tvec/to-tuple xs)
# => [9 2 3]
```

Fixed-length, raw numeric storage. Choose signed/unsigned integer or
`:f32`/`:f64` elements.

### Fibers and actors

```bender
(def ch (ev/chan 1))
(ev/go (fn [] (ev/give ch :ready)))
(ev/take ch)
# => :ready
```

Fibers can share a same-VM channel. The `proc/` API adds actor mailboxes;
`ev/thread` launches an OS thread.

### Tensors and ML

```bender
(import bender.math.linalg :as la)
(import bender.ml :as ml)
(la/to-array
  (ml/relu (la/tensor [-1 2 -3])))
# => @[0 2 0]
```

CPU by default. `la/devices` reports capabilities. `:metal` and `:mps` are
explicit Float32 choices on supported macOS builds.

### Deploy

```sh
bender build app.ben --dev -o app-vm
bender build app.ben --production -o app
./app
```

Dev embeds bytecode. Production uses WPO and C by default.
`--backend direct` targets eligible ARM64 loops. `--no-jit` disables JIT.

### Profile and measure

```sh
bender --aot app.ben --native \
  --pgo "training-args" -o app
```

Use representative inputs. Keep build, launch, first call, and warm time
separate. For Apple GPUs, report transfers separately. `bender.ui` is
reserved and has no widgets yet.
