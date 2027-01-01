# Application benchmarks

On an Apple M2 Pro, production Bender placed **second behind Rust** at
both input sizes across five programs with comparable implementations.
Rust led four of those programs. SBCL led binary trees, where Bender
also finished ahead of Rust. Reverse complement was Bender's largest
gap to Rust among the five.

Times are **milliseconds per process**, including startup, I/O and exit.
Lower is better. Each cell is the median of four runs. **†** marks an
implementation difference that excludes a cell from the rank. Clang
`-O2` represents C in the ranking; `-O3` is an extra control. Ranks
refer only to the configurations shown here.

**Common five** is the geometric mean of the medians for binary trees,
Mandelbrot, reverse complement, N-body and spectral norm. On those
programs Bender took 18.7% more time than Rust on the main inputs
and 24.9% more on the held-out sizes. These results describe one
machine and this set of programs. Small differences, such as the
0.046 ms between SBCL and Bender on the main Mandelbrot input, can
change order between runs.

## Main inputs

| Program | Input | Bender | Rust | SBCL | Clang -O2 | Clang -O3 | Ruby | Ruby + YJIT | Bender rank |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| FASTA | 700000 | 140.198 | 98.542† | 118.389† | 85.530 | 84.882 | 1,619.679 | 521.852 | 2/4 |
| Binary trees | 16 | 170.223 | 290.845 | 123.978 | 253.269 | 250.739 | 1,402.527 | 727.146 | 2/6 |
| Mandelbrot | 1600 | 201.764 | 176.033 | 201.718 | 180.022 | 179.913 | 7,854.588 | 2,886.336 | 4/6 |
| Reverse complement | FASTA 400000 | 37.625 | 15.106 | 83.285 | 150.357 | 148.639 | 499.230 | 505.438 | 2/6 |
| K-nucleotide | FASTA 400000 | 616.709 | 241.350† | 2,147.047 | 215.602† | 219.827† | 2,374.488 | 2,108.595 | 1/4 |
| Regex-redux | FASTA 400000 | 101.298 | 319.028† | 653.247† | 1,443.312† | 1,429.078† | 892.485† | 917.404† | — |
| N-body | 5000000 | 273.518 | 204.399 | 275.342 | 244.315 | 252.397 | 26,802.218 | 16,873.234 | 3/6 |
| Spectral norm | 5500 | 1,225.865 | 1,162.299 | 1,559.141 | 1,167.382 | 1,171.657 | 125,194.353 | 27,839.630 | 3/6 |
| Fannkuch | 10 | 391.531 | 185.080† | 227.328 | 173.614 | 174.340 | 8,147.192 | 3,694.413 | 3/5 |
| Common five | — | 212.497 | 178.994 | 245.631 | 287.236 | 288.045 | 7,132.111 | 3,463.376 | 2/6 |

## Held-out sizes

| Program | Input | Bender | Rust | SBCL | Clang -O2 | Clang -O3 | Ruby | Ruby + YJIT | Bender rank |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| FASTA | 360001 | 70.583 | 48.144† | 60.259† | 41.674 | 41.254 | 776.585 | 256.351 | 2/4 |
| Binary trees | 15 | 80.996 | 114.202 | 57.042 | 98.571 | 97.910 | 541.111 | 280.129 | 2/6 |
| Mandelbrot | 1200 | 102.004 | 89.278 | 107.678 | 90.733 | 90.663 | 4,038.790 | 1,487.607 | 3/6 |
| Reverse complement | FASTA 240001 | 22.874 | 8.629 | 51.761 | 82.035 | 82.501 | 279.249 | 278.373 | 2/6 |
| K-nucleotide | FASTA 240001 | 343.922 | 145.158† | 1,169.787 | 120.093† | 120.084† | 1,276.915 | 1,164.568 | 1/4 |
| Regex-redux | FASTA 240001 | 57.176 | 178.711† | 370.088† | 796.534† | 793.282† | 504.766† | 505.555† | — |
| N-body | 3000000 | 152.745 | 115.996 | 170.883 | 141.565 | 140.938 | 14,729.637 | 9,378.919 | 3/6 |
| Spectral norm | 3600 | 503.047 | 468.588 | 652.307 | 472.197 | 475.864 | 50,582.107 | 11,383.166 | 3/6 |
| Fannkuch | 9 | 45.280 | 19.489† | 39.281 | 19.261 | 19.258 | 715.125 | 340.713 | 3/5 |
| Common five | — | 107.746 | 86.282 | 128.794 | 137.442 | 137.482 | 3,400.507 | 1,654.161 | 2/6 |

## What each program measures

The inputs are command-line arguments, except where the input column
names a FASTA stream. Those three programs read the same file at each
size. All the programs produced the expected bytes. Matching bytes
alone cannot establish equivalent work:

- **FASTA:** Rust and SBCL construct the repeating record differently.
- **K-nucleotide:** C and Rust use different keys or update operations.
- **Fannkuch:** Rust uses library rotation and reversal.
- **Regex-redux:** matching or overlap rules differ. No equivalent peer
  is available here, so the table gives no rank.

## How the runs were made

The machine ran macOS 26.6.2 on ARM64 with 12 logical CPUs. Programs
ran sequentially with one worker. Each configuration had one warmup
at each size, then four fresh processes. Each pair ran twice in each
order. The main inputs ran first; the same executables then processed
new sizes in reverse program order. No one-minute load sample exceeded
12. The monotonic timer excluded compilation, training and output hashing.

- [Bender `163384f66`](https://github.com/metacritical/Bender/commit/163384f66d2e3fcc1070c1104042527e182cd00c)
  used Stage 1, production whole-program optimization, generated C
  and Apple Clang 21. The build flags were
  `--no-incremental --production --backend c --no-jit --shared-pgo`.
  A separate development build trained on the main inputs in an isolated
  cache with `BENDER_AUTO_PGO_MIN_CALLS=1` and `BENDER_AUTO_PGO_MIN_MS=0`.
  Six builds accepted feedback. The three stdin programs used static
  ranking. Timed processes ran with profiling and JIT disabled.
- C used Apple Clang 21 with `-fno-fast-math -ffp-contract=off`.
  Rust 1.100.1 used `-C opt-level=3 -C target-cpu=native`.
  Common Lisp used optimized compiled files loaded by SBCL 2.6.11.
- Ruby 4.0.10 ran the same sources with `--disable-gems` and either
  `--disable-yjit` or `--yjit`. Each process starts with a fresh JIT.
  The FASTA port precomputes lines by offset. Reverse complement reads
  the entire input and uses a byte lookup table.

Separate instrumented runs confirmed native execution in all eight
ranked Bender programs at both sizes. Five main inputs and three held-out
sizes hit branches marked by feedback. Regex-redux had no Bender
instrumentation run. YJIT reported instructions on eight programs and
zero on regex-redux at both sizes. These checks describe the replays;
the timers ran with the counters disabled.

## Check the results

Download the [medians, output checksums and exclusions](../bench/results/applications-163384f66.json).
Run `python3 bench/application_report.py --check` from the repository
to recompute the table ranks and geometric means from those medians.
This check needs Python 3.10 or newer. It does not rerun the benchmarks.
See the [compiler](compiler.md) and [architecture](architecture.md)
guides for how Bender selects native code and returns to the VM.

Bender is a one-developer, AI-assisted project directed by Pankaj
Doharey and derived from Janet. The comparison and analysis were
AI-authored by OpenAI GPT-6.3 Astra.
