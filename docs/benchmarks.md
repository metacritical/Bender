# Application benchmarks

On an Apple M2 Pro, production [Bender `15a83767d`](https://github.com/metacritical/Bender/commit/15a83767decf466883f1873ac6d00b71d9c86a0f)
finished ahead of Rust on **five of five comparable main inputs** and
**three of five small inputs**. On the main spectral norm input, Bender
took 608 ms and Rust took 1,159 ms. On small reverse complement, Rust
took 11.0 ms and Bender took 12.1 ms. The [million-hop wave](#million-hop-trampoline-wave)
shows a different performance profile: creating the fibers dominates Bender's time.

## Comparisons by language

Times are **milliseconds per process**, including startup, I/O and exit.
Lower is faster. Each comparison uses the geometric mean of program
medians for that pair. A negative change means less time in Bender. A
win means a lower median. On main inputs Bender won 44 of the 50 individual
rounds against Rust; on small inputs it won 38 of 50.

<!-- comparisons -->

| Inputs | Comparison | Programs | Bender ms | Peer ms | Bender time change | Bender wins |
|---|---|---:|---:|---:|---:|---:|
| Main inputs | Rust | 5 | 126.736 | 174.934 | -27.55% | 5/5 |
| Main inputs | Clang -O2 | 7 | 111.794 | 219.433 | -49.05% | 7/7 |
| Main inputs | Clang -O3 | 7 | 111.794 | 219.380 | -49.04% | 7/7 |
| Small inputs | Rust | 5 | 71.881 | 94.873 | -24.23% | 3/5 |
| Small inputs | Clang -O2 | 7 | 54.587 | 92.859 | -41.22% | 7/7 |
| Small inputs | Clang -O3 | 7 | 54.587 | 93.073 | -41.35% | 7/7 |

<!-- /comparisons -->

**Common five** includes binary trees, Mandelbrot, reverse complement,
N-body and spectral norm. The C comparison also includes FASTA and
Fannkuch. **†** marks a variant excluded from ranks and comparisons.
Clang `-O2` represents C in the ranks; `-O3` is a separate control. A dash
means there was no comparable peer in that session.

<!-- current -->

## Main inputs

| Program | Input | Bender | Rust | Clang -O2 | Clang -O3 | Bender rank |
|---|---:|---:|---:|---:|---:|---:|
| FASTA | 700000 | 64.082 | 97.213† | 83.372 | 83.463 | 1/2 |
| Binary trees | 16 | 177.927 | 279.717 | 241.751 | 240.667 | 1/3 |
| Mandelbrot | 1600 | 106.163 | 167.618 | 171.000 | 170.560 | 1/3 |
| Reverse complement | FASTA 400000 | 14.672 | 15.134 | 143.770 | 144.522 | 1/3 |
| K-nucleotide | FASTA 400000 | 518.281 | 246.648† | 215.073† | 213.526† | — |
| Regex-redux | FASTA 400000 | 56.213 | 309.437† | 1,392.992† | 1,385.407† | — |
| N-body | 5000000 | 194.157 | 199.201 | 246.539 | 245.584 | 1/3 |
| Spectral norm | 5500 | 607.613 | 1,159.024 | 1,160.214 | 1,156.658 | 1/3 |
| Fannkuch | 10 | 104.157 | 183.096† | 172.835 | 173.882 | 1/2 |
| Common five | — | 126.736 | 174.934 | 279.313 | 278.822 | 1/3 |

## Small inputs

| Program | Input | Bender | Rust | Clang -O2 | Clang -O3 | Bender rank |
|---|---:|---:|---:|---:|---:|---:|
| FASTA | 360001 | 40.057 | 52.624† | 45.565 | 45.227 | 1/2 |
| Binary trees | 15 | 77.206 | 120.939 | 104.803 | 104.370 | 1/3 |
| Mandelbrot | 1200 | 63.563 | 96.559 | 98.413 | 98.349 | 1/3 |
| Reverse complement | FASTA 240001 | 12.075 | 11.017 | 87.676 | 88.079 | 2/3 |
| K-nucleotide | FASTA 240001 | 342.921 | 155.767† | 132.843† | 133.863† | — |
| Regex-redux | FASTA 240001 | 38.753 | 189.310† | 833.165† | 833.806† | — |
| N-body | 3000000 | 122.234 | 121.003 | 148.787 | 149.174 | 2/3 |
| Spectral norm | 3600 | 264.944 | 493.742 | 497.192 | 496.287 | 1/3 |
| Fannkuch | 9 | 18.787 | 21.434† | 19.532 | 19.986 | 1/2 |
| Common five | — | 71.881 | 94.873 | 146.244 | 146.261 | 1/3 |

<!-- /current -->

### Why run small inputs?

Changing the amount of work helps show where startup and I/O matter.
The same executables ran at both sizes. Only the main inputs were used
for profile training. The small inputs have appeared in earlier tests.
Fannkuch visits 362,880 permutations at size 9 and 3,628,800 at size 10.
The FASTA streams contain 2,440,090 and 4,066,745 bytes respectively.
Comparing these times alone cannot isolate the effect of profile feedback.

Small reverse complement and N-body each won 4/10 paired rounds for
Bender. A separate 40-round repeat balanced both input order and launch
position. On small reverse complement, Bender took 11.852 ms and Rust
11.727 ms (20/40 wins). On small N-body the medians were 121.271 and
123.665 ms (29/40). Load was higher at 34.93–51.57. The repeat did
not reproduce the earlier split by input order. It contributes no times
to the tables above.

## Four alternate Rust implementations

The original FASTA port constructs the repeating record differently.
K-nucleotide uses different keys and update operations. Fannkuch uses
library rotation and reversal. Regex-redux differs in matching rules.
Each alternate below follows Bender's algorithm more closely. The regex
engines still differ. K-nucleotide creates owned keys, performs a lookup
and then inserts; the original Rust program is much faster.

This independent 12-round session included both Rust programs and the
same production Bender executable. All 312 launches passed. The change
column compares Bender with the alternate implementation only.

<!-- aligned -->

| Size | Program | Bender | Rust variant | Rust aligned | Bender time change vs aligned |
|---|---|---:|---:|---:|---:|
| Main inputs | FASTA | 60.935 | 97.745 | 89.524 | -31.93% |
| Main inputs | K-nucleotide | 534.671 | 249.788 | 700.490 | -23.67% |
| Main inputs | Regex-redux | 53.825 | 308.562 | 63.655 | -15.44% |
| Main inputs | Fannkuch | 101.094 | 182.051 | 153.425 | -34.11% |
| Main inputs | Geometric mean change | — | — | — | -26.65% |
| Small inputs | FASTA | 36.235 | 52.499 | 47.483 | -23.69% |
| Small inputs | K-nucleotide | 361.933 | 157.921 | 433.245 | -16.46% |
| Small inputs | Regex-redux | 36.156 | 189.109 | 40.348 | -10.39% |
| Small inputs | Fannkuch | 15.443 | 20.302 | 17.675 | -12.63% |
| Small inputs | Geometric mean change | — | — | — | -15.95% |

<!-- /aligned -->

## Million-hop trampoline wave

At [Bender `3d85e8dc6`](https://github.com/metacritical/Bender/commit/3d85e8dc6e6b6fc76dcd197376c227f2ec71c134)
the program creates a chain, sends zero through it and verifies one
million at the end. Each hop waits for the preceding one. **Spawn**
measures construction, **handoff** the passage of the token, **total**
both phases, and **process** includes launch and teardown. The median of
each column is calculated independently. Peak RSS measures resident memory.

<!-- wave -->

| Session | Runtime | Spawn ms | Handoff ms | Total ms | Process ms | Peak RSS MiB |
|---|---|---:|---:|---:|---:|---:|
| refresh | bender-fibers-off | 1,386 | 885 | 2,281 | 2,522.3 | 1,768.5 |
| refresh | bender-fibers-auto | 1,380 | 692 | 2,120 | 2,325.6 | 1,716.7 |
| refresh | bender-procs-local | 1,993 | 762 | 2,738 | 3,050.6 | 1,723.9 |
| refresh | bender-procs-routed-11 | 5,487 | 1,120 | 6,571 | 6,632.6 | 1,934.4 |
| refresh | go | 1,618 | 1,236 | 2,855 | 2,923.4 | 2,055.1 |
| refresh | erlang | 1,691 | 1,554 | 3,304 | 3,463.4 | 1,490.9 |
| refresh | rust-tokio | 249 | 865 | 1,114 | 1,143.3 | 1,435.3 |
| refresh | python-asyncio | 4,479 | 21,051 | 25,346 | 25,629.7 | 1,757.4 |
| refresh | ruby-fiber | 6,538 | 3,055 | 9,594 | 9,871.3 | 1,200.9 |
| refresh | bender-fibers-plain-aot | 1,500 | 767 | 2,169 | 2,420.8 | 1,714.4 |
| refresh | bender-fibers-native-aot | 1,324 | 599 | 1,944 | 2,177.9 | 1,784.4 |
| production | bender-fibers-optimized-c | 1,340 | 686 | 2,074 | 2,295.4 | 1,722.1 |
| production | bender-procs-local-optimized-c | 1,936 | 858 | 2,780 | 3,110.0 | 1,723.6 |
| production | bender-procs-routed-11-optimized-c | 5,264 | 1,126 | 6,390 | 6,440.0 | 1,932.1 |

<!-- /wave -->

In the refresh, native AOT Bender fibers finished ahead of Go and Erlang
in all five blocks. The Bender handoff phase also finished ahead of
Tokio's in all five. Rust/Tokio won all five on total time. The largest
difference was spawn: 1,324 ms for Bender and 249 ms for Tokio.
The auto-JIT audit recorded zero units compiled and zero JIT entries.
This chain primarily measures scheduling, allocation and communication.
The ports differ in when tasks start and how they communicate.

Each session used five rotated blocks of fresh processes. All 70 timed
launches produced the correct result. The refresh ran with one Go P,
one Erlang scheduler and current-thread Tokio. Bender fibers use one VM;
the routed actor mode requested 11 worker lanes. Load was 7.85–12.53.
The **production** session separately exercised generated C with shared
feedback and JIT off (load 8.12–9.62). Each of its three builds accepted
feedback. Keep these results separate from the refresh.

[Refresh CSV](../bench/results/wave-3d85e8dc6-refresh.csv) ·
[Production CSV](../bench/results/wave-3d85e8dc6-production.csv) ·
[Reproduction commands](../bench/cross-runtime/README.md)

## Wider workloads

In a separate, high-load screen of `faf4a7f2f`, Bender led binary trees;
Rust led the other eleven cases. Here each cell is a 12-round process
median in milliseconds. These runs used production C without PGO or JIT.
Worker programs include thread startup and joining. Load peaked at 71.92,
so these numbers identify areas to investigate. They are excluded from
the Game rankings.

| Workload | Input | Bender | Rust |
|---|---|---:|---:|
| Binary trees | 16 | 179.921 | 313.215 |
| Merkle trees | 16 | 991.323 | 327.917 |
| N-body | 8 million steps | 299.260 | 244.836 |
| nsieve | 12 | 597.562 | 263.059 |
| OpenSimplex | 16 | 337.353 | 211.744 |
| SHA-256 | 400 | 1,296.512 | 206.402 |
| Hello | default | 6.740 | 4.360 |
| Primes | below 2 million, 1 worker | 152.447 | 91.864 |
| Primes | below 2 million, 12 workers | 36.470 | 19.996 |
| Fibonacci | 24 × fib(30), 1 worker | 108.286 | 62.236 |
| Fibonacci | 24 × fib(30), 12 workers | 25.856 | 13.466 |
| Tak | (18, 12, 6) × 1,000 | 558.801 | 60.739 |

See the [measurement notes](internals/application-measurements-15a83767d.md)
for output tolerances, launch schedules, opt-in optimizations and their
separate control runs.

## Earlier native run

The [previous compiler](../bench/results/applications-e52cc71ea.json)
at `e52cc71ea` ran eight rounds per input. In that session Rust led
four of five and Bender led two of seven against C at each size.

<!-- previous -->

### Previous main inputs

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

### Previous small inputs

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

<!-- /previous -->

## Earlier multilingual run

The [earlier run](../bench/results/applications-163384f66.json) at
`163384f66` included Common Lisp and Ruby. It used four rounds per input,
main inputs first. SBCL's FASTA implementation also differs in construction.
Compare languages within the same session.

<!-- earlier -->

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

### Earlier small inputs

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

<!-- /earlier -->

## How the runs were made

The Game programs ran sequentially with one worker on macOS 26.6.2
(ARM64, 12 logical CPUs). The `15a83767d` panel used one warm-up per
configuration and input, then ten rounds balancing launch positions
and pairwise order. All 990 launches, including the control with twelve
passes disabled, matched the expected output. Load ranged from 10.31
to 18.84. The monotonic timer excludes offline compilation, training
and checking output digests.

- Bender used `--production --backend c --shared-pgo --no-jit --no-incremental`
  with the production defaults. Each program trained in an isolated cache.
  Six accepted feedback. Reverse complement, k-nucleotide and regex-redux
  used static decisions. Profiling was disabled while timing.
- Apple Clang 21 built C with `-fno-fast-math -ffp-contract=off`.
  Rust 1.100.1 used `-C opt-level=3 -C target-cpu=native`.
- In the multilingual session, SBCL 2.6.11 loaded compiled files.
  Ruby 4.0.10 used `--disable-gems` with `--disable-yjit` or `--yjit`.

## Check the results

Download the [production medians and output hashes](../bench/results/applications-15a83767d.json).
Run `python3 -B bench/application_report.py --check` from the checkout
with Python 3.10+ to verify the Game tables, exclusions and wave medians.
Use `--write` to regenerate them. Neither command runs a timed benchmark.
See [architecture](architecture.md) for how native code returns to the VM.

Bender is a one-developer, AI-assisted project directed by Pankaj Doharey
and derived from Janet. The new measurements and analysis were AI-authored
by OpenAI GPT-6.3 Astra.
