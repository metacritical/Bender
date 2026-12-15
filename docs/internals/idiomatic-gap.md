# Idiomatic Clojure-style ports: workload audit and speed gap (I1)

AI-authored ports, runner, and audit. The user asked for Clojure-style
Bender counterparts to the eleven imperative extended benchmarks. Each
`bench/micro/extended/<name>/bender/<name>-idiomatic.ben` uses collection
operations, destructuring, records, lazy sequences, or tail calls where
they fit the workload. Local buffers and mutable links are still useful
for the same places that would use a transient, byte array, or mutable
cache in Clojure.

## Reproduce

From the repository root:

```sh
make -j4 NATIVE_EXECUTORS=1
python3 -B bench/micro/extended/test_idiomatic_compare.py
bench/micro/extended/idiomatic-compare.sh "$PWD" check --log-dir build/idiomatic-check
bench/micro/extended/idiomatic-compare.sh "$PWD" bench --log-dir build/idiomatic-bench
```

The fixture tests require Python 3.8+ and do not build Bender. The real
comparison additionally needs macOS `/usr/bin/time` with `-l` retired
instructions and max RSS. Log directories must be new; omit `--log-dir` to
get a unique directory under `TMPDIR`. Optional benchmark names after the
size select a subset.

The runner takes arguments, input working directories, expected output
files, and comparator overrides from `bench/micro/extended/manifest.json`.
It checks all four runs per row against the oracle independently: exact
bytes, finite numeric values within the specified absolute tolerance, or
the two raw-line MD5 digests for Bender JSON. One failed build or run, an
output mismatch, or absent/invalid retired-instruction and RSS counters
fails the invocation. Only complete comparisons write `results.tsv` with
absolute instructions and RSS in bytes. Build and run commands, stdout,
stderr, and raw timing receipts remain in the log directory even on
failure. The generated AOT binaries and C are built in disposable
directories.

VM uses `--no-jit`; native uses `--native --no-auto-pgo --no-jit`. Both
set `BENDER_NO_PROFILE=1`, `BENDER_LANES=0`, `BENDER_NUM_THREADS=1`, and
`BENDER_JIT=off`. Native is the hybrid image: ordinary bytecode remains
available where the compiler refuses native code. `BENDER_EXEC_DEBUG=1`
in the build records the compiler’s native skips and executor decisions.

## Paired workload audit

| Benchmark | Equivalent work and remaining representation differences |
|---|---|
| Binary trees | Same stretch and long-lived depths, trees per depth, and recursive node walk. Each node, including leaves, is one allocation; records replace two-slot arrays. The stretch tree is reported before the long-lived tree is allocated. |
| Merkle trees | Same tree builds, left/right hash traversal and addition, and stretch/long-lived recursive checks. The long-lived tree is built before the batches and hashed afterward. The immutable hash pass reconstructs one record per node; the imperative hash pass fills the existing node. This allocation difference is intrinsic to this port and can affect peak live memory. |
| N-body | Same initial bodies, momentum reduction, ten unordered pairs per step, one distance and square root per pair, both velocity updates in the same order, then position updates. Same energy sums. The port uses immutable body records and a five-body tuple instead of mutable structure-of-arrays storage. |
| Spectral norm | Ten iterations of two `AtAu` applications per iteration; the row sums, transposed row sums, and dot products preserve index order. The two independent final dot products are separate reductions. The port allocates result vectors instead of reusing three arrays. |
| Fannkuch-redux | Same countdown permutation order, flips, sign alternation, and checksum. The immutable port rebuilds tuples for flips and rotations, including copying the unchanged suffix; the baseline swaps or rotates the prefix in a reused array. This adds element-copy work proportional to tuple length during those operations. |
| Nsieve | Same three limits and byte flags, counting each marked prime and clearing every multiple from `2*i`. The port uses eager ranges for candidates and multiples; the baseline generates the indices arithmetically. |
| LRU | Same seeds and LCG arithmetic, one put then one get per iteration, same hit/miss and eviction rules. Records replace the node arrays and cache table. The hash table, length, and intrusive links still mutate in place. |
| Coroutine prime sieve | Same ascending candidates and one modulo filter per discovered prime; pulls and prints one result at a time with no extra prime demanded. Cached lazy sequence cells replace fibers, so this pair compares the algorithm and demand pattern across two different runtime mechanisms. |
| JSON serde | Same file, one parse and serialization followed by `N` independent parses and serialization in source order. Uses local append-only builders followed by tuple conversion to avoid quadratic immutable `conj`. Number formatting stops at the same first round-tripping precision. The port assembles serialized strings with maps and joins; the baseline appends to one buffer. Both emit two raw serializations; only the verifier hashes them. |
| SHA-256 | Same inputs, padding, signed-int32 operations, blocks, schedule, 64 rounds, and digest order. Logical-shift masks are precomputed and the schedule is reused per message as in the baseline. The port uses immutable round state and locally mutable padding, schedule, and digest buffers. |
| OpenSimplex | Same seed steps, permutation entries, vertex cases, four contributions, and row-major accumulation and pass totals. The immutable permutation tuples and extra-vertex result tuple add copying/allocation. |

The original branch `263e4e944` reported bench-size measurements before
this audit. In particular, its N-body port evaluated pair distances
twice, and its runner published measurements without requiring successful
builds, runs, output checks, or counters. Use a new full bench-size run for
ranking. Check-size instruction and RSS pairs alone do not establish
bench-size gaps; startup, representation, and allocation can contribute
very differently at those sizes.

## Candidate explanations to recheck at bench size

* Eager `range` allocates indices even where the imperative loop keeps
  only a counter. Nsieve and the outer N-body step reduction can keep
  large materialized ranges live.
* `reduce`, `mapv`, and `filter` use generic callbacks and iteration. The
  numeric hot loops in the imperative sources can qualify via numeric
  hints and primitive loop shapes; an idiomatic callback can remain
  boxed, even when its body computes the same arithmetic.
* Record updates in the immutable tree and body ports need constructors.
  `assoc` has no record implementation, and `assoc` on ordinary tuples
  copies them. The Fannkuch tuple copies and SHA-256 round state allocation
  are also potential costs independent of native admission.
* The sieve’s lazy cache and the baseline’s fiber scheduler are distinct
  runtime costs. A difference in this row cannot be assigned solely to
  native admission.
