# Application measurements: macOS ARM64 production defaults

On the five Game programs with comparable original Rust implementations,
Bender `15a83767d` recorded lower median times on **five main inputs and
three held-out inputs**. Reverse complement and N-body changed order on
the smaller inputs. Both comparisons were sensitive to which size ran
first. The wider suite still has substantial gaps.

Pankaj Doharey directs Bender, a solo, AI-assisted project derived from
Janet. The measurements, alternate Rust implementations and analysis
on this page are AI-authored by OpenAI GPT-6.3 Astra. These local
observations are specific to the revisions, workloads and host below.

## Original Game programs

The host was an Apple M2 Pro running macOS 26.6.2, Apple Clang 21.0.0
and Rust 1.100.1. Each value is the median **main / held-out** elapsed
time in milliseconds. Lower is faster. The timer covers process startup,
input, output and exit. Compilation, training, the warm-up block, checking
the result digest and debugger runs are outside the measured rounds.

The production build used `--production --backend c --shared-pgo
--no-jit --no-incremental` with one worker and no pass overrides.
The control disabled all twelve [production passes](specialization-progress.md#combined-application-check).
Each program used an isolated cache and a main-input training attempt.
Six programs accepted feedback. Reverse complement, k-nucleotide and
regex-redux used static decisions. Each executable ran at both sizes.
All 990 launches passed the output checks. The ten measured rounds
balanced each configuration's position and pairwise launch order.
One-minute load averages ranged from 10.31 to 18.84.

| Program | Input | Control | Bender | Rust | Clang -O2 | Clang -O3 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| FASTA | 700000 / 360001 | 65.297 / 40.206 | 64.082 / 40.057 | 97.213 / 52.624¹ | 83.372 / 45.565 | 83.463 / 45.227 |
| Binary trees | 16 / 15 | 179.369 / 94.228 | 177.927 / 77.206 | 279.717 / 120.939 | 241.751 / 104.803 | 240.667 / 104.370 |
| Mandelbrot | 1600 / 1200 | 111.615 / 68.589 | 106.163 / 63.563 | 167.618 / 96.559 | 171.000 / 98.413 | 170.560 / 98.349 |
| Reverse complement | FASTA 400000 / 240001 | 22.167 / 18.762 | 14.672 / 12.075 | 15.134 / 11.017 | 143.770 / 87.676 | 144.522 / 88.079 |
| k-nucleotide | FASTA 400000 / 240001 | 507.549 / 352.927 | 518.281 / 342.921 | 246.648 / 155.767¹ | 215.073 / 132.843¹ | 213.526 / 133.863¹ |
| Regex-redux | FASTA 400000 / 240001 | 58.512 / 40.709 | 56.213 / 38.753 | 309.437 / 189.310¹ | 1392.992 / 833.165¹ | 1385.407 / 833.806¹ |
| N-body | 5000000 / 3000000 | 196.367 / 122.681 | 194.157 / 122.234 | 199.201 / 121.003 | 246.539 / 148.787 | 245.584 / 149.174 |
| Spectral norm | 5500 / 3600 | 1169.434 / 508.976 | 607.613 / 264.944 | 1159.024 / 493.742 | 1160.214 / 497.192 | 1156.658 / 496.287 |
| Fannkuch | 10 / 9 | 429.816 / 54.706 | 104.157 / 18.787 | 183.096 / 21.434¹ | 172.835 / 19.532 | 173.882 / 19.986 |

¹ Algorithm variant excluded at both sizes. Clang `-O2` represents C;
`-O3` is a separate control. The FASTA generator parameters for standard
input correspond to 4,066,745 / 2,440,090 bytes.

Each group uses the geometric mean of the per-program ratios of medians.
The percentage below is `100 × (geometric mean − 1)`; negative favors Bender.
Round wins compare individual paired observations. The counts distinguish
a narrow median advantage from consistently faster execution.

| Peer | Main median wins | Main round wins | Main gap | Held-out median wins | Held-out round wins | Held-out gap |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Rust | 5/5 | 44/50 | −27.55% | 3/5 | 38/50 | −24.23% |
| Clang -O2 | 7/7 | 70/70 | −49.05% | 7/7 | 66/70 | −41.22% |
| Bender control | 8/9 | 76/90 | −25.03% | 9/9 | 81/90 | −24.45% |

The only main-input regression by median against the control was
k-nucleotide. The two builds split ten rounds evenly. Among the nine
programs only spectral norm and Fannkuch changed their generated native C
units. Startup also changed: five deferred frameworks on all nine and
closed-image startup on binary trees, Mandelbrot, reverse complement
and Fannkuch. The comparison varies all twelve switches together.

## What held-out means

The smaller input was excluded from profile training. It was used in
earlier evaluations, so this is a test of a profile on another input,
with some prior knowledge of the workload. Input size also changes:
Fannkuch visits one tenth as many permutations, and N-body advances
three million steps instead of five million. Absolute times fell on all
nine programs. Timing these two sizes cannot isolate the effect of PGO.

For reverse complement the input shrank by 40%. Bender's time fell
17.71% and Rust's fell 27.21%. Fixed costs can matter more in shorter
runs. This program did not use profile feedback. For N-body, the two
held-out medians differed by 1.232 ms, or 1.02%.

| Held-out input | Bender wins when first | When second | All rounds | Paired median Δ (ms) | Paired Q1 to Q3 (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Reverse complement | 0/5 | 4/5 | 4/10 | +0.792 | −0.867 to +3.785 |
| N-body | 0/5 | 4/5 | 4/10 | +1.017 | −2.380 to +1.617 |

First and second describe input-size order within each program's round.
All ten rounds count. The differences subtract Rust from Bender within
each round. Quartiles use inclusive linear interpolation. The original
ten rounds balanced launch positions across each input size, but the
five-round subsets had different mixes of positions.

The earlier `358ab2da7` experiment explicitly enabled the twelve passes.
Its five original Rust comparisons gave −27.23% / −23.73% and 5/5 / 3/5
median wins. Its held-out N-body sample split 5/5 by round. Keep these
independent measurements separate from the production defaults above.

## Follow-up: balancing input order and launch position

The 0/5 versus 4/5 split did not repeat. In a separate session, the same
five executables for each program ran both inputs without retraining.
All 820 launches, including a 20-launch warm-up, matched the expected
output lengths and digests. The first two timing columns are medians
across both orders. The last two columns count Bender wins against Rust.

| Program | Size | Bender ms | Rust ms | Gap | Paired median Δ (ms) | First | Second |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Reverse complement | Main | 15.443 | 16.751 | −7.81% | −1.190 | 15/20 | 15/20 |
| Reverse complement | Held-out | 11.852 | 11.727 | +1.07% | −0.090 | 10/20 | 10/20 |
| N-body | Main | 195.941 | 206.416 | −5.07% | −7.471 | 19/20 | 16/20 |
| N-body | Held-out | 121.271 | 123.665 | −1.94% | −2.032 | 14/20 | 15/20 |

Reverse complement split the 40 smaller-input rounds evenly. Comparing
its separate medians gives +0.125 ms; taking the median of paired
differences gives −0.090 ms. The middle half of paired differences spans
−0.830 to +0.606 ms. N-body won 29 of 40 on the smaller input. System
load ranged from 34.93 to 51.57, and the workload mix changed from nine
programs to two. The repeat cannot isolate startup, cache or scheduling
effects. It remains separate from the original panel and geometric means.

To reproduce the schedule, number the control, production Bender, Rust,
Clang `-O2` and Clang `-O3` builds from zero through four. For each offset
from zero through four, add it modulo five to `[0, 1, 4, 2, 3]`, then
include that sequence and its reverse. Cross the ten sequences with the
two input orders. Run both sizes with the same sequence. Each program
gets two independent shuffles of those 20 combinations, following a
main-first warm-up with the first sequence. Use a single Python
`random.Random(20270102)` instance, with input order as the outer loop
and sequence as the inner loop. Shuffle both blocks for reverse
complement before generating N-body's blocks. Run reverse complement
then N-body in each round. Each executable occupies each position four
times per input order, and each ordered pair of adjacent executables
occurs four times within each size and order.

## Four alternate Rust programs

A separate session ran Bender and both Rust implementations for twelve
balanced rounds per input plus warm-up. All 312 launches matched the
expected output. One-minute load ranged from 9.33 to 10.93. The final
column counts Bender wins against the alternate Rust programs out of
twelve at each size. The geometric mean gaps were −26.65% / −15.95%.

| Program | Bender | Original Rust | Alternate Rust | Wins |
| --- | ---: | ---: | ---: | ---: |
| FASTA | 60.935 / 36.235 | 97.745 / 52.499 | 89.524 / 47.483 | 12 / 12 |
| k-nucleotide | 534.671 / 361.933 | 249.788 / 157.921 | 700.490 / 433.245 | 12 / 12 |
| Regex-redux | 53.825 / 36.156 | 308.562 / 189.109 | 63.655 / 40.348 | 12 / 11 |
| Fannkuch | 101.094 / 15.443 | 182.051 / 20.302 | 153.425 / 17.675 | 12 / 12 |

The alternate FASTA program matches block construction, buffering and
generator state. The alternate k-nucleotide program creates owned keys
and does a lookup then an insertion per position; the original Rust
program remains substantially faster. Regex-redux counts overlapping
matches and performs non-overlapping replacements, with different
matching engines. Fannkuch matches copies, prefix reversals, rotations
and checksum order. These comparisons apply to those implementations.

## Controlled compiler experiments

Each row compares an opt-in setting against the same revision's default
and its own Rust peer. These whole-process tests used production C with
JIT, incremental reuse and PGO disabled. The final two columns count wins
by the opt-in build. All measurements below include a separate warm-up
block excluded from the medians.

| Revision | Workload | Option | Default ms | Opt-in ms | Rust ms | Gap vs Rust | Wins vs default | Wins vs Rust |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 15a83767d | Game N-body 5000000 | pairs | 192.193 | 167.589 | 199.350 | −15.93% | 23/24 | 23/24 |
| 15a83767d | Game N-body 3000000 | pairs | 118.488 | 104.218 | 121.024 | −13.89% | 22/24 | 22/24 |
| 912449b39 | Extended N-body 8000000 | pairs | 300.761 | 264.105 | 246.368 | +7.20% | 30/30 | 2/30 |
| 912449b39 | Tak | integer | 563.209 | 62.976 | 61.324 | +2.69% | 30/30 | 7/30 |
| 912449b39 | Fibonacci, 1 worker | integer | 110.014 | 69.333 | 62.842 | +10.33% | 30/30 | 1/30 |
| 912449b39 | Fibonacci, 12 workers | integer | 27.038 | 20.766 | 14.148 | +46.77% | 30/30 | 1/30 |
| 4d3b44c91 | nsieve 12 | both | 594.736 | 331.448 | 267.313 | +23.99% | 24/24 | 0/24 |
| 4d3b44c91 | nsieve 10 | both | 144.408 | 68.638 | 45.669 | +50.29% | 24/24 | 0/24 |
| c9ddb52a8 | Primes, 1 worker | bounded | 152.248 | 99.979 | 91.124 | +9.72% | 30/30 | 0/30 |
| c9ddb52a8 | Primes, 12 workers | bounded | 35.240 | 27.345 | 21.816 | +25.35% | 30/30 | 1/30 |

The option links below give prerequisites, fallback conditions and
clean-build verification commands. Static instruction counts describe
linked code; they do not measure cycles spent there.

- [Pairs](specialization-progress.md#experimental-private-array-pairs):
  `BENDER_WPO_ARRAY_PAIRS=1`. In the Game trial, the measured loop span
  fell from 334 to 235 instructions. Five two-lane square roots and five
  two-lane divisions replaced ten scalar operations of each kind. The
  replay debited 241 polls in each of 16,384 comparisons per build.
  The separate extended Rust program uses a different arithmetic order;
  the printed energies matched under the suite's `2e-9` tolerance.
- [Integer](specialization-progress.md#experimental-integer-children-of-recursive-calls):
  `BENDER_WPO_RECURSIVE_I32=1`. The Tak helper shrank from 315 to
  83 instructions and the Fibonacci helper from 113 to 55. Without
  leaf peeling, Tak took 93.933 ms. Floating-point poll counting alone
  took 148.879 ms. Fibonacci already used that counter; its duplicate
  control had identical generated code. Three replays each compared
  1,485 trees and 21,618 injected poll refusals.
- [Both](specialization-progress.md#experimental-buffer-strides-and-byte-searches):
  `BENDER_WPO_BYTE_STRIDES=1`. At input 12 the store-only build took
  422.558 ms and the scan-only build 502.452 ms. The combined helper
  grew from 566 to 734 instructions. Its five-instruction store loop
  still has surrounding index checks, poll accounting and scalar state
  reconstruction. Each of two replays checked 46,547 cases, including
  8,649 interrupted exits.
- [Bounded](specialization-progress.md#experimental-unsigned-helper-loops):
  `BENDER_WPO_HELPER_U32=1`. The prime divisor helper shrank from 144
  instructions with 22 stack references to 52 with none. Local remainder
  conversion alone regressed to 186.287 / 41.304 ms at 1 / 12 workers.
  Two replays each checked 24,582 VM comparisons, 258,170 interrupted
  latches and 28 scalar controls.

The Game array trial had 150 launches (load 10.02–11.91); recursive
and extended N-body trials shared 558 launches (10.32–18.86); nsieve
had 300 (8.17–9.81); primes had 310 (25.06–26.59). Repeat primes under
lower load. Each worker program starts and joins its own threads.
Primes counts primes below two million; Fibonacci computes `fib(30)`
24 times in total. Tak calls `tak(18,12,6)` 1,000 times.

## Qualification and remaining work

- The combined `9518a5b09` regression passed 190,056 checks across 516
  reports, with 539 suite logs, 48 example logs and zero skips. Eleven
  focused Make targets passed, as did 436 additional checks with GC and
  heap verification. All 1,099 files in the saved build matched the
  original. The Game measurements above remain those of `15a83767d`.
- The `15a83767d` clean regression passed 189,850 checks across 512
  reports, with 535 suite logs, 48 example logs and zero skips.
- On `bc655e5b1`, the [transaction check](../../bench/bytecode-coverage/README.md#measuring-call-and-array-transactions)
  verified FASTA's executed `msub` and `fdiv` copies at offsets 1584 and
  1596. A previous check targeted inactive copies at 1124 and 1136 and
  failed before completing timing. The corrected run verified 242
  launches, all six FASTA and 24 Fannkuch orders per size, and forced
  recovery in all seven builds.
- On `b26b64fa3`, the unchanged ARM32 emulation workload completed
  160,000 tasks per lane on four lanes. Stop returned in 8.042 seconds
  and restart succeeded in 9.732 seconds. The prior restart had reached
  its 180-second deadline. In the parent, all 8,192 sampled fiber hashes
  landed in one sector of bits 16–18. The new counts ranged from 976
  to 1,045 across the eight sectors. The 64-bit calculation is unchanged.
- On `64041d785`, the four affected PGO and emulation suites passed
  284/284 checks each on native macOS and emulated Linux s390x.
- The wider `faf4a7f2f` baseline had 312 launches with twelve balanced
  rounds per case. Load rose from 12.48 to 71.92. Bender led on extended
  binary trees; Rust led in all eleven other cases. Repeat the wider
  comparison at lower load, including Merkle trees, SHA-256, OpenSimplex
  and process startup. Keep the four experimental compiler switches
  opt-in while further measurements and recovery checks are pending.
