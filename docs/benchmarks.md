# Application benchmarks

On an Apple M2 Pro, production [Bender `15a83767d`](https://github.com/metacritical/Bender/commit/15a83767decf466883f1873ac6d00b71d9c86a0f)
finished ahead of Rust on **five of five comparable main inputs** and
**three of five small inputs**. On the main spectral norm input, Bender
took 608 ms and Rust took 1,159 ms. On small reverse complement, Rust
took 11.0 ms and Bender took 12.1 ms. The [million-hop wave](#million-hop-trampoline-wave)
measures a different task. Rust/Tokio led all ten rounds. With the same
production WPO settings as the Game programs, Bender spent 1,328.5 ms
building the chain and 476.0 ms passing the token.

[Main inputs](#main-inputs) · [Small inputs](#small-inputs) ·
[Million-hop trampoline](#million-hop-trampoline-wave) ·
[Wider workloads](#wider-workloads) · [Compiler experiments](#compiler-experiments) ·
[Download and verify](#check-the-results)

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

### Repeat with balanced input order

Small reverse complement and N-body each won 4/10 paired rounds for
Bender. In both cases, all four wins came when the small input ran
second. A separate 40-round repeat balanced input order and launch
position together. It reused the same binaries. All 800 timed launches
and 20 warm-ups matched the expected output.

<!-- repeat -->

| Program | Size | Bender ms | Rust ms | Clang -O2 ms | Clang -O3 ms | Bender wins vs Rust |
|---|---|---:|---:|---:|---:|---:|
| Reverse complement | Main | 15.443 | 16.751 | 148.192 | 146.117 | 30/40 |
| Reverse complement | Small | 11.852 | 11.727 | 90.168 | 90.229 | 20/40 |
| N-body | Main | 195.941 | 206.416 | 252.735 | 250.844 | 35/40 |
| N-body | Small | 121.271 | 123.665 | 153.205 | 153.984 | 29/40 |

<!-- /repeat -->

On small reverse complement, Bender won 10/20 rounds in each input
order. On small N-body, it won 14/20 when the small input ran first
and 15/20 when it ran second. The earlier split did not repeat.
Load was higher at 34.93–51.57. These times stay separate from the
nine-program results and their geometric means.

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

### Wave with Game production flags

**Bender took 1,797.5 ms inside the program and 2,046.0 ms from launch
to exit.** Go took 1,982.0 and 2,027.9 ms. The order reverses when
startup and teardown are included. Rust/Tokio led all ten rounds on both
measures. Creating the chain took Bender about 1.12 seconds longer than
Tokio; the difference in handoff medians was 57 ms.

<!-- game-wave -->

| Session | Runtime | Spawn ms | Handoff ms | Total ms | Process ms | Peak RSS MiB |
|---|---|---:|---:|---:|---:|---:|
| game-fibers | go | 1,444.5 | 561.0 | 1,982.0 | 2,027.9 | 2,716.1 |
| game-fibers | erlang | 1,535.5 | 1,431.5 | 2,994.0 | 3,138.4 | 2,028.1 |
| game-fibers | rust-tokio | 208.0 | 419.0 | 627.0 | 648.1 | 1,437.5 |
| game-fibers | bender-fibers-native-aot | 1,346.0 | 521.5 | 1,867.5 | 2,089.8 | 1,782.4 |
| game-fibers | bender-fibers-game-wpo | 1,328.5 | 476.0 | 1,797.5 | 2,046.0 | 1,784.7 |
| game-actors | bender-procs-routed-11-game-wpo | 5,270.5 | 1,042.0 | 6,300.0 | 6,348.2 | 1,936.3 |
| game-actors | bender-procs-local-game-wpo | 1,890.0 | 425.0 | 2,322.0 | 2,642.5 | 1,801.4 |

<!-- /game-wave -->

The WPO builds used `--no-incremental --production --backend c --no-jit
--shared-pgo`, the same defaults as the Game applications. Each trained
on a million hops with a fresh cache. All three accepted feedback.
The compiler selected **zero scalar specializations** with a budget of
256. It emitted no application kernels or frame executors. The loop and
worker functions take no arguments and access captured values. The
native kernel path needs explicit inputs. The VM ran the wave bytecode.
The [Stage 2 research note](compiler.md#future-stage-2-experiment-fiber-creation)
explains which operations already run in C and what the spawn timer covers.

The WPO build beat native AOT in seven of ten rounds. Its median time
was 3.75% lower inside the program and 2.10% lower end to end. With
no specialized wave bodies, these times alone cannot establish that
compiler optimizations caused the difference.

The fiber comparison used one VM, one Go P, one Erlang scheduler and
current-thread Tokio. A separate actor comparison used local mailboxes
or 11 requested worker lanes. Each session balanced launch positions
and pair order over ten rounds. All 70 timed processes returned the
expected million. Training, a 10,000-hop check and one full-size warm-up
per configuration were excluded. Load ranged from 7.39 to 8.23 for
fibers and 7.64 to 8.67 for actors.

[Fiber comparison CSV](../bench/results/wave-3d85e8dc6-game-fibers.csv) ·
[Actor comparison CSV](../bench/results/wave-3d85e8dc6-game-actors.csv) ·
[Run with Game flags](../bench/cross-runtime/README.md#use-the-game-production-flags)

### Earlier five-round wave sessions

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
The **production** session used the catalog's 41 explicit pass switches,
a budget of 256, shared feedback and JIT off (load 8.12–9.62). Each of
its three builds accepted feedback. These samples remain separate from
the ten-round Game comparison.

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

<!-- wider -->

| Workload | Input | Bender | Rust |
|---|---|---:|---:|
| Binary trees | 16 | 179.921 | 313.215 |
| Merkle trees | 16 | 991.323 | 327.917 |
| N-body | 8 million steps | 299.260 | 244.836 |
| nsieve | 12 | 597.562 | 263.059 |
| OpenSimplex | 16 | 337.353 | 211.744 |
| SHA-256 | 400 | 1,296.511 | 206.402 |
| Hello | default | 6.740 | 4.360 |
| Primes | below 2 million, 1 worker | 152.447 | 91.863 |
| Primes | below 2 million, 12 workers | 36.470 | 19.996 |
| Fibonacci | 24 × fib(30), 1 worker | 108.286 | 62.236 |
| Fibonacci | 24 × fib(30), 12 workers | 25.856 | 13.466 |
| Tak | (18, 12, 6) × 1,000 | 558.801 | 60.738 |

<!-- /wider -->

## Compiler experiments

Can a different compiler setting narrow those gaps? These four
experiments used generated C with PGO, JIT and incremental reuse off.
Read each row across: the default and opt-in builds share a revision,
input and Rust comparison. Each time is a whole-process median in
milliseconds. The wins column counts paired rounds. These settings
remain experimental.

<!-- experiments -->

| Revision | Workload | Input | Option | Default ms | Opt-in ms | Rust ms | Opt-in wins vs Rust |
|---|---|---|---|---:|---:|---:|---:|
| 15a83767d | N-body | 5 million steps | pairs | 192.193 | 167.589 | 199.350 | 23/24 |
| 15a83767d | N-body | 3 million steps | pairs | 118.488 | 104.218 | 121.024 | 22/24 |
| 912449b39 | Fibonacci | 24 × fib(30), 1 worker | integer | 110.014 | 69.333 | 62.842 | 1/30 |
| 912449b39 | Fibonacci | 24 × fib(30), 12 workers | integer | 27.038 | 20.766 | 14.148 | 1/30 |
| 912449b39 | N-body | 8 million steps | pairs | 300.761 | 264.105 | 246.368 | 2/30 |
| 912449b39 | Tak | (18, 12, 6) × 1,000 | integer | 563.209 | 62.976 | 61.324 | 7/30 |
| 4d3b44c91 | nsieve | 10 | both | 144.408 | 68.638 | 45.669 | 0/24 |
| 4d3b44c91 | nsieve | 12 | both | 594.736 | 331.448 | 267.313 | 0/24 |
| c9ddb52a8 | Primes | below 2 million, 1 worker | bounded | 152.248 | 99.979 | 91.124 | 0/30 |
| c9ddb52a8 | Primes | below 2 million, 12 workers | bounded | 35.240 | 27.345 | 21.816 | 1/30 |

<!-- /experiments -->

- **pairs** (`BENDER_WPO_ARRAY_PAIRS=1`) processes eligible array
  operations in pairs. On Game N-body it led Rust at both sizes.
  The eight-million-step workload uses a different Rust program and
  arithmetic order, with a `2e-9` tolerance on printed energies.
- **integer** (`BENDER_WPO_RECURSIVE_I32=1`) specializes recursive
  calls with checked integer arguments. Tak fell from 563.209 to
  62.976 ms; Rust still led at 61.324 ms.
- **both** (`BENDER_WPO_BYTE_STRIDES=1`) combines byte stores and
  searches in nsieve. **bounded** (`BENDER_WPO_HELPER_U32=1`) uses
  bounded unsigned arithmetic in the prime divisor loop. Rust retained
  lower medians on both workloads.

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

Download the [production medians and output hashes](../bench/results/applications-15a83767d.json)
and [3,548 timed application launches](../bench/results/application-trials-2027-01.csv).
The CSV has one row per program, input, worker count and round in each
session. `order` lists the launch sequence. Each populated `_ns` column
is a whole-process duration in nanoseconds. Blank cells mean that build
was absent. Warm-ups are excluded. The separate wave CSVs above preserve
all 140 timed launches with phase clocks, process time and peak memory.

Run `python3 -B bench/application_report.py --check` from the checkout
with Python 3.10+ to verify the tables, exclusions and README wave times.
Use `--write` to regenerate the guide tables. Neither command runs a timed benchmark.
See [architecture](architecture.md) for how native code returns to the VM.

Bender is a one-developer, AI-assisted project directed by Pankaj Doharey
and derived from Janet. The new measurements and analysis were AI-authored
by OpenAI GPT-6.3 Astra.
