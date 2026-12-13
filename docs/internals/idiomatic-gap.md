# Idiomatic Clojure-style ports: the speed gap (task I1)

AI-authored (agent-generated). Direction came from the user: agent-written Bender
"feels like a kernel driver or C, not Clojure", so every extended benchmark
now has a first-class `<name>-idiomatic.ben` next to the existing imperative
source (`bench/micro/extended/<name>/bender/`). The ports use `let`, `defn`
(multi-arity where natural), destructuring, `if-let`/`when-let`, `cond`, `->`/`->>`,
`reduce`, `map`/`filter`, `mapv`, `doseq`/`dotimes`, `defrecord`, and plain tail
calls for iteration. They do not use `var`, `set`, `while`, `+=`, `++`, C-style
`for` or numeric `:hint`s. The existing files were not modified. The gap is a
compiler problem to be fixed later; nothing here was made imperative to be fast.

Each idiomatic port gives byte-identical output (nbody, spectral-norm and
opensimplex within the manifest tolerance, json-serde by md5 lines) at the check
and bench sizes, native and interpreter. `idiomatic-compare.sh REPO [bench|check]
[names]` (beside `records-compare.sh`) reprints the instruction table.

## Results (bench size, instructions retired, `--native --no-auto-pgo --no-jit`)

Single thread, `BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_NUM_THREADS=1 BENDER_JIT=off`.
Ratio = idiomatic / current.

| benchmark | native current | native idiomatic | native ratio | interp current | interp idiomatic | interp ratio | RSS MB native (cur -> idiom) |
|---|---|---|---|---|---|---|---|
| binarytrees 16 | 24.8G | 44.0G | 1.8x | 22.4G | 40.1G | 1.8x | 117 -> 47 |
| merkletrees 16 | 27.5G | 64.3G | 2.3x | 25.0G | 59.8G | 2.4x | 155 -> 117 |
| nbody 8e6 | 27.4G | 4071.6G | **149x** | 273.2G | 3943.6G | 14.4x | 11 -> 88 |
| spectral-norm 2800 | 8.0G | 420.7G | **52x** | 195.8G | 381.4G | 1.9x | 12 -> 31 |
| fannkuch-redux 10 | 10.8G | 798.7G | **74x** | 50.2G | 727.8G | 14.5x | 11 -> 28 |
| nsieve 12 | 10.0G | 290.1G | **29x** | 62.1G | 317.1G | 5.1x | 83 -> 790 |
| lru 1000 1e7 | 98.3G | 123.6G | 1.3x | 93.8G | 114.1G | 1.2x | 33 -> 29 |
| coro-prime-sieve 1500 | 1.07G | 5.56G | 5.2x | 0.99G | 5.14G | 5.2x | 38 -> 41 |
| json-serde sample 10000 | 12.0G | 48.2G | 4.0x | 14.0G | 38.1G | 2.7x | 85 -> 301 |
| sha256 400 | 20.1G | 995.6G | **50x** | 598.0G | 878.8G | 1.5x | 41 -> 38 |
| opensimplex 16 | 4.65G | 175.8G | **38x** | 107.2G | 159.2G | 1.5x | 14 -> 25 |

Reading the table: the idiomatic versions run at roughly the *interpreter* speed
of the imperative ones. Where the imperative source is kernelized (nbody,
spectral-norm, fannkuch, nsieve, opensimplex, sha256 under `--native`) the
idiomatic port gets none of that, so the native column shows the cost of losing
the native tier (30-150x) and the interp column shows the cost of the idiom
itself (1.2-14x). Allocation-heavy idiom costs (tuples, records, closures) are
the 14x nbody and fannkuch interp rows.

## Native skip reasons (`BENDER_EXEC_DEBUG=1`, build-time `native-skip` lines)

Nearly every idiomatic function is skipped:

* `param type not in the ABI set: unknown` for any function whose parameters
  are records, tuples, destructured values or untyped closure arguments
  (all of `binarytrees`, `merkletrees`, `nbody`, `spectral-norm`, `sha256`,
  `opensimplex`, `json-serde`, `lru` helpers).
* `return type not proven` (`dot`, `lcg-next`).
* `zero-arity: no ABI inputs` for every closure thunk (`main`, `(fn [] ...)`).
* `loop requires resumable VM quantum polls` for the tail-recursive helpers
  (`skip-ws`, `string-end`, `next-perm`, `run`, `go`, `zero-fill`...). Several of
  these still get a `native-executor` (`next-perm`, `go`, `run`, `skip-ws`,
  `string-end`, `parse-array-items`, `zero-fill`), the rest run as bytecode.
