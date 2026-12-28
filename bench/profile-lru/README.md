# Opt-in Bender/C LRU profiling

This AI-authored diagnostic runs controlled variants of the extended LRU
benchmark. It generates sources and builds in a temporary directory from the
checked-in Bender and C implementations. It does not participate in canonical
benchmark runs or scoring.

## Run

From the repository root, with Python 3 and a Clang- or GCC-compatible C
compiler on a POSIX host:

```sh
# Untimed tests; requires build/bender.
python3 -B bench/profile-lru/test_profile.py
python3 -B bench/profile-lru/run.py --check --mode vm

# Native-capable AOT; also requires the normal AOT tools, archives and header.
python3 -B bench/profile-lru/run.py --check --mode native
python3 -B bench/profile-lru/run.py --mode native --size 1000 --iterations 200000 --repeat 4 > lru-profile.json
```

`--bender /path/to/checkout/build/bender` selects a different build with its
own tools and archives. `--mode aot` selects plain AOT; `--mode vm` runs the
sources with JIT disabled. `--mode native` enables Bender's ordinary native
AOT pipeline with auto-PGO disabled; functions may still fall back to the VM.
`--cc` or `CC` selects a compiler executable for both C and the AOT driver.
The C comparator builds at `-O2`. No Bender source-specific compiler switches
are used. `--size` and `--iterations` select the measured workload only; the
untimed regression uses fixed bounded cases plus the canonical check input.

The runner verifies bounded traces before recording any timings. Builds,
launches and arms run serially. One block is excluded as warmup; subsequent
blocks alternate an interleaved Bender/C order with its reverse. Use an idle
host and enough iterations to get stable per-phase samples. JSON contains
build identification, generated-source hashes, input, validation hashes,
logical counts, raw phase seconds in launch order and median within-block
ratios. Those ratios divide the first named arm by the second.

## What the controls measure

| Arm | Input inside the cache loop | Key → node index | Node storage and lifetime |
| --- | --- | --- | --- |
| `live` | Advance both LCGs and reduce the seeds to keys, as in stock | Stock hash | Stock, fresh on each put miss |
| `replay` | Read the same keys from precomputed arrays | Stock hash | Stock, fresh |
| `dense` | Replay | Array indexed by raw key | Stock, fresh |
| `reuse` | Replay | Stock hash | Reuse evicted nodes, retaining stock length updates |
| `dense-reuse` | Replay | Array indexed by raw key | Reuse evicted nodes |
| `records` (Bender) | Replay | Stock hash | Fresh `Entry` records with named fields; stock cache header |

* **Arithmetic:** C computes the LCG with `uint64_t` and reduces to 31 bits;
  Bender uses the stock exact split-seed arithmetic on doubles. Both then
  reduce by `size * 10`. `replay/live` replaces those calculations with two
  key loads, so it includes the cost of those loads. The separate
  `key_generation_s` phase covers the original arithmetic plus filling
  the preallocated key arrays. C stores `uint32_t` keys; Bender uses value
  arrays, so stores, allocation/first-touch behavior and memory footprint can
  differ. Neither contrast is a pure arithmetic latency measurement.
* **Map:** `dense/replay` and `dense-reuse/reuse` replace Bender's general
  numeric-key table or C's chained hash with direct indexing. The bounded
  key domain makes this possible. Dense backing storage reserves `10 * size`
  entries instead of using stock hash storage. The ratios include this
  change in footprint and access pattern, plus lookup, insertion and
  deletion effects. The Bender cache header still uses its original table.
* **Nodes:** `reuse/replay` and `dense-reuse/dense` retain recency operations
  and rekey the detached node at each eviction. The stock Bender node is a
  managed four-element array; the stock C node is a `malloc`-allocated `E`
  with scalar key/value, recency pointers and a bucket-chain pointer. The
  counts show the logical allocation exposure: fresh arms allocate once per
  put miss; reuse arms allocate on put misses minus evictions. The ratios
  include allocation, collector/free and slot-write effects as applicable.
  C's dense arms keep the same `E` layout. Bender's `records/replay` measures
  changing the node object and field accesses while keeping the map, header,
  and allocation policy fixed; it is not a comparison to C's struct layout.

Clocks are monotonic elapsed time around whole loops, with cache creation,
key-buffer allocation, final observation, process startup and compilation
outside the relevant phases. `live` reports zero for the absent separate
key-generation phase. Cache-loop times still include the loop, counting,
recency maintenance, runtime checks and any collector work during that loop.
Replay buffers remain live during the cache loop. These paired contrasts
are observables of the specified controls, not additive shares of stock
elapsed time or qualification results.

## Correctness gates

Each arm has a separate diagnostic build checked byte-for-byte against the
existing Python ordered-cache oracle. It checks the seed and key on every put
and get, the result or evicted key, and the complete least-to-most-recent
order after each operation. The observers check list/index invariants; replay
diagnostics retain the corresponding seeds as well as the same keys used by
the measured replay. Cases include zero iterations, capacity one, and larger
caches with both hits and evictions. The unmodified Bender and C sources
also run the canonical check input and match its hit/miss bytes.

Every measured child (including the excluded block) must match a second
independent model for its actual input: hit/miss totals, final seeds, and
final recency order. `receipt_sha256` is the hash of those agreed bytes;
`trace_sha256` contains the independently agreed bounded trace hashes. If
the requested input has a checked-in expected output, the model also checks
its hit/miss bytes against it. The measured programs do not walk the cache
per operation.
