# Reusing the six product buffers: matrix-only diagnostic

AI-authored opt-in port experiment. Allocate the Gram, square and fourth
power buffers for each of the two small-matrix shapes once per
`randmatstat` invocation instead of once per trial. The original metered
matrix module still writes every cell, beginning each dot product at
`+0.0`. The normal generator, packing, trace accumulation and scheduler
configuration are unchanged. The optimization is private to this
benchmark; the workspace buffers never escape the function.

Both AOT images matched all 23,017 records from the existing normal-fill
proof, including all six products per trial, both traces, both statistics
and the RNG state. In eight alternating matrix-only pairs, preallocation
won all eight: **54.634 → 52.274 ms** by medians (paired geometric time
ratio 0.941). Scheduler task counts remained close: 111,363 → 111,332
with the same budget. This is **not** a full-suite gain and does not
explain most of the difference from Julia's ordered kernel.

```sh
python3 -B bench/micro/aot-parity/reuse-products.py NEW_OUTPUT --pairs 8
```

Use the initial untimed run without `--pairs` for just the bitwise check.
[Samples, program hashes and trace digests](product-workspaces.json).