* The anonymous closures passed to `reduce`/`mapv`/`filter` are always skipped
  (`param type ... unknown`).

The imperative versions get their natives from `:hint` metadata on `defn`s and
from primitive-typed `for` loops; the idiomatic code has neither.

## Where the extra cost goes (`sample PID 3`, top of stack)

Top three ratios: nbody 149x, fannkuch 74x, spectral-norm 52x (sha256 50x and
nsieve 29x sampled too).

1. **GC marking of materialized `range`** (nbody, nsieve). `(reduce f x (range
   8000000))` allocates an 8M-element array that stays live for the whole run, so
   each minor/major collection re-marks it: `bender_mark` 563 of ~900 samples
   for nbody, 579 of ~900 for nsieve, plus `_tlv_get_addr` (the allocation path).
   nsieve peaks at 790 MB against 83 MB. `range` is eager; a counting iterator
   would remove the whole row.
2. **Closure calls** (spectral-norm, sha256, opensimplex, fannkuch):
   `bender_fiber_funcframe`, `bender_env_detach` and `run_vm` dominate. Every
   inner `reduce` step calls an anonymous closure through `run_vm`; the
   `(fn [s j] ...)` environments get detached per outer iteration. In
   spectral-norm the closure body `(+ s (* (A i j) (v j)))` is the whole
   kernel, and it runs as bytecode, boxed.
3. **Iterator protocol** (`bender_in`, `bender_next_impl`, `bender_core_range`):
   reduce over a range steps through the generic `in`/`next` protocol per
   element (spectral-norm 90+47 samples, opensimplex 68).
4. **Allocation / destructuring**: each `sha256` round builds an 8-tuple and
   destructures it; `nbody` builds a 7-field record per pull (5x4 per step, plus
   `mapv` tuples); `fannkuch` `mapv`s a fresh tuple per flip; each step is a
   `gcalloc`, `memmove`, and later sweep (`bender_record_new`,
   `bender_array_ensure`, `_platform_memmove`). The tree/lru/json rows are
   mostly this and only 1.3-4x.
5. **Lazy-seq steps**: coro-prime-sieve is 5.2x: each candidate passes through up to
   one `filter` lazy seq per prime, every step a cached cell and a
   `lazy-seq/pull` call, versus a fiber switch.

## Missing or buggy Clojure-style forms (not fixed, repros)

* `assoc` on a `defrecord`: `(defrecord P [a]) (assoc (P 1) :a 2)` raises
  `expected a collection, got <P ...>` (from `src/clj/maps.ben`). Records have
  only mutating `put`, so immutable updates must call the constructor with all
  fields (merkletrees, nbody).
* `nth` is not defined: `(nth [1 2 3] 1)` gives `compile error: unknown symbol nth`;
  use `(coll i)`/`(get coll i)`.
* `#(...)` is not an anonymous function: `#` starts a comment. Use `(fn [x] ...)`
  or `|(...)`.
* `(range)` over a huge count is eager (see cause 1).
* No `recur`/`loop` Clojure-style: iteration is tail calls; local recursive
  helpers via `letfn` (`go` in fannkuch) are not native-executor-eligible by
  name (`executor target go has no retained top-level defn` at mkimage).

## Places where mutation stayed, and why

* `nsieve`: the flag buffer is mutated by `put` inside `doseq`. Clojure would use
  a transient or `boolean-array`. A persistent bit vector would be O(n) per `assoc`.
* `lru`: the intrusive list links and cache header are updated with `put` on
  records. Bender has no persistent maps (`assoc` is O(size)), so an immutable
  update would be O(1000) per operation x 2e7 operations; Clojure programmers
  would use a `LinkedHashMap` here as well.
* `json-serde`: a local `buffer` collects a string while decoding escapes.
* `sha256`: the padded message is a local `buffer`, and the message schedule is an
  array filled with `array/push` inside `reduce` (transient-style).
* `coro-prime-sieve`: the mechanism changed from fibers to lazy seqs (the demand-driven
  filter chain is the same; fiber/resume/yield has no Clojure-style spelling).
* Everything else (binarytrees, merkletrees, nbody, spectral-norm, fannkuch,
  opensimplex) is fully immutable, with no `var`/`set`/`while`/`for`.
