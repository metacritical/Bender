# Opt-in bulk normal preparation

This AI-authored benchmark library is a follow-up to the matrix attribution
diagnostic. It replaces only `fill-randn!`. The suite's scalar `randn!`,
four 25-element temporary arrays, `P`/`Q` packing, both trace pipelines,
and timing driver are untouched. When paired with `small.py`, it still
uses the **original** metered small-matrix kernel, not the experimental
SIMD kernel. No default build, canonical source, or runtime ABI changed.

`normal.py` exports `transform(source: str) -> str` independently of
`small.py` and `fill.py`. The transforms commute on canonical and
row-offset sources. Neither transforms a source on disk in place.

## Library contract

`(fill-step! dst rng state start end attempted-pairs)` fills an existing
array over `[start, end)` and returns the next output index. `state` is a
separate mutable `[has-spare, spare]` array (numeric flag `0` or `1`).
Initialize it with the suite's `randn-state`; retain it and the same RNG
while resuming the returned cursor. The module preserves the spare's bits,
including the old spare value after its flag is cleared. It does not
prefetch draws when the requested output range is full. Use exclusive
mutation of the destination, cache, and RNG.

Each attempted polar Box–Muller pair uses two **ordered** calls to
`bender_rng_double`; rejecting a pair consumes both draws and produces no
value. An accepted pair emits the first normal and caches the second.
The arithmetic uses separate binary64 operations and the same `log` and
`sqrt` as the scalar host. The build disables contraction and fast math;
explicit round boundaries cover platforms with wider FP evaluation.

The caller's attempt cap must be in `[1, 32]`. A C call attempts at most
that many pairs, regardless of rejection, and writes at most
`2 × attempted-pairs + 1` values including a possible initial spare.
Arguments are checked before mutation. The state of a rejected attempt is
fully represented by the advanced RNG; rejection may leave the cursor
unchanged. The Bender glue retries on an ordinary loop backedge.

Before each pair or cached value, the module checks the existing VM poll
budget and pending interrupt. It charges up to five credits per attempt
(two uniform calls, rejection-loop edge, and possible `log`/`sqrt`) and
up to two per cached value. When the full charge does not fit, a short
grant allows one bounded operation or returns without starting it. No C
call enters the scheduler, allocates output, or retains native pointers
across returns. This is a bounded library call, not an assertion that
the scalar and bulk paths have identical scheduler-turn counts.

## Build and verify (untimed)

Use a compatible Bender build from the same checkout/configuration. The
POSIX build helper supports a C99 compiler; AOT hosts on Darwin/Linux
should link `-rdynamic` so the module can resolve the existing Bender
symbols at execution.

```sh
python3 -B bench/micro/aot-parity/normal.py build build/normal.so
python3 -B bench/micro/aot-parity/normal.py transform perf.ben build/perf-normal.ben
export BENDER_NORMAL_PREP_MODULE="$PWD/build/normal.so"

python3 -B bench/micro/aot-parity/normal_check.py build/normal-proof --native-aot
```

`perf.ben` above can be either the upstream source or a generated
row-offset / original small-matrix source. The proof runner builds its
own modules and takes `--bender /path/to/build/bender` for an existing
runtime. It writes `normal-proof.json` plus scripts, traces and native
smoke artifacts into the new output directory. Omit `--native-aot` for
VM-only proof. The runner does not take timing samples.

The differential records all 1,000 actual trial indices, all four normal
blocks, cache and serialized RNG after **each** block, both packed
matrices, all six complete products, both 1,000-element trace vectors
and statistics, and next normal/uniform draws. The VM and native-AOT
outputs matched all 23,017 records on arm64 Darwin. The phase smoke
also confirmed actual executor entries in the prepacked replay and prep
drivers, checked all packed inputs, and compared both replay traces
against the scalar oracle.

The guard covers one and two consecutive rejected pairs, odd/even
subranges, a cached negative zero, no prefetch, and invalid calls with
unchanged RNG/cache/output. A queued peer interrupts an unfinished
8,193-value stream. Scalar code resumed from the captured RNG, spare
and cursor reproduces the entire remainder and final state; an
independent scalar fill also matches the whole stream. The guard checks
real scheduler requeues in both VM and native-AOT runs.

## Full-suite AOT result

In six position-balanced blocks on Apple M2 Pro, adding only this module
and its `fill-randn!` transform to the previous combined AOT image cut
**matrix statistics 67.854 → 53.794 ms** and **process time 0.622 → 0.538 s**.
All six blocks favored it on both metrics. The median paired ratio was
0.797 for statistics (range 0.788–0.804), and 0.864 for the process.
Julia's vendored statistics row was 3.105 ms: Bender still took **17.3×**
as long. Other rows are reported in the [complete panel](normal-panel.json);
there is still no across-the-suite parity.

Both images use native AOT with normal 200-credit timeslicing, no
desktop JIT, no PGO, the same runtime/archive and original small-matrix
kernel, and the same direct print path. The added module took 56 ms
to compile offline, excluded from execution. The [native-AOT proof](normal-proof.json)
matched all 23,017 records. All AOT arms also matched every Bender suite
answer, the printed bytes and the full large DGEMM product and inputs.

```sh
make -j4 NATIVE_EXECUTORS=1
python3 -B bench/micro/aot-parity/normal_check.py NEW_PROOF --native-aot
python3 -B bench/micro/aot-parity/panel.py NEW_PANEL --runtime . --direct-print \
  --normal-prep bench/micro/aot-parity/normal.py
```
