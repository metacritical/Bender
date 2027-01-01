# Application benchmarks

Production [Bender `e52cc71ea`](https://github.com/metacritical/Bender/commit/e52cc71ea133fe639b4929bfc9301576e9060cab)
finished within 7% of optimized C on the geometric mean at both input
sizes on an Apple M2 Pro. Individual results varied widely. On the main
inputs, Bender took about a quarter of Clang `-O3`'s time on reverse
complement and more than twice its time on Fannkuch.

Rust led four of the five comparable programs. Bender took 171.057 ms
on binary trees against Rust's 266.914 ms. On Mandelbrot and spectral
norm it took about 7% more time than Rust, and on reverse complement
it took 2.44 times as long. All four configurations ran again in the
same session. The [earlier multilingual run](#earlier-multilingual-run)
has its own timings and ranks.

## Comparisons by language

Each row uses only programs with comparable implementations for that
pair. Times are geometric means of program medians, in **milliseconds
per process**, including startup, I/O and exit. A negative change means
Bender took less time. A win means a lower median for that program.

| Inputs | Comparison | Programs | Bender ms | Peer ms | Bender time change | Bender wins |
|---|---|---:|---:|---:|---:|---:|
| Main inputs | Rust | 5 | 197.439 | 167.146 | +18.12% | 1/5 |
| Main inputs | Clang -O2 | 7 | 202.477 | 210.456 | -3.79% | 2/7 |
| Main inputs | Clang -O3 | 7 | 202.477 | 209.981 | -3.57% | 2/7 |
| Held-out sizes | Rust | 5 | 114.950 | 90.864 | +26.51% | 1/5 |
| Held-out sizes | Clang -O2 | 7 | 94.342 | 89.143 | +5.83% | 2/7 |
| Held-out sizes | Clang -O3 | 7 | 94.342 | 88.806 | +6.23% | 2/7 |

**Common five** includes binary trees, Mandelbrot, reverse complement,
N-body and spectral norm. The C comparison also includes FASTA and
Fannkuch. **†** marks a difference that excludes a measurement from
comparisons and ranks. Clang `-O2` represents C in the ranks; `-O3` is
a separate control. A dash means there was no comparable peer.

## Main inputs

| Program | Input | Bender | Rust | Clang -O2 | Clang -O3 | Bender rank |
|---|---:|---:|---:|---:|---:|---:|
| FASTA | 700000 | 124.081 | 93.950† | 80.943 | 80.554 | 2/2 |
| Binary trees | 16 | 171.057 | 266.914 | 233.612 | 231.873 | 1/3 |
| Mandelbrot | 1600 | 170.274 | 158.847 | 160.295 | 160.897 | 3/3 |
| Reverse complement | FASTA 400000 | 35.129 | 14.396 | 138.151 | 138.495 | 2/3 |
| K-nucleotide | FASTA 400000 | 565.424 | 224.125† | 199.199† | 196.809† | — |
| Regex-redux | FASTA 400000 | 93.863 | 296.119† | 1,343.853† | 1,341.607† | — |
| N-body | 5000000 | 250.199 | 194.653 | 235.973 | 235.228 | 3/3 |
| Spectral norm | 5500 | 1,171.990 | 1,098.047 | 1,112.240 | 1,105.013 | 3/3 |
| Fannkuch | 10 | 374.762 | 176.029† | 166.388 | 166.375 | 2/2 |
| Common five | — | 197.439 | 167.146 | 267.033 | 266.451 | 2/3 |

## Held-out sizes

| Program | Input | Bender | Rust | Clang -O2 | Clang -O3 | Bender rank |
|---|---:|---:|---:|---:|---:|---:|
| FASTA | 360001 | 70.200 | 50.151† | 43.347 | 43.261 | 2/2 |
| Binary trees | 15 | 92.497 | 117.019 | 100.633 | 99.749 | 1/3 |
| Mandelbrot | 1200 | 100.363 | 90.752 | 93.790 | 92.337 | 3/3 |
| Reverse complement | FASTA 240001 | 27.672 | 10.490 | 85.036 | 83.965 | 2/3 |
| K-nucleotide | FASTA 240001 | 365.677 | 147.100† | 123.878† | 123.048† | — |
| Regex-redux | FASTA 240001 | 62.975 | 180.685† | 802.592† | 802.691† | — |
| N-body | 3000000 | 154.601 | 117.691 | 142.921 | 144.216 | 3/3 |
| Spectral norm | 3600 | 505.341 | 472.425 | 478.884 | 478.799 | 3/3 |
| Fannkuch | 9 | 47.214 | 20.214† | 18.785 | 18.856 | 2/2 |
| Common five | — | 114.950 | 90.864 | 140.593 | 139.801 | 2/3 |

The same executables processed smaller inputs without retraining.
Smaller inputs reduce the work for every language. For example, Fannkuch
visits 362,880 permutations at size 9 and 3,628,800 at size 10.

## Earlier multilingual run

The earlier [Bender `163384f66`](https://github.com/metacritical/Bender/commit/163384f66d2e3fcc1070c1104042527e182cd00c)
run included Common Lisp and Ruby. Bender ranked second behind Rust
on the common five at both sizes. Use the results within each session:
even unchanged binaries can have different timings between sessions.
Small differences such as 0.046 ms on Mandelbrot can change order.

### Earlier main inputs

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

### Earlier held-out sizes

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
ran sequentially with one worker. Both sessions used one warmup per
configuration and size. The current run alternated sizes and rotated
launch order over eight timed rounds. Each configuration ran twice in
each position. All 576 timed processes and 72 warmups passed their
output checks. The earlier run used four timed rounds per size, main
inputs first. No one-minute load sample exceeded 12. The monotonic
timer excluded compilation, training and output hashing.

- Both Bender revisions used Stage 1, production whole-program optimization, generated C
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

For `163384f66`, separate instrumented runs confirmed native execution in all eight
ranked Bender programs at both sizes. Five main inputs and three held-out
sizes hit branches marked by feedback. Regex-redux had no Bender
instrumentation run. YJIT reported instructions on eight programs and
zero on regex-redux at both sizes. These checks describe the replays;
the timers ran with the counters disabled.

## Check the results

Download medians, output checksums and exclusions for the
[current comparison](../bench/results/applications-e52cc71ea.json) or the
[earlier run](../bench/results/applications-163384f66.json).
Run `python3 bench/application_report.py --check` from the repository
to recompute the table ranks and geometric means from those medians.
This check needs Python 3.10 or newer. It does not rerun the benchmarks.
See the [compiler](compiler.md) and [architecture](architecture.md)
guides for how Bender selects native code and returns to the VM.

Bender is a one-developer, AI-assisted project directed by Pankaj
Doharey and derived from Janet. The comparison and analysis were
AI-authored by OpenAI GPT-6.3 Astra.
