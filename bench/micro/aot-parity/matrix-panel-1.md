# Native AOT parity campaign: first matrix panel

AI-authored performance experiment under user direction. On Apple M2 Pro,
all four Bender executables used one native-AOT runtime and the same default
200-credit scheduler. The baseline is the earlier row-offset port with the
two scalar fills kept in the VM. No desktop JIT, PGO or root-turn reuse. Each
scored process discarded one warm-up, measured five calls, and reported the
minimum per workload; the table is the median of five position-balanced
blocks. Julia 1.13.4 used one Julia thread and one OpenBLAS thread.

| Warm workload (ms) | Baseline | Bulk fill | Ordered typed matrices | Combined | Julia |
|---|---:|---:|---:|---:|---:|
| Fibonacci | 0.547 | 0.567 | 0.550 | 0.545 | 0.0246 |
| Integer parsing | 0.151 | 0.155 | 0.152 | 0.148 | 0.0447 |
| Mandelbrot | 0.196 | 0.202 | 0.194 | 0.192 | 0.0405 |
| Quicksort | 2.324 | 2.376 | 2.305 | 2.306 | 0.2553 |
| Pi sum | 8.120 | 8.424 | 8.115 | 8.142 | 4.4406 |
| Matrix statistics | 466.683 | 477.419 | **68.529** | 68.965 | 3.1305 |
| Matrix multiply | 105.546 | **13.584** | 117.731 | 14.081 | 39.7077 |
| Print to file | 22.061 | 22.371 | 21.433 | 21.661 | 5.6149 |
| **Whole process (s)** | **3.741** | **3.274** | **1.383** | **0.742** | **1.989** |

- Bulk fill took **12.9%** of the baseline row time (median paired ratio).
  The combined arm beat Julia's vendored multiply row in all five blocks
  (0.344–0.355× elapsed time). This is a **port-level** result; Bender uses
  Accelerate and Julia uses OpenBLAS. It does not isolate compiler effects.
- Ordered typed matrices took **14.7%** of baseline matrix-statistics time
  (median paired ratio). The combined arm is still **about 22×** Julia.
  Rebuilding an image can affect other rows: the typed-only build, which
  does not change the multiply source, had a 117.7 ms multiply median
  against 105.5 ms baseline.
- The combined whole process beat Julia on this suite. That is not parity
  for the individual rows. The legacy ports differ in output work and RNG
  streams; the [task tree](../../../docs/internals/aot-parity-tree.md) also
  requires a matched-output run before declaring parity. The separate
  direct-formatting change is **not** included in this panel.
- Emit and link took 1.665–1.840 s per Bender executable. The shared
  small-matrix module was built offline in another 80 ms. None of that is
  included in the process row.

All four binaries reproduced the eight exact VM answers and every one
of the 1,177,795 print bytes. The forwarding witness checked all 8 MB of
initial zero output, both full input matrices and the entire 8 MB product
(24 MB of matching recorded bytes). The independent small-matrix gate
matched all 14,017 records including both trace vectors, both statistics
and the RNG state; it confirmed service of a queued peer while a 20×20
product was unfinished. The optimized ports are explicit library calls,
not transparent compiler optimizations or a change to the canonical suite.

See the [scored receipt](matrix-panel-1.json). Build with
`make -j4 NATIVE_EXECUTORS=1`, then run
`python3 -B bench/micro/aot-parity/panel.py NEW_OUTPUT --runtime .`
from the campaign checkout; this is separate from the frozen Benchmarks
Game campaign.
