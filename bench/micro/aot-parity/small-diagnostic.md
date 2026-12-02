# Unscored small-matrix attribution

This AI-authored diagnostic follows up on the panel's 68.529 ms
`matrix_statistics` result for the typed port. It does not rebuild or modify
the panel. Its matrix-only driver has a different top-level workload and
must not be substituted into the scored table. The default `small.py`
module build and the original benchmark transform still select the original
kernel.

## Run

Use the same runtime build and compiler as the panel. From the repository
root, with `build/bender`, `build/bender.h`, and `build/libbender.a` available:

```sh
# Exactness, emitted code and scheduler checks only. No timing samples.
python3 -B bench/micro/aot-parity/small_diag.py build/tile-proof --native-aot

# Only after confirming that the parent panel is idle.
python3 -B bench/micro/aot-parity/small_diag.py build/tile-diagnostic \
  --native-aot --timing-confirm-idle --samples 7

# Optional sensitivity and instrumented C clocks, separately labelled.
python3 -B bench/micro/aot-parity/small_diag.py build/tile-attribution \
  --native-aot --timing-confirm-idle --samples 7 \
  --sensitivity-no-meter --clock-breakdown
```

Use `--bender /path/to/build/bender` to point at another compatible build.
Omit `--native-aot` for VM-only checks. Assembly checks support AArch64 and
x86-64; the results below are from arm64 Darwin. The runner saves generated
sources, binaries, assembly, and `unscored.json`. Timing, when enabled,
launches one process at a time in rotated case order, with a warm-up and a
collection before the sample.

## What the comparisons mean

| Comparison | What it tests |
| --- | --- |
| `full` | Original row-offset RNG/packing, both matrix pipelines, both trace vectors, and the original first-vector statistic. |
| `replay` | The same products and traces, using all 1,000 exact `P`/`Q` input pairs prepared outside the timed region. `full` versus `replay`, with `prep` as a cross-check, estimates the role of Bender RNG and packing. |
| `prep` | Generate and pack the same 1,000 input pairs; no products. It retains all packed blocks, so its allocation lifetimes differ from those of `full`. Do not add or subtract these phases as an exact accounting identity. |
| `tile-scalar` versus `tile-simd` | Arithmetic/memory comparison with identical tiling, Bender wrapper, room checks, charging and completed products. Only the four-column inner arithmetic differs. |
| `original` versus `tile-scalar` | Combined effect of cursor/addressing and reservation changes with the same per-product charging. Does not isolate those two changes from each other. |
| `*-CLOCK-INSTRUMENTED/full` | Inclusive time inside the module (argument validation, polling, arithmetic and writes), versus outside it (Bender wrapper, RNG/pack, stats, and scheduler). Per-call clock reads and counters perturb this measure; compare with the corresponding uninstrumented sample, not the scored panel. |
| `sensitivity-NO-METER` | **Never score.** Same SIMD path keeps its asynchronous checks and chunk bounds but omits the native poll charges. Compare same-phase time and `tasks-run`/event-poll counts against `tile-simd`. This changes resumes and batch boundaries; it measures combined sensitivity to charging and scheduling, not the cost of a scheduler turn in isolation. |

## Code and proof

Both tiles do four adjacent columns with each cell still accumulating in
increasing `k`, from `+0.0`, with non-fused binary64 operations. A product
cursor is decoded once at C entry; row/tile/lane advances need no per-cell
division or remainder. Each reservation checks the existing VM poll state
and charges one credit per product. When the existing poll view is
available, it can size a reservation to the budget with one room check,
without retrying smaller reservations. The old bounds still apply: at most
128 products per C call and 20 between interrupt checks. Short grants can
stop partway through either a row of four lanes or a dot product. No VM or
scheduler changes are required.

The proof runs a fresh row-offset bytecode oracle, compares all 14,020
records (including a four-column signed-zero, cancellation and FMA witness)
against every module, and independently compares the replay's two
full bitwise traces, return statistic, and prepacked inputs against that
oracle. It verifies actual native executor entries under `--native-aot`,
checks packed multiply and add instructions with no FMA in the SIMD arm
and no packed FP in the scalar control, and exercises a queued peer
interrupting and resuming an unfinished 20×20 product with real requeues.

On arm64 Darwin with native AOT, both metered tiles and the original
charged 21,000,116 products (including the edge-case witnesses). Both
tiles had identical counters: 219,773 C calls and 1,293,508 room checks
versus 2,593,426 checks for the original. All three scheduler witnesses
observed 44 scheduler resumes and completed all 400 outputs exactly.
The no-meter sensitivity arm matched the bits and recorded zero charges;
it was intentionally not checked for scheduler parity. These are work
counters, not performance measurements.

## Measured attribution

Medians of seven native-AOT diagnostic samples on Apple M2 Pro, with
the same runtime archive as the integrated panel. [Raw samples](small-attribution.json).

| Matrix-only diagnostic (ms) | Original | Scalar tile | SIMD tile | SIMD, no meter (sensitivity only) |
|---|---:|---:|---:|---:|
| Full, uninstrumented | 66.781 | 82.808 | **63.606** | 39.255 |
| Prepacked replay, uninstrumented | 47.955 | 63.409 | **43.832** | 20.377 |
| RNG and packing only | 17.746 | — | — | — |

The metered arms each recorded **112,445** scheduler tasks in the full
diagnostic (including requeues). SIMD beat scalar tiling but only won
about **5%** over the original metered kernel. Removing charges changed
work accounting and the number of requeues; that arm is **not** a
candidate for promotion or a Julia comparison. Its full timing still
shows that arithmetic and scheduling alone will not close the gap:
RNG/packing and native call boundaries need attention too.
