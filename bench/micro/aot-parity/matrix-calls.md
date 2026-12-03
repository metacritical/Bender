# Ordered matrix calls: same credits, fewer crossings

This AI-authored matrix-only experiment supports merging the **opt-in metered
amortization** after a full-suite check. It does not change the default module
or establish parity with Julia. The timed A/B arms used the same native AOT
executable and runtime archive, bulk normal fill, row-offset port and scalar
matrix arithmetic; only the loaded module differed. The default module's
machine-code text still matches `a22098ad8` on this host.

## Method and checks

The amortized module makes one reservation per productive call, bounded by
`remaining - 1` and a hard cap of 1,024 products. It still checks for an
asynchronous interrupt between at most 20 products. On an interrupted grant
it settles only the completed products, one credit each; a pending interrupt
at entry commits nothing. The next ordinary Bender backedge or call trips
the quantum. Hosts without the poll view keep the original path. No runtime,
quantum configuration, SIMD, arithmetic order or demanded work changed.

Native AOT matched all **23,017** oracle records: 1,000 trial indices, input
blocks, RNG and cached-spare state, both trace vectors and statistics, and
all six products per trial. Both metered arms executed the generated
`randmatstat`, `gram!` and `matmul!` executors. A real queued peer interrupted
the product and resumed it to exact completion (44 → 43 scheduler resumes
in the witness). A separate injected host-interrupt check stopped after 20
products, debited exactly 20 credits, and verified no debit with an interrupt
already pending.

| Exact-proof work | Original | Amortized |
|---|---:|---:|
| Products / credits | 21,000,052 / 21,000,052 | 21,000,052 / 21,000,052 |
| Native calls | 219,395 | 112,585 |
| Reservation room checks | 2,594,836 | 112,563 |
| Separate async checks | — | 1,486,308 |
| Reservations / room denials | 1,825,414 / 769,422 | 112,563 / 0 |
| Max products per call / between interrupt checks | 128 / 20 | 198 / 20 |
| Scheduler resumes in a timed 1,000-trial call | 111,363 | 110,289 |

The 0.96% reduction in scheduler resumes is consistent with fewer Bender
wrapper call/backedge polls, not loss of product credits. At 200 credits per
quantum, the 21 million products alone account for about **105,000 quantum
round trips**; prep and wrapper work add to that. The larger call cap removes
extra native calls inside a quantum, not those turns.

## Matrix-only timings

Apple M2 Pro, Apple Clang 21, one warm-up then one sample in each fresh
process. Each comparison used 12 alternating AB/BA pairs. Host load was
variable (one-minute load about 4.2 at the start and 5.8 after the A/B and
clock pairs); the receipt retains all samples, including two slow original
samples. The paired median is not a claim of full-suite speedup.

| Comparison | Median ms, A → B | Median paired ratio | Wins |
|---|---:|---:|---:|
| Original → amortized | 56.719 → 42.912 | 0.755 | 12/12 |
| Amortized → amortized + workspace reuse | 43.214 → 40.838 | 0.946 | 11/12 |

Six **separate instrumented pairs** put inclusive C time at **137.8 → 138.7
ns/native call**, or **16.6 → 138.7 ns/successful reservation** when normalized
by grants. Each new grant covers much more work; these are not the costs of
empty calls or individual budget checks. Sparse timing of reservation
bookkeeping (including denied attempts) read **20.3 → 39.5 ns/transaction**
before subtracting the floor (one clock window in A, two in B). After
calibration both estimates were about **2 ns**, too close to the floor for
a precise API-latency claim. The uninstrumented pairs are the speed evidence.

**Never scored — sensitivity only, changes accounting, not a candidate.**
Charging `ceil(products / 64)` per grant reduced the matched median from
**45.090 to 20.933 ms** and scheduler resumes from **110,289 to 5,514**.
It kept all product bits but charged only 330,004 of 21,000,052 products
in the proof. Its roughly 24 ms improvement estimates the headroom of a
different metering policy on this setup; it is not an isolated scheduler
cost or a fair candidate gain.

Against Julia's historical **3.105 ms** suite row, safe amortization still
takes about **13.8×**, and about **13.2×** with workspace reuse. Even the
noncomparable coarse sensitivity takes **6.7×**. Call batching therefore
helps, but eliminating extra calls inside a quantum does not eliminate the
105k product-driven turns or the remaining arithmetic, prep and VM work.

## Reproduce and hand off

Matrix-only diagnostic (omit `--pairs` for untimed checks):

```sh
make NATIVE_EXECUTORS=1 build/bender build/libbender.a build/bender.h
python3 -B bench/micro/aot-parity/matrix_calls.py build/matrix-calls-run \
  --pairs 12 --clock-pairs 6 --workspaces --sensitivity
```

Parent's full-suite command, from a checkout with this commit and the
runtime built as above (or substitute the path of the same built runtime):

```sh
python3 -B bench/micro/aot-parity/panel.py build/matrix-calls-full-panel \
  --runtime "$PWD" --normal-prep bench/micro/aot-parity/normal.py \
  --direct-print --matrix-calls --cycles 2
```

This adds the metered `combined_amortized` arm alongside `combined_normal`;
two cycles balance the seven-arm order. Neither workspace reuse nor the
coarse sensitivity is selected by this command. No full-suite panel was
run here.

[Path-free matrix-only receipt](matrix-calls.json) ·
[Separate never-scored sensitivity receipt](matrix-calls-SENSITIVITY-NEVER-SCORE.json)
