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
| Fannkuch-redux | Same countdown permutation order, flips, sign alternation, and checksum. The baseline first copies each permutation into a scratch array and then swaps or rotates only the prefix. The port can share the starting permutation, but each flip or rotation rebuilds the whole tuple, including the unchanged suffix. |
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

## Check-size results

All 44 runs passed the manifest oracle (11 benchmarks × two sources ×
two modes). The six runner fixture tests passed, and the 22 generated AOT
build directories were verified removed. These are one-pass process
counters from an Apple M2 Pro, macOS 26.6.2, Apple clang 21.0.0, compiler
sources at `4e2d7eb36`, with the runner and ports at `c1be134f0`.
Pairs read imperative → idiomatic; RSS is in bytes.

| Benchmark | VM instructions | Native instructions | VM peak RSS | Native peak RSS |
|---|---:|---:|---:|---:|
| binarytrees | 270,964,807 → 451,559,757 | 185,933,682 → 458,779,555 | 16,105,472 → 14,925,824 | 15,646,720 → 13,910,016 |
| merkletrees | 296,199,360 → 584,711,081 | 198,924,703 → 589,261,170 | 17,629,184 → 18,399,232 | 17,055,744 → 17,514,496 |
| nbody | 100,364,517 → 311,874,091 | 68,116,350 → 313,832,967 | 12,304,384 → 15,826,944 | 11,354,112 → 14,811,136 |
| spectral-norm | 338,983,623 → 586,429,261 | 74,778,682 → 597,025,610 | 12,009,472 → 15,368,192 | 11,468,800 → 14,630,912 |
| fannkuch-redux | 108,739,917 → 741,199,488 | 76,773,767 → 764,833,775 | 11,927,552 → 23,805,952 | 11,501,568 → 23,199,744 |
| nsieve | 306,867,031 → 633,050,763 | 99,030,504 → 518,530,986 | 12,140,544 → 20,185,088 | 11,632,640 → 19,660,800 |
| lru | 148,731,289 → 173,852,200 | 152,131,296 → 183,612,590 | 12,795,904 → 12,943,360 | 12,058,624 → 12,189,696 |
| coro-prime-sieve | 67,552,181 → 87,063,488 | 72,489,546 → 92,494,031 | 13,778,944 → 12,238,848 | 12,910,592 → 11,616,256 |
| json-serde | 87,256,919 → 101,896,245 | 81,434,721 → 111,740,600 | 12,468,224 → 13,074,432 | 11,665,408 → 12,337,152 |
| sha256 | 4,397,499,814 → 5,802,291,929 | 215,683,110 → 5,343,395,613 | 12,615,680 → 22,642,688 | 12,861,440 → 21,970,944 |
| opensimplex | 6,936,191,140 → 10,622,415,458 | 352,643,097 → 10,893,834,373 | 12,271,616 → 23,658,496 | 11,370,496 → 24,018,944 |

At check size the largest native instruction ratios are OpenSimplex
(30.9×), SHA-256 (24.8×), Fannkuch (10.0×), and spectral norm (8.0×).
Fannkuch also has the largest VM ratio (6.8×), which points to workload
representation costs in addition to any missed native specialization.

## Native admission in the check run

| Benchmark | Direct kernels (imperative → idiomatic) | Executor emissions (imperative → idiomatic) | Idiomatic build observations |
|---|---:|---:|---|
| Binary trees | 0 → 0 | 3 → 0 | `bottom-up-tree` and `item-check`: unknown ABI parameter. |
| Merkle trees | 0 → 0 | 4 → 0 | `make-tree`, `cal-hash`, and `check`: unknown ABI parameter. |
| N-body | 0 → 0 | 5 → 0 | `pull-pair` and `advance`: unknown ABI parameters. |
| Spectral norm | 1 → 0 | 3 → 0 | `A`, `Au`, and `Atu`: unknown ABI parameters; `dot`: return type not proven. |
| Fannkuch-redux | 0 → 0 | 2 → 2 | `flip`, `count-flips`, and `rotate-left`: unknown ABI parameters. Executors emitted for `next-perm` and `go`; `go` has no retained top-level definition and relies on lazy attachment. Calls to `rotate-left` and `refill` were refused as executor helpers. |
| Nsieve | 0 → 0 | 2 → 1 | `nsieve`: unknown ABI parameter; executor emitted for the inner loop closure. |
| LRU | 0 → 0 | 5 → 5 | `lcg-next`: return type not proven; `run` requires resumable VM polls and receives an executor. Four record helpers receive light executors. |
| Coroutine prime sieve | 0 → 0 | 0 → 0 | `sieve` and the filter close over values without proven ABI parameters; `main` requires resumable VM polls. |
| JSON serde | 0 → 0 | 7 → 6 | Six scanner/parser loops require resumable VM polls and receive executors. The serializer and its closures lack proven ABI parameters. |
| SHA-256 | 0 → 0 | 2 → 2 | `fill-schedule` and `zero-fill` require resumable VM polls and receive executors; `round`, `process-block`, and bitwise helpers lack proven ABI parameters. |
| OpenSimplex | 0 → 0 | 3 → 0 | `noise2` has inferred double coordinates but an unknown ABI type for its permutation parameter; `contrib` and `pick-vertices` also lack proven ABI parameters. |

These are build receipts (`native-lib`, `native-skip`, and
`native-executor`), so executor emissions do not establish that every
emitted executor was attached or entered during the run. Zero-arity
thunks commonly report `zero-arity: no ABI inputs`.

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
