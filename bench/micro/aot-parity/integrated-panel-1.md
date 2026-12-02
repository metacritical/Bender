# One native-AOT image with both matrix changes and faster formatting

AI-authored comparison under user direction, on Apple M2 Pro. This is a new
run, not a table assembled from the earlier matrix, format and Mandelbrot
experiments. All Bender images use the new runtime formatter and opt-in
direct printing; the combined image also uses both matrix transforms. The
exact-shape Fibonacci and Mandelbrot prototypes are **not** in these images.

| Warm workload (ms) | Same-build baseline | Bulk only | Typed only | Combined | Julia | Combined / Julia |
|---|---:|---:|---:|---:|---:|---:|
| Fibonacci | 0.530 | 0.528 | 0.533 | 0.534 | 0.0236 | 22.63× |
| Integer parsing | 0.101 | 0.102 | 0.101 | 0.102 | 0.0414 | 2.46× |
| Mandelbrot | 0.190 | 0.191 | 0.188 | 0.191 | 0.0402 | 4.75× |
| Quicksort | 2.295 | 2.295 | 2.295 | 2.294 | 0.2467 | 9.30× |
| Pi sum | 7.865 | 7.851 | 7.827 | 7.835 | 4.257 | 1.84× |
| Matrix statistics | 467.140 | 466.992 | **67.961** | 68.018 | 3.119 | 21.80× |
| Matrix multiply | 104.858 | 13.323 | 117.110 | **13.303** | 39.281 | 0.34× |
| Print to file | 5.718 | 5.842 | 5.906 | 5.912 | 5.615 | 1.05× |
| **Whole process (s)** | **3.577** | **3.024** | **1.246** | **0.626** | **1.883** | **0.33×** |

The combined image beat the **vendored** Julia matrix-multiply row and
whole process in all ten blocks. It lost the print row in nine of ten,
so printing is close but not at parity. The other six rows lost in every
block. Matrix multiply still uses Accelerate versus Julia's OpenBLAS;
the ports also differ in RNG stream and some return values. This is not
the matched-work parity gate or a reason to run the trampoline wave.

Each arm occupied each launch position twice, once in each direction;
the one-minute load range was 2.20–3.38. The table shows medians of the
per-launch best of five warm calls after one warm-up, and median wall
time for process start to exit. Bender ran with the normal 200-credit
quantum, native frame executors and scalar strips, without root-turn
reuse, JIT or PGO. Julia 1.13.4 ran with one compute and one BLAS thread.
Offline build time was 1.606–1.733 s per Bender image (plus 85 ms for the
precompiled small-matrix bundle); this is excluded from the table.

All four linked executables performed verified native work and passed
the eight exact Bender result checks and all 1,177,795 print bytes.
Both matrix inputs and the entire product matched the independent
scalar-fill reference for all four arms, with all of the output
initialized to zero before DGEMM. Julia passed the vendored assertions.

```sh
make -j4 NATIVE_EXECUTORS=1
python3 -B bench/micro/aot-parity/panel.py NEW_OUTPUT --runtime . --direct-print --cycles 2
```

[Block data, artifact hashes and verification](integrated-panel-1.json).
The [task tree](../../../docs/internals/aot-parity-tree.md) tracks the
remaining iterations and the trampoline-wave gate.
