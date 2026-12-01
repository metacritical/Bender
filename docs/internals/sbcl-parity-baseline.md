# SBCL parity baseline (Phase 0.4)

**AI-authored measurement and report.** This is an implementation comparison, not an isolated VM/compiler comparison. The primary ratio is wall-to-wall; Bender startup has not been independently shown negligible. All times are seconds; ratios greater than 1 mean Bender is slower.

## Method and provenance

- Git HEAD `067ec92017259bd48c7f5004a98ba1b8dfe0bef6`; Apple M2 Pro; macOS-26.6.2-arm64-arm-64bit-Mach-O.
- Compiler: `Apple clang version 21.0.0 (clang-2100.4.1.1)`; `SBCL 2.6.10`; SBCL options `--dynamic-space-size 2048 --control-stack-size 8 --noinform --no-sysinit --no-userinit --non-interactive`.
- AC power attached, battery 79% (observed after measurements). Other interactive processes were active; no other builds or test suites were intentionally run during the measurement window. Load average is not CPU utilization and includes unrelated activity.
- Each compiled case uses 10 sequential pairs and one warmup, alternating arm order; source uses 10 separate runs and one warmup, not paired contemporaneously with SBCL. Every run was checked against the frozen perf oracle. The source run took less than the 45-minute threshold.
- `source`: VM executes .ben; `plain`: --aot; `native`: --aot --native --no-auto-pgo with `make NATIVE_EXECUTORS=1` and BENDER_NATIVE_EXECUTORS=1. Legacy `default` uses native AOT; `off` additionally disables tuple READ/DOT. Neither alone proves activation.
- Repeat triggered if any arm’s 95% bootstrap median-wall CI half-width exceeded 5% of its median (3,000 resamples, seed 123). Compiled binary-trees, mandelbrot, revcomp and fannkuch and source k-nucleotide and regex-redux were repeated once. Tables below use the first attempt, avoiding selection by speed; repeat data are retained.
- Ratio intervals use 10,000 bootstrap resamples of the ratio of medians. Compiled comparisons resample pair indices together; source comparisons resample independently because measurements are separate. These are not guaranteed to cover systematic noise, drift, or algorithm differences.
- Manifests, individual trial JSON records and output symlinks are retained in the evidence directory. Raw stdout remains in `/private/tmp`; audit requires these symlink targets and the original absolute manifest paths to remain available.

### Load averages by attempt

| Attempt | Range of recorded 1-minute load averages before/after pairs |
|---|---:|
| perf | 2.78–7.93 |
| source | 3.13–5.95 |
| repeat | 2.80–4.04 |
| source-repeat | 2.99–3.90 |

## Median wall times

| Program | source | plain | native | sbcl | sbcl-core | sbcl-best |
|---|---:|---:|---:|---:|---:|---:|
| fasta | 1.3703 | 1.3345 | 2.3801 | 0.1839 | 0.1848 | 0.1318 |
| binary-trees | 2.2562 | 2.2484 | 5.2604 | 0.1316 | 0.1319 | 0.1324 |
| mandelbrot | 2.0904 | 2.1613 | 1.4471 | 0.2353 | 0.2363 | 0.2242 |
| revcomp | 0.3432 | 0.3376 | 0.3877 | 0.3294 | 0.3209 | 0.1007 |
| k-nucleotide | 2.1686 | 2.2007 | 3.2703 | 1.0626 | 1.0321 | 2.0961 |
| regex-redux | 1.1443 | 1.0993 | 1.0983 | 1.8041 | 1.7912 | 0.6279 |
| nbody | 12.1757 | 12.1434 | 10.8545 | 9.5951 | 9.5682 | 0.2917 |
| spectralnorm | 70.2471 | 72.7546 | 24.0414 | 7.2696 | 7.2505 | 1.5484 |
| fannkuch | 3.8722 | 3.9390 | 3.2040 | 0.2427 | 0.2402 | 0.2399 |

## SBCL kernel medians and startup view

Kernel is in-process timed work, while wall includes process startup, loading and driver overhead. The wall-minus-kernel column is an approximate SBCL overhead, not a measured Bender startup cost; Bender-wall/SBCL-kernel is a secondary mixed-boundary view, not a startup-adjusted Bender measurement.

| Program | sbcl kernel | sbcl wall−kernel | core kernel | core wall−kernel | best kernel | best wall−kernel | native wall / best kernel |
|---|---:|---:|---:|---:|---:|---:|---:|
| fasta | 0.1143 | 0.0696 | 0.1131 | 0.0717 | 0.0914 | 0.0404 | 26.05 |
| binary-trees | 0.0875 | 0.0442 | 0.0883 | 0.0436 | 0.0916 | 0.0408 | 57.45 |
| mandelbrot | 0.1749 | 0.0604 | 0.1752 | 0.0611 | 0.1610 | 0.0632 | 8.99 |
| revcomp | 0.2674 | 0.0621 | 0.2625 | 0.0584 | 0.0519 | 0.0488 | 7.47 |
| k-nucleotide | 0.9868 | 0.0758 | 0.9760 | 0.0562 | 2.0478 | 0.0483 | 1.60 |
| regex-redux | 1.7434 | 0.0608 | 1.7369 | 0.0543 | 0.5764 | 0.0515 | 1.91 |
| nbody | 9.5368 | 0.0583 | 9.5118 | 0.0565 | 0.2417 | 0.0500 | 44.91 |
| spectralnorm | 7.1707 | 0.0988 | 7.1763 | 0.0742 | 1.5012 | 0.0472 | 16.01 |
| fannkuch | 0.1928 | 0.0498 | 0.1931 | 0.0471 | 0.1927 | 0.0472 | 16.63 |

## Bender wall / SBCL wall ratios and 95% bootstrap intervals

| Program | source / best | source / shipped | plain / best | plain / shipped | native / best | native / shipped |
|---|---:|---:|---:|---:|---:|---:|
| fasta | 10.40 [10.12–10.84] | 7.45 [7.13–7.68] | 10.13 [9.86–10.59] | 7.26 [6.95–7.50] | 18.06 [17.37–18.70] | 12.94 [12.31–13.24] |
| binary-trees | 17.05 [16.75–17.64] | 17.14 [14.52–17.86] | 16.99 [16.67–17.44] | 17.08 [14.46–17.47] | 39.74 [39.42–41.22] | 39.96 [33.58–41.71] |
| mandelbrot | 9.32 [8.97–11.25] | 8.88 [8.55–9.29] | 9.64 [9.30–11.64] | 9.18 [8.91–9.54] | 6.45 [6.22–7.72] | 6.15 [5.90–6.51] |
| revcomp | 3.41 [2.65–4.37] | 1.04 [1.00–1.15] | 3.35 [2.59–4.39] | 1.02 [0.98–1.14] | 3.85 [2.97–4.98] | 1.18 [1.09–1.23] |
| k-nucleotide | 1.03 [0.99–1.11] | 2.04 [1.96–2.19] | 1.05 [0.98–1.08] | 2.07 [1.95–2.14] | 1.56 [1.50–1.63] | 3.08 [2.97–3.22] |
| regex-redux | 1.82 [1.76–1.99] | 0.63 [0.61–0.69] | 1.75 [1.72–1.79] | 0.61 [0.60–0.62] | 1.75 [1.70–1.76] | 0.61 [0.61–0.61] |
| nbody | 41.74 [41.13–44.35] | 1.27 [1.25–1.29] | 41.63 [41.18–44.30] | 1.27 [1.25–1.30] | 37.21 [36.73–39.28] | 1.13 [1.12–1.14] |
| spectralnorm | 45.37 [44.78–45.51] | 9.66 [9.52–9.71] | 46.99 [46.80–47.42] | 10.01 [9.93–10.15] | 15.53 [15.44–15.68] | 3.31 [3.27–3.35] |
| fannkuch | 16.14 [15.94–16.30] | 15.96 [13.31–16.39] | 16.42 [15.98–16.85] | 16.23 [13.57–16.73] | 13.36 [13.19–13.63] | 13.20 [10.97–13.75] |

## Ranked gap table

Sorted by native Bender / SBCL-best wall ratio, largest first. Binary-trees native registration is refused; its native-labelled image did not activate executors.

| Rank | Program | Native / SBCL-best wall [95% CI] |
|---:|---|---:|
| 1 | binary-trees | 39.74 [39.42–41.22] |
| 2 | nbody | 37.21 [36.73–39.28] |
| 3 | fasta | 18.06 [17.37–18.70] |
| 4 | spectralnorm | 15.53 [15.44–15.68] |
| 5 | fannkuch | 13.36 [13.19–13.63] |
| 6 | mandelbrot | 6.45 [6.22–7.72] |
| 7 | revcomp | 3.85 [2.97–4.98] |
| 8 | regex-redux | 1.75 [1.70–1.76] |
| 9 | k-nucleotide | 1.56 [1.50–1.63] |

## Activation proof

Telemetry-enabled native images were run at small size with BENDER_NO_PROFILE=1, with byte-exact output checks. JSON profiles list top native executors (and their entries); the complete generated executor inventories are retained alongside the profiles as `*-executors.json`. Small-input counts establish activation only, not performance-size coverage.

| Program | Native entries | Profile |
|---|---:|---|
| fasta | 59642 | [fasta](sbcl-parity-baseline-evidence/profiles/fasta.json) |
| binary-trees | 0 | [binary-trees](sbcl-parity-baseline-evidence/profiles/binary-trees.json) |
| mandelbrot | 44779 | [mandelbrot](sbcl-parity-baseline-evidence/profiles/mandelbrot.json) |
| revcomp | 20441 | [revcomp](sbcl-parity-baseline-evidence/profiles/revcomp.json) |
| k-nucleotide | 40218 | [k-nucleotide](sbcl-parity-baseline-evidence/profiles/k-nucleotide.json) |
| regex-redux | 33 | [regex-redux](sbcl-parity-baseline-evidence/profiles/regex-redux.json) |
| nbody | 13102 | [nbody](sbcl-parity-baseline-evidence/profiles/nbody.json) |
| spectralnorm | 6118 | [spectralnorm](sbcl-parity-baseline-evidence/profiles/spectralnorm.json) |
| fannkuch | 25246 | [fannkuch](sbcl-parity-baseline-evidence/profiles/fannkuch.json) |

## Fairness and limitations

- This historical matrix uses the repository's **frozen diagnostic sizes**, not the current published CLBG performance panel. An AI-authored check of the [CLBG benchmark descriptions](https://benchmarksgame-team.pages.debian.net/benchmarksgame/index.html) found that only Spectralnorm uses the same size (5,500). Repository → published sizes: N-body 5M → 50M; Fannkuch 10 → 12; Mandelbrot 1,600 → 16,000; Binary Trees 16 → 21; Fasta 700,000 → 25M; Revcomp and K-nucleotide use FASTA N=400,000 → 25M; Regex-redux uses FASTA N=400,000 → 5M. Keep the diagnostic baselines intact and report target-size correctness/timing separately.
- As documented in the [fairness table](../../bench/benchmarksgame/README.md#fairness-stance-per-program): binary-trees uses cons cells versus Bender two-slot arrays; fasta uses slab buffering versus a single big array; nbody and spectralnorm differ in array representation; as-shipped revcomp and k-nucleotide use character streams versus Bender byte buffers; regex-redux uses a hand matcher versus PEG. No documented algorithm mismatch for fannkuch or mandelbrot. SBCL-best also changes declarations, safety and/or I/O; see the table for each program.
- Builds, profile and timed trials were performed on the same native-enabled runtime. Native telemetry is enabled, so instrumentation may affect timings. Native executors are not equivalent to full native compilation.
- All four measurement roots pass `audit-tuple-comparison.py`; preflight covered all 54 program/arm combinations. Small smoke covered 162 checked runs. `git diff --check` passed. Evidence is machine-local and is not a self-contained portable audit archive.

## N-body at the published performance size: exact-output gate

An AI-authored single-shot matrix at `ac3ab662e` used the [published 50,000,000-step input](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/nbody.html). The page's downloadable output is for **1,000**, not 50M. The [published GCC #1 run](https://benchmarksgame-team.pages.debian.net/benchmarksgame/program/nbody-gcc-1.html) shows the exact 50M command and two output lines, `-0.169075164` and `-0.169059907` with LF after each line (26 bytes, SHA-256 `3e6c9ef9d26cfe312a4cd8e1b81b3f671b88fbce84de543e8c23c206a942504d`). Separate local C and Rust ports independently reproduced those bytes (and the upstream 1,000-step and local frozen 5M bytes). This checks formatted output, not trajectories or equivalent safety policies.

All seven additional arms matched the 50M published run byte for byte: Bender canonical VM, plain AOT, canonical native AOT, opt-in typed-vector native AOT with bounds off and on, shipped SBCL and best-SBCL. All native arms registered five frame executors. The opt-in pair used the same launcher and 200-credit runtime, with strips and shared division enabled, normalization off. SBCL used the in-process driver and common heap/stack settings. These are exactness checks only: there were no paired Bender/SBCL timings on this loaded host, no 50M speedup or parity claim, and no modification to the 5M baseline. Next compare all five Bender arms with both SBCL translations under a guarded order-balanced timing panel, keeping process-wall comparisons separate from SBCL in-process times.

Captured pages, nine outputs, source/image hashes and commands: `/private/tmp/nbody-clbg50m.91eIwv/`. `verified-matrix.json` SHA-256 `e3224f0019f0d66cbfc9df9bdf37a3add84c5398f4eabcb4b4fcdfd1a4f795df`; `oracle.json` SHA-256 `79accbc9473713746eded18bde267b08d242eaa682b9b5b6ea5a5093aee627b2`.

### Target timing runner preflight

The AI-authored scratch `timing.py` consumes the verified 50M commands and full arm environments, hashes inputs before and after blocks, and uses seven rotations plus their reverses after an excluded warmup. Every arm occupies every position twice; every pair order is balanced. Each block checks exact output, native registration when applicable, and background activity before/during/after (2-second sampling; measured process tree excluded from background CPU but not system load). A veto withholds the panel rather than retrying or rescuing favored arms. Whole-process wall ratios use only whole-process wall; SBCL `kernel_s` remains separate. Runner checks accepted all seven retained correct rows and rejected wrong output, nonzero exit, missing native registration and invalid kernel timing. The host failed the live preflight (load 5.12 against ≤4; busiest process 130.1% against <80%), so no 50M timing was attempted. This guard is conservative and sampled, not a thermal or continuous isolation certification. Runner and preflight SHA-256: `e8203d1d4319329e790901c13570e159d28f5cc90a035e88ff3b7b823bab48cd` and `a49f1b8120fb29d297fc8f79507421830a73029979a49ebfc3721f35f71da5fd`.

## FASTA at the published performance size and downstream input freeze

AI-authored single-shot correctness runs used [FASTA N=25,000,000](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/fasta.html). The [downloadable upstream reference](https://benchmarksgame-team.pages.debian.net/benchmarksgame/download/fasta-output.txt) is for N=1,000 and matched the local small reference and both C/Rust ports. At N=25M the two ports independently produced the same 254,166,745 bytes; Bender VM/plain/native AOT and both SBCL arms then matched those bytes exactly (seven runs total). Native AOT registered four frame executors. This is a cross-port reference at the published argument, not a claim of a downloaded 25M output or of timing parity.

| Downstream published input | FASTA argument | Bytes | SHA-256 |
|---|---:|---:|---|
| Revcomp and K-nucleotide | 25,000,000 | 254,166,745 | `3fcf4f78104c8a65ef210fe1d469f4e473456c791225f2f1f9114f4986aa09fa` |
| Regex-redux | 5,000,000 | 50,833,411 | `97197f5957a12f8a859ba7edff6d97994daa18afacd77db21fa68c6f2e447e38` |

Both downstream inputs were independently reproduced by the C/Rust ports and are scratch artifacts only. Outputs and manifests under `/private/tmp/nbody-clbg50m.91eIwv/fasta25m/`; `verified.json` SHA-256 `287d120320c482588b7d4825878b92ca5d7985f52b9f7be5911bba7932667db1`. No paired timings or changes to the repository's frozen diagnostic inputs.

## Revcomp at the published input size: exact-output gate

The [Revcomp description](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/revcomp.html) requires the FASTA N=25M stream on stdin for performance, rather than a numeric argument to Revcomp. Its [downloadable input](https://benchmarksgame-team.pages.debian.net/benchmarksgame/download/revcomp-input.txt) and [output](https://benchmarksgame-team.pages.debian.net/benchmarksgame/download/revcomp-output.txt) are the N=1,000 correctness pair. The AI-authored matrix checked all seven arms against that small upstream pair, then reopened the same frozen 254,166,745-byte target input for each fresh process. Both SBCL arms ran the zero-argument driver with `BENCH_ARGUMENT` absent and the same heap/stack settings; no FASTA generation was included in their execution.

The local C and Rust ports matched byte for byte at target size, producing 254,166,745 bytes, SHA-256 `e5730d4fd55c464f276e5c6062c80f46e0a735281de15d8c957e2731a9baf70e`. A separate streaming check verified the three preserved headers, 60-column wrapping with a final partial line per record, uppercase IUPAC alphabet, and 50M/75M/125M bases. Canonical Bender VM, plain AOT, native AOT, shipped SBCL and best-SBCL all matched the cross-port reference exactly. Native AOT registered three frame executors; a separate small work-profile witness confirmed actual `main` and `emit-reverse-complement` native activity, not that the whole target path ran natively. The repository's 400,000-argument diagnostic remains unchanged. No guarded performance block was taken here.

Sources, input/output hashes and saved outputs: `/private/tmp/revcomp-clbg25m.aP20QV/`; `verified.json` SHA-256 `95e246ab3adf48817a5c88f6e9d82e95de2f5b92dc0e96c9d6f8ad99447724b6`; small native work profile SHA-256 `01e15e03d5a63f69f8767bd189b75f4e2c02fa4c073c6b0e99fcc74751e280ac`.

## K-nucleotide at the published input size: exactness and SBCL heap requirement

All seven arms matched the [upstream N=1,000 input/output pair and format](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/knucleotide.html). At the published FASTA N=25M input (254,166,745 bytes; same hash as Revcomp), a separate AI-authored streaming correctness oracle verified 125M bases in record THREE. Its 259-byte result matched both full-table C/Rust reference ports, including the order of the frequency rows, three-decimal output, separators and nested pattern counts (SHA-256 `f8c042fe770dda8f870b967605ea40ca2e353f2bdf92e89a327209dd31d445c7`). The streaming oracle does not do the required library table lookup/update work and is **not** a timing arm; output parity alone does not certify upstream work-rule compliance for the repo ports either. The benchmark arms retained their existing algorithms, reads used fresh stdin files, and `BENCH_ARGUMENT` was absent.

Bender VM/plain/native and best-SBCL passed at the original settings. Shipped SBCL at `--dynamic-space-size 2048` failed during `KN-EXTRACT-THREE`, before output, with heap exhaustion (500,000,016 bytes requested, 403,111,936 available). This was a resource failure, not a differing frequency result. **Both SBCL arms then matched exactly at the same 4096 MiB heap** and unchanged stack, FASLs, stdin, and driver. Record the 2 GiB failure separately; use a predeclared same heap for both SBCL arms in any eventual paired target comparison. Do not score the failed arm as a Bender speed win. Native AOT registered four frame executors; a separate exact small work-profile witness showed executed native ops in `count-kmers` and `count-specific` (not all work ran natively). No paired timing was attempted.

AI-authored runners, oracle, sources/hashes, all outputs and the original error: `/private/tmp/knucleotide-clbg25m.C1obxK/`; `verified.json` SHA-256 `f249f42067de80ad59c6cf1f9584c6b00bbbecd88acb9761238042c35eb03a78`; matched-heap `heap4096.json` SHA-256 `62e1a4402a6d242612b7ef9d246af9890b0a742d2f6d05414439b64bb963e9a0`.

## Regex-redux at the published input size: exact-output gate

All seven arms matched the [published small input/output pair](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/regexredux.html). At the published FASTA N=5M input, all seven (Bender VM/plain/native, shipped/best SBCL, C/Rust ports) also matched a separate AI-authored Python byte-regex oracle, including nine counts, blank line and three lengths **50,833,411 / 50,000,000 / 27,388,361**. The output SHA-256 is `a37e6da1d43b332d5c0f4fc25b76090e9095d4c97c25f1a7186385e87706e4af`. Each process reopened the same verified stdin; SBCL used the zero-argument driver and 2048 MiB heap. Native AOT registered two executors, and a separate exact small-profile witness confirmed VM/native executor work in `main` and `count-patterns`, not native compilation of the PEG engine.

This is exactness on the frozen workloads, not equivalent engines or general regex semantics. C uses POSIX ERE, Bender uses PEG, and the Rust/SBCL comparators use fixed matchers. Bender's `peg/find-all` visits each start and can count overlaps (`"aa"` in `"aaa"` yields starts 0 and 1); the byte-regex oracle consumes matches and yields only start 0. An independent overlapping scan gave the same nine counts as nonoverlapping matching on the 5M stream. Replacement consumes each match and feeds the result into the next pass. No attempt was made to change the benchmark algorithm or the library's overlap semantics. No paired timing was taken.

Artifacts: `/private/tmp/regexredux-clbg5m.RwGpnP/`; `verified.json` SHA-256 `206450ab462ba21838bf1567018699f9ff8270f45e2ff8b5a8b6d52ad7f1c462`; small native work profile SHA-256 `936d5d9f9e11e1d0a161994d8bff2063597afc32eeadd08a6f2d1917deafe614`.

## Fannkuch-redux at N=12: published oracle and exactness progress

The [CLBG description](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/fannkuchredux.html) gives N=12 for performance. Its downloadable format check is N=7. The [published GCC #1 run](https://benchmarksgame-team.pages.debian.net/benchmarksgame/program/fannkuchredux-gcc-1.html) gives `3968050` and `Pfannkuchen(12) = 65`, with LF after both lines (29 bytes, SHA-256 `4265a65135c506a68d90d6474003fb9030b7ee244a06c046bd89b3932a28ce20`). All seven canonical arms matched N=7. At N=12, all seven arms matched. Final `verified.json` SHA-256 `e09f4c791f979f03cf68e20f2c9b710db5af44c1caf5e5d04c77d90dee3e25a7`. Shipped and best-SBCL use the same source apart from an attribution comment. An exact small native work-profile run exercised `count-flips` and `fannkuch-core` and registered both executors; it does not establish whole-loop native execution at target size.

The AI-authored C checksum census performed every addition through a checked int64 intermediate at N=12: observed range −2,926,179 to 5,805,558, within signed 32-bit, with exact final bytes. This is a measurement of the current enumeration, not a bound for larger sizes or reordered parallel reductions. Bender's double accumulator can exactly represent even the conservative bound `12! × 65`. No production changes or paired timing. Artifacts and incremental `verified.json`: `/private/tmp/fannkuch-clbg12.FlNkzo/`.

## Binary Trees at N=21: published oracle and exactness progress

The [CLBG description](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/binarytrees.html) specifies N=21 for performance and N=10 for the downloadable format check. The [published GCC #3 run](https://benchmarksgame-team.pages.debian.net/benchmarksgame/program/binarytrees-gcc-3.html) prints 11 lines: stretch depth 22 with 8,388,607 nodes, nine batches at even depths 4 through 20, and long-lived depth 21 with 4,194,303 nodes. Its 455 bytes (including literal tabs and the final LF) also match the published GCC #1 result and an AI-authored arithmetic oracle (SHA-256 `341de11a51feab3d8122b4b5d6a68b038a2d14434aa9bc2372f39300bf5f48e1`). The oracle validates output only; it is not a substitute for allocating and walking every tree.

All seven arms matched N=10. At N=21, local C/Rust and both SBCL arms matched; both SBCL arms used 2048 MiB with the same driver and stack settings. The Bender VM, plain AOT, and native AOT target checks also matched (all seven arms exact). Final `verified.json` SHA-256 `3d5da181a38b42dba2398946e612efca86a2ff37827724e398b3a0946fcdc3c3`. Small native work-profile evidence is limited to `main`: one executor, 9,627 native ops, 2,580,590 interpreted dispatches. The recursive tree allocation and traversal functions have no generated native executor in this image. Representation and collection policy remain different: two-slot arrays for Bender, cons cells for SBCL, and explicit allocation and release in C/Rust. Releasing the Bender stretch tree reference permits collection but does not guarantee collection before building the long-lived tree. No tuning, forced collection, or paired timing was used.

AI-authored check runner, oracle extraction, outputs and small work-profile witness: `/private/tmp/binarytrees-clbg21.QlH20A/`; `verified-controls.json` SHA-256 `cb8f522b87badd4f2c95f719c404a356c50fcdc009332dfb04c24d96037b0298`; `small-native-work.json` SHA-256 `32c24646e65ea0287057114b8e1585d935c037b2cdab1befee5da03638d3d325`.

## Mandelbrot at N=16,000: strict-FP oracle and an odd-width failure

The [CLBG description](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/mandelbrot.html) specifies N=16,000 and provides the **N=200** binary format check only. All seven arms matched that 5,011-byte reference (SHA-256 `97610473750700638fc63d13cfa49d339b67c18e7f26b3f9c9acb61e746472d5`). At N=16,000 the C and Rust references matched on all 32,000,015 bytes, header `P4\n16000 16000\n` plus 16,000 rows of 2,000 bytes. The output SHA-256 is `609262469ee6a0262ccd03932e557f745c9e7b997ad17835a02a0232a64807be`; this is a locally reproduced strict-FP reference, not a downloaded upstream 16,000 image. Fused multiply-add/subtract opcodes were absent in both reference executables' text disassemblies. Both SBCL arms and all three unmodified Bender modes matched at N=16,000 (all seven arms exact). Final `verified.json` SHA-256 `7cb172b3c5428f48044d657682eb3c8f1aa7c2a064bb50335d05a784fee8f670`. Binary stdout is compared without decoding or normalization.

An independently chosen N=9 control revealed that **all three unmodified Bender modes fail before producing PBM bytes**: the capacity expression passes `51.125` to `buffer/new`, which requires an integer. This is benchmark source arithmetic, not evidence of a native-code defect. The published N=200 and N=16,000 widths are divisible by eight and do not reach that error. An AI-authored scratch candidate computes `row-bytes = div(n+7, 8)` before allocating. At N=1/2/7/8/9/15/17/201 all three scratch modes matched the C port, including zero low-order padding bits; both scratch AOT modes also matched the upstream N=200 bytes. Candidate SHA-256 `3878bc722258fae4a3532bb9c45b4294ee4dde3360d3302db0d269b92a675ad7`. No repository benchmark source, fixtures, or defaults were changed, and the scratch candidate is not the published-size comparison arm.

AI-authored runners, checked PBMs, error logs, and disassembly: `/private/tmp/mandelbrot-clbg16000.w5Ob7j/`; `round44-snapshot.json` SHA-256 `9eb5f79a3cf3bc74619f32b4e6c01e6c281fe9d63ba0f317498e9397b1782bed`. No paired timing was taken.

## Spectralnorm at N=5,500: exact-output and codegen checks

The [published GCC #1 run](https://benchmarksgame-team.pages.debian.net/benchmarksgame/program/spectralnorm-gcc-1.html) gives N=5,500 and `1.274224153` followed by LF (12 bytes; SHA-256 `f9d5b5e3eb7657cf1bbba4cc856651864df9cd9fd9a6be9b9bc5fcbb67150deb`), exactly the repo's existing diagnostic bytes. At both N=5,500 and the [upstream N=100 format check](https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/spectralnorm.html), all seven arms (Bender VM/plain/native, shipped/best SBCL, C/Rust ports) were exact. This verifies rounded output, not each intermediate bit. All Bender modes use ordinary arrays for this matrix.

The AI-authored fresh source-bytecode capture has 124 instruction rows identical to the retained capture; this does not establish native code identity. The fresh native image emitted one `A` kernel and three frame executors (`Au`, `Atu`, `main`); an exact N=100 work-profile witness recorded native ops in all three. Both SBCL FASLs were disassembled for all five functions. Shipped `Au`/`Atu` call out to `spectralnorm-a` and access boxed double-floats; best inlines the denominator, divides with `FDIV` in the two hot functions, and reads unboxed float64 elements directly. No fused multiply-add/subtract opcodes appeared in these disassemblies. The best arm uses lower safety and different representation; it is not a pure codegen-only comparison. This is static evidence, not a bottleneck or speedup measurement.

AI-authored exactness runner, outputs, generated C and SBCL/Bender disassemblies: `/private/tmp/spectralnorm-clbg5500.I2xroz/`; `verified.json` SHA-256 `4dcb5c57efeda68b4c5269e6da527b5611309b6ea46464ad3aa49ad6630ee4e1`; generated `native.c` SHA-256 `3ddca168b1c6976c4abbdb1852eff5ef7e00858553cfd274512d84437b84a95c`. No paired timing was taken.

## Target-size evidence index

The AI-authored local audit at `/private/tmp/clbg-exactness-index.RKbhH9/audit.py` (SHA-256 `e9f1a87eef787ba0e2306abea4b0a0aa5d16bdafb5a103e814c0871298ca00f3`) validates actual retained bytes, artifact/source hashes where recorded, workloads, SBCL argument/heap settings, and native registration evidence. It requires the same 4096 MiB SBCL heap for both K-nucleotide successes, preserves the 2048 MiB failure separately, validates both frozen downstream input sizes, and distinguishes the two optional N-body bounds arms from the canonical set. The FASTA manifest attests source and output hashes, not execution-time image hashes; the local audit inventories the extant FASTA artifacts accordingly. Registration is not a dynamic target activation claim. The index is machine-local and does not turn these exactness rows into timing evidence or independently certify generation flags for the two optional arms.

`final-index.json` SHA-256 `2e71e238b17f65c3c15391a6954b325c1aecc918bfeae59a3d9dc693a804337e` contains **63/63 canonical exact rows** (nine workloads × seven arms), plus two optional exact N-body rows. A wrong expected hash is rejected; `--require-complete` returned nonzero while plain AOT rows were pending and zero only after both Mandelbrot and Fannkuch completed. Pending never fell back to a small run. The timing preflight withheld performance sampling while an exactness job was still active (one-minute load 4.60, Fannkuch process 99.1%). Spectralnorm N=5,500 is the first candidate for a guarded paired panel across the five Bender/SBCL implementations. Report whole-process wall ratios and keep SBCL internal times separate.

### Spectralnorm guarded timing preflight and target work attribution

The AI-authored five-arm pilot runner (`panel.py` in the Spectralnorm artifact root, SHA-256 `1b66061beac8f08b099c422f93e7d2b8914a859c2cc57b21d4ee488b4740f7e2`) uses the exactness manifest's commands and complete arm environments. Its ten Williams orders place each arm twice in each position and each ordered adjacent pair twice. One equal excluded warmup precedes the panel. The runner revalidates executable/FASL/helper/source/oracle hashes, checks exact output at every launch, and vetoes the whole panel on a failed guard or incomplete block. Its exploratory interval is a paired t interval on the ten block log wall ratios (no claim that it accounts for host autocorrelation or simultaneous comparisons). The stopwatch is spawn-to-observed-exit; the monitor samples separately but still competes for scheduling. Synthetic checks verified the order counts, six known paired ratios and rejection of a vetoed panel; retained outputs verified acceptance and four invalid-output/exit/telemetry cases verified rejection.

**No timing samples were taken**: the first quiet sample failed both limits (one-minute system load 4.81 vs ≤4 and busiest other process 172.8% vs <80%). This sampled guard does not exclude aggregate contention or certify thermal state. `r47-panel/manifest.json` SHA-256 `f79197616b4ac76af3b279b432669bc9fed820308de22717a128e19d897f3b80`.

Separately, an instrumented N=5,500 native run remained byte-exact. It counted **12,102,265,768 native executor ops** and 18,243,189 interpreted dispatches, with 6,051,100,060/6,051,100,061 executor ops attributed to `Au`/`Atu` and 65,647 to `main`. Thus over 99.999% of the counted executor work is in the two matrix-vector traversals (1.21 billion element visits by the algorithm); this is neither share of time nor a count of CPU instructions, and helper/kernel internals are not expanded by the executor-op counter. It supports starting the next attribution at those traversals, not optimizing the final reduction based on the total. `target-native-work.json` SHA-256 `f39656e8528b17017b05948893b18ad83a2efc9f46831bd83026f3c94d3f2216`.

### Spectralnorm native helper and polling stack sample

An AI-authored diagnostic sampled the exact N=5,500 native image once for five seconds at nominal 1 ms, with registration and final output verified. Of 4,159 main-thread samples, 1,760 terminated at `kevent` (1,758 through the scheduler poll stack); do not attribute that bin to arithmetic or assume it is removable. In the 2,399 non-`kevent` samples, the mutually exclusive bins included: **851** self in `Au`/`Atu` executors, **555** in `bender_native_poll` or its immediate TLS lookup, **193** self in `nx_s4_pure_cfun`, **184** in `A_wrapper` or its immediate TLS lookup, and **116** in `bender_native_buffer_push_string_ready`. These are sampled stack positions in one perturbed window, not fractions of whole-process time, independent repetitions, or a performance qualification.

The native disassembly and generated C establish that the ordinary-array loop still loads its `A` closure binding, checks a generic call ladder, and invokes a guarded C-function wrapper indirectly at PC 10. `A_wrapper` executes an `FDIV`; rare VM-boundary exits do **not** mean an absent per-element C call. The sample's buffer readiness helper appears beneath this site; it attempts an inapplicable callee identity probe, not a successful buffer copy. PC 11 has checked array access and a call poll, and the inner latch PC 15 polls again. The executor op counters exclude helper/kernel internals. Next use untimed site-local outcome counters at PC 10 (pure wrapper path vs fallback; buffer probe outcome) and PC 11/15/18 (array and poll outcomes) to establish dynamic coverage before any optimization decision. This does not reopen typed execution, change admission, or weaken polling.

AI-authored sample, leaf parser and disassembly: `/private/tmp/spectralnorm-clbg5500.I2xroz/r48-sample/`; manifest SHA-256 `8b945ec83d503c3ce34d2b8b71030e845669ce77e0a5fd4f49ef53c81effbe0d`; leaf census SHA-256 `a34facd0363249fca49db2d61fad34ddbfcefbb12c95c0e628d0eeb0135c62a3`.

### Spectralnorm site-local outcome census

An AI-authored scratch witness added counters to the exact generated `Au`/`Atu` descriptors and `A_wrapper`, without changing emitted poll, call, store, or fallback decisions. The no-op relink had byte-identical 728,416-byte `__TEXT,__text` to the frozen native executable (SHA-256 `ca95d8259e83c0766911d22d2cd7b604afc560bb508b967b8c10c4dd5b6dcf87`). Both images matched the upstream output at N=100 and N=5,500, with `BENDER_LANES=0`, default count budget, and the same strict-FP flags. The 67-counter audit conserved all reached outcomes and rejected three single-counter corruptions.

| Site, summed over both executors at N=5,500 | Reached | Native commit | Interrupted |
|---|---:|---:|---:|
| PC 10: `A` wrapper call | 1,210,000,000 | 1,203,919,596 | 6,080,404 |
| PC 11: array call | 1,203,919,596 | 1,197,839,198 | 6,080,398 |
| PC 15: inner latch | 1,216,080,405 | 1,210,000,000 | 6,080,405 |
| PC 16: row store | 220,000 | 220,000 | 0 |
| PC 18: outer latch | 220,000 | 218,895 | 1,105 |

PC 10 performed **1,210,000,000 buffer-readiness probes with zero buffer commits**, and all its native commits used the pure C-function path. The wrapper itself ran exactly 1,210,000,000 times, including 6,080,404 calls outside the counted native site. PC 11 read the array payload before the poll; 6,080,398 native reads were interrupted before commit. No type/shape refusals or direct-alias commits occurred at the two measured call sites. The inner latch retry count is why reach exceeds the element count. Missing native commits are not an independently instrumented VM ledger. This confirms the frequency of the rejected buffer probe, not its performance impact. A candidate experiment should preserve dynamic callee checks, ordering, existing polls and all fallback behavior, and be tested adversarially against actual buffer calls before any paired performance decision. No typed-execution reopening or production change.

Scratch sources, diff, and evidence: `/private/tmp/spectralnorm-clbg5500.I2xroz/r49-census/`; `witness-5500.json` SHA-256 `00a5270eddffa2297c945fa3c27d9827443d28ad509805b0d02a305e2225a5b6`. No timing inference from the instrumented run.

### Scratch Spectralnorm call-ladder ordering experiment

The AI-authored scratch candidate moves the existing pure C-function block before the buffer block **only in the `BENDER_CFUNCTION` case of `Au`/`Atu` PC 10**. Independent review confirmed both guards only inspect arguments without allocation or mutation before the existing poll, and their accepting sets are disjoint (known pure math/wrapper with numeric args vs exact `buffer/push-string` with a buffer receiver). The change moves complete eligibility/poll/commit blocks: no poll, argument, result, or fallback logic changed. It does not alter the separate `BENDER_FUNCTION` alias branch. This is not approval to reorder arbitrary call guards.

The scratch candidate reproduced the upstream bytes at N=100 and N=5,500 and retained identical deterministic native work summaries and per-executor operation/exit totals. A separate dynamic-callee fixture exercised both blocks at the **same call site**, including pure `math/pow`, insufficient buffer capacity, self append, empty bytes, invalid args and an unrelated C function. All 54 control/candidate differential cases matched VM results or error text, buffer bytes and interrupt PC traces across S4 off/on and inherited budgets 1/2/200. Budget 1 reached the harness's 100-interrupt cap before cooperative completion; the successful budget-2 cases also exercised real interrupts. The pure-first fixture recorded zero readiness probes on numeric `pow`, while preserving real buffer commits; intentionally using buffer-first code in that check failed the zero-probe assertion. The compiled Spectralnorm image differs at two generated sites only; neither the production emitter nor portable code paths were changed or generally qualified.

The six-pair AB/BA scratch diagnostic was **withheld at preflight**: one-minute load was 2.09, but the busiest other process measured 100% CPU (limit <80%). It launched no timing block and provides no speedup evidence. Artifacts: `/private/tmp/spectralnorm-clbg5500.I2xroz/r50-order/`; candidate binary SHA-256 `65ec62b409c205f55eceb20fb806beaeb6664ba35ef09449bd05c7555080f861`; differential log SHA-256 `b750f5c8af9f9b8bc3664aded9a227a6e152baba1d12cdf4a5ada7beed02d1c5`; timing veto manifest SHA-256 `12c82b7df9c23775f4e4323ce4cfb74bf7bac46b90ba458ec262a4820d1f29aa`.

### Call-order portability and exact buffer boundary follow-up

The same 54 dynamic-callee cases passed with a freshly compiled scratch runtime using **both `BENDER_NO_NANBOX` and `BENDER_NO_COMPUTED_GOTOS`**. Two additional AI-authored buffer tests observed the live call PC 5 after an inherited one-credit interrupt, for both a 5-byte append into capacity 5 and the same append into capacity 4. At the interrupt the buffer had count zero and unchanged capacity, and the native witness recorded one readiness probe and no commit. Cooperative resume performed exactly one append, returned the receiver, and matched all five bytes against the VM oracle. Control and candidate logs matched in both representations (56 rows per image); this is same-site fixture evidence, not a general portable-emitter qualification. Scratch fixture SHA-256 `ad8415ed3f38d7aeebb1e79f2eafc006991219df7631bb52bb07de979c24570f`; shared log SHA-256 `f423000899a52ef93d68f863fac1ffc71ac6de0999af4220d4aa612c0f693106`.

An independently reviewed fresh quiet preflight again vetoed the diagnostic (load 3.37, busiest other process 173.6% CPU against <80%). No warmup or block ran, no interval was computed, and no ordering change was promoted. `timing-r51/manifest.json` SHA-256 `f392d8c7f36a7bf0fbe204a51c2233f8151ed1697023a2b6baf22e61cc4f42a3`.

### Target-size probe-elimination witness

An AI-authored matched diagnostic applied the same 67-counter instrumentation to both exact generated C inputs. Its control source matched the previous witness byte for byte, and the instrumented diff still contained only the two whole-block swaps. The probes increment immediately before the existing readiness call, not a duplicate evaluation. All four runs (two images at N=100 and N=5,500) matched upstream with positive registration and conserved call, store and poll outcomes. A buffer-first control fed to the candidate audit failed the zero-probe assertion.

At N=5,500 each executor went from **605,000,000 buffer-readiness calls to zero** at PC 10, with **all other 65 counters identical**, including 1,210,000,000 total wrapper calls and the same native interrupts and commits. The same verified reduction was 200,000 → 0 per executor at N=100. This proves elimination of those dynamic probes on the frozen Spectralnorm path, not elimination of work for real buffer callers, lower wall time, or general eligibility for swapping branches. The host was already outside both quiet limits at the start of the follow-up, so the timed panel was not reattempted. No production integration.

Artifacts: `/private/tmp/spectralnorm-clbg5500.I2xroz/r52-probes/`; `base-5500.json` SHA-256 `00a5270eddffa2297c945fa3c27d9827443d28ad509805b0d02a305e2225a5b6`; `candidate-5500.json` SHA-256 `5d55d85eb92a727d00c07e839aa2cb18fe428239187de03436b335cb9c1a3fcf`.

### Current-tree callprof scaffold regression

With the timing guard still ineligible (busiest process 125.7% CPU, despite load 3.04), an AI-authored regression run isolated the existing callprof scaffold at `ac3ab662e`. In `/private/tmp/callprof-r53.SM5jWl/`, fresh amalgamated `make -j2 CFLAGS='-O2 -g0 -DBENDER_CALLPROF -DBENDER_CALLPROF_TEST' build/libbender.a` followed by `make` with the same flags and target `test-callprof` passed. The green aggregate includes the standalone process admission and identity/mutation checks, disabled macro non-evaluation and disabled object symbol check, and actual enabled runtime admission plus success and injected failure for each of five launch routes. Concurrent init, sticky notes, saturation, reentry and signal-note tests also passed; failure diagnostics in the log are expected for the injected routes. Native executors were not enabled in this build. Build log SHA-256 `6afd2d0e8add846cab25ec9e22c5d9dca70a768f09db0941e8ba99dcd3060f43`; gate log SHA-256 `1bb32229c3f2778c6ca3c58ee5fe0bace0ed2be144650588d6167c0f22b274d2`.

A separate modular baseline plus `test/callprof-mutation.py` rejected all **36 omissions** (eight runtime hook sites and 28 known reason-mask bits); it required assertion or route-failure witnesses rather than counting a build failure as detection. Mutation log SHA-256 `fc7c69d75e9a1364392f3b6861fb507b0540895b99b6373e677b067dd73eadf8`.

This checks the existing fail-closed scaffold and identity cache, not activation of edge/timing counters. `callprof_complete()` still returns false (`implementation_not_validated`). Macro-off isolated-object checks are not the immediate-parent executable-section, ABI/layout, full suite or runtime-overhead gates. No source changes, default flip, or timing samples.

### Independent replay of the landed callprof 3b-1 extraction

The GC gate extraction already exists at `775eaacff` (immediate parent `8342dcb00`). The AI-authored replay verified 4,420 verbatim moved bytes (66 lines: two scales and `maybe_collect`), one guarded include at the original position, and one registration in each of Make, Meson and the amalgamation list. The `vm_checkgc_*` wrappers remain in `vm.c`. This is an include-based extraction, not an independent compilation unit. Later GC pressure work at `7f6c80b7b` was deliberately excluded from this immediate-parent comparison.

The two revisions were built under the same scratch path, Apple clang 21.0.0 arm64, amalgamated `make -j2 CFLAGS='-O2 -g0' build/bender`, profiler and native-executor macros off. **All executable sections and sorted `nm -an` output were identical** (`__text` 684,552 bytes, `__text_hot` 53,808 bytes). The raw binaries were *not* identical with Git build stamps: all 89 changed bytes belong to the nine-byte embedded revision, the 16-byte Mach-O UUID, and 64 bytes in the ad-hoc signature data. A generated-C preprocessor stamp override does not replace the already marshalled embedded revision; the unmodified section comparison and exact byte-offset classification are the evidence, not postprocessing claim of whole-binary equality. `sections.json` SHA-256 `2a2bd1c3500dad1f0545a50d7ceed78cfee75f984d05cdfd668c6e4eaed46b86`.

At the extraction revision, default `make test`, callback refresh (included), and **492** byte-identical `test-callgraph-golden` cases passed. The extraction amalgamation separately compiled with `BENDER_CALLPROF` and `BENDER_CALLPROF_TEST` and passed the focused aggregate, including route/admission tests. No independent requalification of feature-on TTFX/opcode telemetry, modular build equivalence, or ABI/layout beyond the symbol comparison was attempted here. All raw evidence resides in `/private/tmp/callprof-3b1-r54.MFOX7H/evidence/`; default suite log SHA-256 `85c82507bae82751126220439b6f3daa6c4311247f8afbf22b30bde847948738`; enabled focused log SHA-256 `b4609ea155ba2aef88ae6284ccffe2ebd9329cd39d73681b0b2e9e210d6125d8`. This does not implement or authorize 3b-2: a separately reviewed bounded successful-edge transaction and fail-closed pre-operation policy must fit its own immediate-parent no-growth gate. No new runtime edit or performance claim.

### Callprof 3b-2 scratch counter transaction and live-frame preflight

An AI-authored owner-thread C99 model stages one pending ticket using copied `(caller ID, instruction word offset, callee ID)` only. Reservation preflights the bounded edge table and **both** counters without publishing either count. A rejected install cancels the ticket; sticky stop, reentry, a stale ticket, exhaustion and an invalid ID/PC do not publish a half-edge. Successful install commits edge and callee counters with no intervening observer or callback. Standalone strict C99 and ASan/UBSan passed the focused cases plus all 1,048,576 length-ten traces over reserve/success/failure/stop; explicitly omitting the callee increment or its saturation preflight failed the expected assertions. These are synthetic counters, not a demo of VM liveness, cross-thread publication, or successful profiler admission. `/private/tmp/callprof-r55-model/`; `edge.c` SHA-256 `7d49dfb386edb5389c00223fd2f8f0baf548a55a57c98cb16b43243ab4663042`; `test.c` SHA-256 `aabb168c3f0ef36c4c02de7dd2ba2827c97a00b7820fa6da5adbcb8c6e8c4632`.

Independent source review at `ac3ab662e` identified an additional live-frame admission condition: **ordinary fixed arity and sufficient stack capacity do not imply an allocation-free frame install**. An extant native-v2 attachment can divert `bender_fiber_funcframe` through `NV2_FRAME_ENTER` into `bender_native_frame_v2_funcframe`, whose identity push allocates and can panic. A future sealed subset must exclude that route before reservation (without reading or changing v2 authority), as well as debug refresh, trace/callback paths, varargs/struct args, growth and invalid checked sizing; tail install additionally needs an exclusion for old-env detachment. Resolve live caller/callee and bounded word-PC before mutation, preserving the original superop fallback word. Do not retain frame or argv pointers across installs or use successful install as proof of unchanged profiler state. Classify a refusal before the unsupported operation, but otherwise allow the VM to execute its original path. Existing sealed admission is test-only, with no production edge/timing events. No runtime hook, ABI change, timing or reopened track.

### Real frame-install control for the scratch preflight

An AI-authored scratch fixture called the actual `bender_fiber_funcframe` at `ac3ab662e`. With fixed arity and exact spare capacity, the helper installed the child, kept the original stack pointer and GC pressure, preserved the caller frame and arguments, and correctly nil-filled the new slots. The synthetic edge model committed one row only after success. Preflight refusals for wrong arity, non-ordinary shape, trace, out-of-range word offset, insufficient capacity and checked overflow did not mutate the fiber metadata or occupied value-stack bytes. The supplied word index is a fixture input; this does not prove live interpreter PC provenance.

A v2 attachment to an **unrelated** definition caused the oracle to refuse the same call, while the unmodified frame helper issued and retired a child identity. With the test-only v2 allocator fault enabled, the same call panicked before any value-stack mutation and recovered on retry. Both arena 0 and arena 1 produced identical results. Removing the oracle's attachment exclusion made the test fail with `preflight expected 1 got 0`. The count queried in this single-threaded fixture is a relaxed process-wide gate, not a synchronization barrier; this establishes the need to exclude the route, not how to safely seal a future concurrent runtime. No VM hook or production registration policy was changed. `/private/tmp/callprof-r56-frame/`; final fixture SHA-256 `4b8535ad56c83324380dba34c2f98e12d76737334cde6a9877f03f3c9f5e28c8`, matched fault log SHA-256 `87e45661fcd5a2cc7318c545355509ed76d7d75d7fcc3afd20cd6d0e8a033097`.

### Live instruction-word PC evidence for callprof design

The existing superop suite passed **18,573/18,573** checks with native execution disabled. An AI-authored separate fixture compared disassembled instructions to the **existing legacy shaping profiler**, not callprof. For each of 19 calls per site, `callk`, `calli`, and `call1` falling back to an ordinary Bender function retained the original fused instruction word offsets `[0, 1, 2]`. The unfused equivalent recorded its own `call` offsets `[2, 5, 7]`; the two-argument ordinary `call` recorded offset 1 in both codegen modes. Only the expected slots had an edge, with native count zero. A bad-arity call recorded none; a container fast-path call recorded receiver evidence at the original word but no function frame edge. The fixture produced identical output in computed-goto and freshly compiled `BENDER_NO_COMPUTED_GOTOS` builds. Removing the word-zero edge from the captured slots failed the oracle (a negative test of the checker, not a VM mutant).

Independent source review confirms the superop fallback pushes the argument and refreshes the stack, then goes to the ordinary handler **after** its poll, without advancing the word PC. Capture must use the live caller before rebinding `func` and before installation; never infer the PC from an expanded list or a saved `argv`. These tests do not justify reusing the allocation-capable legacy profiler, treating a failed/error path as a successful edge, or enabling new admission. No timing attempted with load 5.94 and peak other-process CPU 157.9%. Evidence `/private/tmp/callprof-r57-pc.4F4VUQ/`; fixture SHA-256 `ce2a6906eb3ecab5002930bd779959524fde3e1ca1c4cf63bc812918e98161cd`; matched log `28ade2685c33df3cad51b3cf4731b3f642cdb8cc28a923e3a3332399c9edc3d0`.

### Machine-local artifact handoff

Run the AI-authored read-only verifier from the checkout root:

```sh
python3 tools/bender-codegen/verify-parity-evidence.py \
  /private/tmp/clbg-exactness-index.RKbhH9/final-index.json \
  --support docs/internals/sbcl-parity-support-inventory.json
```

Both manifests are pinned. The verifier rechecks the expected workload/arm sets, matched K-nucleotide heap, FASTA stdin links, all output classes, and the retained sizes, resolved paths and hashes. The full invocation verified **196 exactness files and 40 support files**; the five pinned timing vetoes each contain zero blocks. A forged index, missing support inventory, and same-length file tamper were all rejected. These checks verify historical evidence, not fresh executions. They do not fill the original FASTA image-attestation gap, cover every guard-only observation, or establish performance parity. The inventory includes selected Spectralnorm and callprof controls and is **not an archive**: it depends on machine-local files remaining at the recorded absolute paths. Do not treat a missing file as a pass or replace it based only on a similar filename.

Round 58 did not start a timing panel: sampled load 4.64 and peak non-benchmark process CPU 119.9% exceeded the existing quiet limits. There is still no qualified speed result at the published sizes.

### Spectralnorm timing-runner dry controls

The frozen runner's real round-59 `--preflight-only` invocation verified pinned input identity (including the SBCL post-FASL timing driver) and vetoed on the first sample: load 2.94, fastest other process 169.5% CPU. The manifest has **zero blocks** and no comparisons (`/private/tmp/spectralnorm-clbg5500.I2xroz/r59-preflight/manifest.json`, SHA-256 `b156c920da617904433df5f111915e8f16107989da8332ec94b1a214496ea942`). No benchmark child ran.

AI-authored synthetic checks of the frozen runner verified ten unique, balanced orders (each arm twice in each position and every directed neighboring pair twice), exact output/exit and registration/timer checks, hash drift, both guard boundaries, no warm-up contribution, and whole-panel withholding after a sampled mid-block guard failure or a bad output. The synthetic completed branch verified computation from wall rather than SBCL kernel time. These are structural tests, not measurements. `/private/tmp/spectralnorm-r59-panel-controls/check.py`, SHA-256 `7cefc2d07e6d06f11447cf5245f48158b9f05be5c4c136619a041a5f4d0a9c80`.

Use `python3 tools/bender-codegen/verify-spectralnorm-panel.py /path/to/manifest.json` as an independent **structural** check when a real panel completes. It validates the exact order and accepted blocks, sampled telemetry thresholds, positive finite walls/kernels, required output digests, and recalculates all six paired comparisons from the ten scored blocks. It rejected the actual veto and synthetic bad order, threshold failure, nonfinite values, altered statistic, and missing block. It does not authenticate execution or replace review of retained stdout/stderr and frozen artifact hashes. The sampled single-process guard is not proof against thermal changes or aggregate contention, and a veto is never a speed result. The runner and thresholds were left unchanged.

### Round 60 checkpoint and next valid run

The final auto-continuation round rechecked the exactness evidence and ran only the runner's quiet preflight. The first sample vetoed on background CPU **166.2%** (load 2.91). Zero benchmark arms ran. The updated machine-local inventory includes this veto, the round-59 veto, and the dry controls: **45 support files and seven retained veto manifests with zero blocks**. The earlier 40-file/five-veto report applies to the prior inventory.

Once the machine can be reserved for a full panel, use a fresh, nonexistent output directory for each invocation. Do not stop unrelated processes without permission or run heavy builds during the measurement. The first command checks provenance and quiet eligibility without launching benchmark arms:

```sh
root=/private/tmp/spectralnorm-clbg5500.I2xroz
python3 "$root/panel.py" /private/tmp/spectralnorm-next-preflight --preflight-only
```

If `manifest.json` has status `preflight only` (all four samples load ≤4 and highest non-benchmark CPU <80%), the next valid performance action is a full new invocation, which repeats preflight itself:

```sh
root=/private/tmp/spectralnorm-clbg5500.I2xroz
out=/private/tmp/spectralnorm-next-full
python3 "$root/panel.py" "$out"
python3 tools/bender-codegen/verify-spectralnorm-panel.py "$out/manifest.json"
```

The runner can return exit status zero on a veto; use the manifest and verifier, not the process exit status alone. Review raw stdout/stderr and recorded artifact hashes as well. Accept only ten complete scored blocks plus the excluded warm-up with the five frozen arms and all sampled guards satisfied; do not salvage partial blocks. Compare process wall to process wall; report SBCL kernel separately. A valid panel covers Spectralnorm only. The scratch two-site ordering candidate still requires its own guarded paired comparison before any promotion. Production callprof admission and edge/timing attribution remain unimplemented. Exact output, removed probes, and preflight are not evidence for speed parity. No objective completion, default change or publication.

### Resumed callprof 3b-2 review: no live hooks yet

The independent AI-authored source review at `ac3ab662e` found that tail completion checks `nv2_frame_total` independently of the attachment count (`native_activation_v2.h:119–121`). It can retire a residual identity even when no attachments remain (`native_frame_v2.inc:79–81,183–192`). A zero attachment count is also a relaxed process-wide hint, not a registration fence. An opt-in fixture compiled **without native executors** would exclude both v2 paths without changing defaults or ABI, but is not sufficient to admit a live recording window.

Before live recording, prove the owner and live caller/PC provenance; stop before callbacks, GC/finalizers, compilation, marshal/unmarshal, mutation/publication, and any unproved path. This must cover direct scoped collectors and abstract GC callbacks, not just the dispatch GC macro. Ordinary and tail install each need their own allocation/longjmp exclusions; the round-56 fixture covers ordinary installs only. Stage copied IDs and the original word PC before rebinding the caller, publish both counters only after successful installation and a fresh stop/ticket check, and do so before PGO or GC. The test-only sealed API verifies none of these runtime prerequisites. Any proposed wiring must independently satisfy `vm.c` no-growth against its immediate parent (4,692 lines at the reviewed HEAD) and its code-move and identity gates. No build, integration, or profiler activation was attempted by the reviewer.

### Round 61: frozen Fannkuch N=12 timing preparation

The actual Spectralnorm runner again withheld before timing (load 3.18, background CPU 183.0%, zero blocks). `/private/tmp/spectralnorm-clbg5500.I2xroz/r61-guarded/manifest.json`, SHA-256 `97e32f30e15d7972de9f07ebd0bf5e69ceda95d4886638c94e10d87b56758101`.

In parallel with an independent read-only provenance review, the AI-authored scratch Fannkuch adapter reused the pinned Spectralnorm guard/capture/order implementation. It pins 17 inputs (including the frozen exactness index, published oracle/page, shipped/best FASLs, SBCL executable and driver, and Bender artifacts), checks the frozen command and replacement environment, and separately requires the two native registrations. Both SBCL arms retain 2048 MiB heap and 8 MiB control stack; the adapter predeclares 2400 s per arm before timing, as in the N=12 correctness gate. This is not an estimate of total wall time. The default invocation only preflights; an explicit `--run-panel` and a reserved quiet window are needed for a full run. The Spectralnorm-specific report verifier does not audit a Fannkuch manifest.

`/private/tmp/fannkuch-clbg12.FlNkzo/panel.py`, SHA-256 `b29a575cd02da8250e0e3c2afb335bdd850eaaef4124efd86af5a53fdb10b214`. All five **retained** target outputs and diagnostics passed the adapter's checks. Dry tests exercised no-child preflight, whole-panel withholding after a synthetic guard failure, a completed synthetic ratio, rejection of a wrong native registration and nonfinite SBCL kernel, and the timeout binding (`panel-controls.log`, SHA-256 `aa2e2ed39ebd3ec0f12f30a9563f5790c5fc1aa0f2a95cf4cdff499eb44cba51`). The final real preflight vetoed at load 1.93 / background CPU 86.2%, with no benchmark children and no results (`r61-final-preflight/manifest.json`, SHA-256 `ab273ac311f1b00b3581a5b04d120238006c43dcea7bd647999e346d29ed80f5`). Scratch-only timing infrastructure; no source or optimization change, and no reopening of Fannkuch PC20.

### Round 62: frozen Fannkuch code-generation comparison

The actual Spectralnorm runner vetoed preflight at load 2.60 / background CPU 120.8%. No arms launched; the structural verifier rejected the zero-block manifest (`r62-guarded/manifest.json`, SHA-256 `0956d8ec8cb7861e4f2640e94e036f2b22cc52e83eeb9ed0079538fd251708ac`).

An AI-authored capture loaded each exactness-pinned Fannkuch FASL directly in SBCL 2.6.11 ARM64 without calling `game-main`. The two full disassembly outputs were **byte-identical**: `fannkuch-count-flips` 236 bytes, `fannkuch-core` 660 bytes, `game-main` 576 bytes (matched capture SHA-256 `f6d2f22c6ea7f54869d2a391ecca3fd8361a4a0a80411286b71deb17ed02d74b`). The FASLs themselves have different hashes. The best-arm source is a copy with an attribution comment; both retain `(speed 3) (safety 1) (debug 0)`, fixnum vector accesses, index traps, and overflow checks. The core inlines the flip helper; `game-main` has a call through the core's FDEFN. There is no observed shipped-vs-best machine-code distinction here, unlike Spectralnorm; this does not make separate timing arms redundant or prove equal timing.

On the Bender side, the frozen runtime's callgraph disassembly reported 8/27/60/41 words in `thunk`/`count-flips`/`fannkuch-core`/`main`. The two frozen native executor symbols `nx_1` and `nx_2` map to `count-flips` and `fannkuch-core`, and were absent from the plain image. The native continuations list is empty. The retained **N=7 only** work census confirms 739,198 and 362,769 native ops respectively; it cannot be presented as a dynamic N=12 result or a share of time. The separate linked generated executor C and the frozen image hashes are both recorded. `/private/tmp/fannkuch-clbg12.FlNkzo/r62-codegen/inventory.json`, SHA-256 `4a1a9ae0db3ef11b4539994f55519d0882005bc9f68638821d116178ba15369f`. Delegated Bender review timed out; the Bender inventory was verified directly, not independently signed off by that reviewer. No timing or reopening of Fannkuch PC20.

### Round 63: frozen N-body code-generation comparison

The Spectralnorm runner withheld on the first real preflight sample (load 3.74 / background CPU 103.3%; no benchmark arms). `/private/tmp/spectralnorm-clbg5500.I2xroz/r63-preflight/manifest.json`, SHA-256 `5701f0022447bd291dad6eef7d529c63867b3759696b56e9b1498863c63718a3`.

An AI-authored replay loaded the exact FASLs used in the **canonical 50M** N-body output gate into pinned SBCL 2.6.11 ARM64, without running `game-main`. Verified disassembly sizes (shipped / best): `nbody-make-vec` 200 / 144 bytes, `nbody-offset-momentum` 948 / 156, `nbody-advance` 2236 / 496, `nbody-energy` 1584 / 352, and `game-main` 1336 / 1276. The shipped advance listing contains generic checked vector access and generic arithmetic calls plus a call to `SQRT`. The best listing has specialized double loads/stores and inline `FSQRT`, `FDIV`, and separate multiply/add/subtract instructions; no fused multiply-add instruction was found in its advance listing. These are static code facts, not dynamic instruction counts or a speed ratio. A source-form control confirmed identical arithmetic/control forms in the other four definitions after stripping declarations; `make-vec` differs by the specialized `double-float` element type. The specialization and reduced safety are both material; the result does not isolate their costs.

The canonical Bender image (not the tvec alternative) has five native executors, `make-vec`, `offset-momentum`, `advance`, `energy`, `main`, and an empty continuation list. Their native symbols were absent from the plain image. The Bender callgraph dump has 97/16/34/89/52/71 words in `thunk` and the five functions above; the generated C and public images were hashed separately. The AI-authored inventory `/private/tmp/nbody-clbg50m.91eIwv/r63-codegen/inventory.json` SHA-256 is `47a687e8bb719b887afa01054fd8fa95036840d4301994a571454c3f45c379df`. Retained prior smaller tvec timings are not canonical 50M performance evidence. The independent AI-authored read-only review corroborated source arithmetic/update order and the narrower safety-0 contract. It distinguished the archived SBCL 2.6.10 static capture (484-byte best advance) from this 2.6.11 replay (496 bytes); the older listing is not the frozen timing image. Formatted output agreement is not a trajectory or exception-equivalence proof. No runtime, strict-FP, admission or default changes.

### Round 64: frozen Binary Trees code-generation comparison

Spectralnorm preflight withheld before any arm (load 4.20 / background CPU 92.2%; `/private/tmp/spectralnorm-clbg5500.I2xroz/r64-preflight/manifest.json`, SHA-256 `ee2c822d6028afed0012553d333a11275693cd6368636670a3617779bb58f598`). The 196-file exactness audit passed again; this was not a timing run.

The AI-authored replay disassembled both exact N=21 FASLs using SBCL 2.6.11 ARM64 without calling `game-main`. Shipped / best code sizes: `binary-trees-bottom-up-tree` **10,800 / 240 bytes**, `binary-trees-item-check` **8,608 / 220**, and `game-main` **52,932 / 1,176**. Shipped requests inlining of the recursive helpers; best instead declares their function input/output types and narrows `n` to fixnum. Both retain `(speed 3) (safety 1) (debug 0)` and the same explicit constructor, recursive traversal, and loop bodies. The best listing shows recursive `BL` branches in the constructor and six tree-helper FDEFN annotations in main; the shipped listing expands many copies of allocation slow-path annotations. These are static footprints, not allocation counts, I-cache measurements, or elapsed-time attribution.

The Bender source disassembly has 8/19/13/68 words in `thunk`/`bottom-up-tree`/`item-check`/`main`. The native image contains only `_nx_3` (`main`), corroborated by one registration at N=21; the plain image has no executor, and the native continuation list is empty. The retained work census is **N=10 only** and does not attribute N=21 time. Frozen inventory at `/private/tmp/binarytrees-clbg21.QlH20A/r64-codegen/inventory.json` (SHA-256 `5d64fb2b72e5199efd3c346c9ed9f0c82f984451ea95401fc4405553a3f0489b`). No candidate or runtime changes.

### Round 65: canonical FASTA output-to-image replay

Spectralnorm preflight withheld at load 3.94 / background CPU 92.3%; no timing arms started (`/private/tmp/spectralnorm-clbg5500.I2xroz/r65-preflight/manifest.json`, SHA-256 `273a20017a4d32d6cebaf63e54f3af3b0724509703fc78de6f44e7375dbf3364`).

A new AI-authored **exactness-only** replay reran all seven canonical FASTA arms at N=25M. Each process exited zero and generated 254,166,745 bytes with the frozen SHA-256 `3fcf4f78104c8a65ef210fe1d469f4e473456c791225f2f1f9114f4986aa09fa`. Every launch had matched pre/post artifact and source hashes; for SBCL this included the actual executable, loaded timing driver and FASL, and both arms used the same 2048 MiB heap and 8 MiB control stack. Native registered four executors. The temporary duplicate stdout files were removed after each successful verification; the original outputs, replay manifest and stderr are retained. The manifest records commands, replacement environments and input identities, not paired times. Matching pre/post hashes establish the named retained artifacts for this replay; they are not continuous file monitoring, full dynamic dependency attestation, or retroactive hashes of the older launches.

`/private/tmp/nbody-clbg50m.91eIwv/fasta25m/r65-attestation/`: `run/manifest.json` SHA-256 `1394da39407d46053882840f769018a5ac89133761502e3e51f4648092994d87`; `replay.py` SHA-256 `3ac2b0fc0d9d1efbc6ca43c5d00f34fe3932095c395c546fc06ddc91b6773fe3`. A separate receipt readback verified the seven rows and their actual retained input and stderr hashes. The original exactness index remains pinned and accurately describes its own FASTA limitation. Delegated review was unavailable; this is direct replay and verification, not independent subagent certification. No runtime changes or promotion.

### Round 66: replay-attested FASTA code-generation comparison

Quiet preflight withheld before all timing arms at load 2.77 / background CPU 87.4% (`/private/tmp/spectralnorm-clbg5500.I2xroz/r66-preflight/manifest.json`, SHA-256 `a9035c911bf32af2a858ada95e0a86c01f1186bd387326c82b1644a627dd9c48`).

The AI-authored SBCL 2.6.11 ARM64 replay disassembled six functions from the same FASLs whose hashes passed the round-65 attestation. Shipped / best sizes reported by the disassembler: `fasta-cumulative` 92 / 92, `fasta-random` 284 / 196, `fasta-select` 336 / 224, `fasta-write-repeat` 540 / 540, `fasta-write-random` 560 / 420, `game-main` 1208 / 1248 (split listing includes local `HEADER`). In the random-output loop the shipped listing has a `FLOOR` fallback, while the best listing has `UMULH` and `MSUB` for bounded integer remainder and no `FLOOR` reference. This is a compiler lowering of the integer modulus, not a new floating conversion or a dynamic count of calls avoided. The independent source review confirmed that the sole substantive source delta is bounding seed/next to 0–139967, as guaranteed from seed 42 by modulus 139968. Both SBCL arms retain the same safety policy and whole-output byte buffer; Bender uses precomputed repeat slabs and bounded buffer chunks, so exact output does not imply equivalent materialization or I/O costs.

The linked Bender native image lists `cumulative`, `select-char`, `emit-repeat`, and `emit-random`; the four symbols are absent from the plain image and the continuation list is empty. Bender's static word counts are recorded for all ten definitions in the AI-authored `r66-codegen/inventory.json` under the frozen FASTA root (SHA-256 `bb93112020c6a27482a1265a11860f967ae29aa4c29072457f2503052313f51d`). Registration, static code shape, and the attested output do not apportion target time. No runtime or benchmark source changes.

### Round 67: frozen Mandelbrot code-generation comparison

Spectralnorm guard withheld before timing (load 2.48 / background CPU 94.0%; `/private/tmp/spectralnorm-clbg5500.I2xroz/r67-preflight/manifest.json`, SHA-256 `1a45a4c76dd041b8622c03b3269e1865fd3515233aaa7349af92715bfa0fc2da`).

The AI-authored replay loaded the pinned canonical 16000 FASLs (SBCL 2.6.11 ARM64), without calling the benchmark. `mandel-iter` reports 104 / 100 bytes (shipped / best), and `game-main` 1984 / 1160. The standalone iter listings have eleven byte-identical floating arithmetic/compare instruction words in the same order. The full inspected listings contain no fused multiply-add/subtract opcodes; the `game-main` listings have the same static counts of the selected FP instructions. These observations do not establish a floating-point contract across other version/target/compiler combinations, or per-iteration wall time. The SBCL source change is optimization safety/debug policy and tighter dimension/index declarations, not a different recurrence.

Bender's canonical 16000 image lists one native executor, `mandel-iter`, absent from the plain image; continuations are empty. The frozen Bender disassembly counts 9/23/79 words for `thunk`/`mandel-iter`/`main`. These artifacts and the C/Rust-consensus PBM oracle (not an upstream file at width 16000) match retained identities. The **odd-width scratch candidate is not a canonical arm**. AI-authored `/private/tmp/mandelbrot-clbg16000.w5Ob7j/r67-codegen/inventory.json` SHA-256 `bbd6433ea49551dfa46fc64c4b68bfca83997578e4388735081e65d606da2ada`. No timing, promotion, or runtime changes.

### Round 68: frozen Revcomp code-generation comparison

Spectralnorm's actual preflight withheld before all arms (load 3.27 / background CPU 164.0%; `/private/tmp/spectralnorm-clbg5500.I2xroz/r68-preflight/manifest.json`, SHA-256 `b0cbdd1477c4463aad9de2392f0e07b6f0e5e1e769f4a060c7df394899baed33`).

The AI-authored frozen-FASL replay in SBCL 2.6.11 ARM64 did not call `game-main`. Shipped definitions: `rc-complement` 212 bytes, `rc-emit-reverse-complement` 452, `game-main` 540. Best: `rc-read-bytes` 424, `game-main` 1448. These are reported disassembly sizes (both mains have local-function segments), not comparable instruction counts for equivalent kernels. Shipped uses safety 3, character lines and complement dispatch (`READ-LINE` and `CHAR-UPCASE` visible); best uses safety 0, binary `READ-SEQUENCE` into an accumulated input, a byte table and a buffered `WRITE-SEQUENCE`, with byte load/store instructions visible. Bender reads all bytes, accumulates an output buffer and writes it at the end; it is not identical to either SBCL arm. Exact frozen stdin/stdout constrains results only, not general parsing behavior or allocation/I/O work.

The Bender dump has 10/35/30/69 bytecode words for `thunk`/`make-complement-table`/`emit-reverse-complement`/`main`. The latter three are present as native executors and absent from the plain image; no continuation registrations are listed. The N=1,000 work witness is not target attribution. The AI-authored inventory `/private/tmp/revcomp-clbg25m.aP20QV/r68-codegen/inventory.json` (SHA-256 `6becf20ad9d3ff03a566c8e71bb96a0f34240af032cc76beb91119be9e8539f0`) includes verified published-size input, local cross-port oracle and exact image hashes. No timing result or source change.

### Round 69: frozen K-nucleotide code-generation comparison

Spectralnorm withheld before all arms at load 2.89 / background CPU **80.2%** (strictly below 80% required). No threshold rounding or retry. `/private/tmp/spectralnorm-clbg5500.I2xroz/r69-preflight/manifest.json`, SHA-256 `670cd17eb8a1f81374f5021c66ffe4a19b6e4f28a53cccc1c2ad37194d4f4122`.

The AI-authored capture loaded both frozen SBCL 2.6.11 ARM64 FASLs under the matched 4096 MiB setting and did not call `game-main` or read workload stdin. It verified six shipped and eight best function listings against the exact image identities. `kn-extract-three` is 672 / 536 bytes and `kn-count-kmers` 476 / 336 (shipped / best). The count loop's generated code references `SUBSEQ` versus `SB-KERNEL:UB8-BASH-COPY` respectively; both use hash tables. This reflects different key representation/copy and safety contracts, not elimination of required lookup/update work or measured dynamic allocation. The earlier shipped-arm 2048 MiB failure occurred before output; it is not a speed result. The matched 4096 MiB correctness receipts for both arms still agree with the 259-byte oracle.

Bender's four linked executors are `count-kmers`, `count-specific`, `extract-three`, and `main`; none appear in the plain image and the continuation list is empty. The frozen Bender bytecode, native generated C, linked images, stdin and oracle hashes are indexed in `/private/tmp/knucleotide-clbg25m.C1obxK/r69-codegen/inventory.json`, SHA-256 `3bc8e4c6803cb6e91de84b8f2b99759e7c0e0bde577f321296cc4b115e9f7765`. Neither static code nor registration establishes target time or executor activation counts. No workload or runtime changes.

### Round 70: frozen Regex-redux code-generation comparison

The frozen Spectralnorm runner vetoed before any benchmark arm, at load 1.68 / background CPU 95.3%. Its zero-block manifest was rejected by the complete-panel verifier. `/private/tmp/spectralnorm-clbg5500.I2xroz/r70-guarded/manifest.json`, SHA-256 `825f35f1a2d3419bdaeccfef5ed73f05fffd780b339f720331a55b2cd5ff5194`.

The AI-authored frozen SBCL 2.6.11 ARM64 replay ran no benchmark entry point. It captured eight shipped and eleven best definitions. Shipped / best reported sizes include `rr-strip-headers-and-newlines` 532 / 276 bytes, `rr-eight-mer-match-p` 3468 / 5644, `rr-count-eight-mer` 280 / 176, and `rr-replace-magic` 728 / 492. Shipped works on character strings with safety 3; best uses binary byte vectors and safety 0, adding typed byte comparison and buffer helpers. Both are explicit matchers for this fixed workload. The larger best matcher and smaller count loop do not establish the relative cost of either.

Bender's frozen disassembly has 310/19/64 words in `thunk`/`count-patterns`/`main`. Only the latter two are present as native executors; the PEG implementation itself is not one of the generated executors. Plain AOT has none, the continuation list is empty, and the small native work witness is not the published-input workload. The exact target result applies to the retained 50,833,411-byte FASTA stream: overlapping PEG count and consuming regex/matcher count happened to agree on all nine patterns, not on arbitrary input. No algorithm equivalence is assumed. The code, compiled image, stdin, and 298-byte oracle hashes are recorded in `/private/tmp/regexredux-clbg5m.RwGpnP/r70-codegen/inventory.json` (SHA-256 `a088d080ed5264380461b97424ec9e7c429be21581fce54b3fa8ef33b6968074`). Together with the earlier frozen replays, all nine workloads now have SBCL function and Bender bytecode/native-image evidence. This does not establish time attribution or speed parity. No runtime or benchmark source changes.

### Round 71: runnable nine-workload static evidence audit

Spectralnorm preflight withheld before all arms (load 3.58 / background CPU 86.3%). `/private/tmp/spectralnorm-clbg5500.I2xroz/r71-preflight/manifest.json`, SHA-256 `9877589705c54093ad78ce4b2b5875061a9bf318b6d0de2b8c2ebd6b06df8642`.

`python3 tools/bender-codegen/verify-parity-codegen.py` now verifies the machine-local static evidence. The AI-authored verifier pins the exactness index and eight standalone inventories, verifies the actual three Bender programs and two FASLs per workload, and checks hashed SBCL listings, Bender word sequences, generated executor C and supporting files. Fannkuch's local inventory omitted the VM binary; it is pinned separately in the canonical index, not retroactively added to the old capture. The Spectralnorm branch verifies both frozen listings, 124 Bender instruction words, source and SBCL executable hashes, and the separately identified embedding launcher, executor C and registration list. The nine-workload audit passed; negative controls rejected a wrong first word index, a file-hash mismatch and a missing function listing. These files are retained locally, not a portable archive or a fresh compilation.

Independent AI-authored Spectralnorm review verified the actual five program arms (not five standalone executables), the `A` wrapper versus `Au`/`Atu`/`main` executors, and the absence of native continuations. The exact N=5500 `target-native-work.json` is an instrumented executor-op census, distinct from the static listings and N=100 witness, not CPU instruction counts or elapsed-time attribution. Guarded timing, production callprof and optimization profitability remain unverified. No runtime edits or publication.

### Round 72: candidate panel acceptance audit

Spectralnorm baseline preflight withheld at load 2.44 / background CPU 133.6%, no arms (`/private/tmp/spectralnorm-clbg5500.I2xroz/r72-preflight/manifest.json`, SHA-256 `4e602186764da8b5eb8880a4f9798dc91d8cdc80ec28172334f838a4706800a7`).

The AI-authored `python3 tools/bender-codegen/verify-spectralnorm-candidate.py /path/to/manifest.json` independently verifies a completed scratch candidate diagnostic: six ordered AB/BA pairs and excluded warm-up, sampled guard, subprocess receipts, actual stdout bytes and unique three-executor stderr marker for all 14 launches, frozen command and input hashes, and recomputed paired log-ratio point/interval. The output filenames are `{i}-{arm}-native.stdout` and `.stderr` because the pair runner passes `f'{i}-{arm}'` as the index before the shared runner appends `-native`; the two arms do not collide. The candidate command copies the historical native row, so its inherited `artifact_sha256` is not the candidate's digest. The separately pinned `inputs` field supplies and verifies that digest. The unchanged historical map was checked against the auditor's expected contract.

An entirely synthetic successful report passed; negative controls rejected an altered order, changed stdout, guard threshold failure, nonfinite wall, altered statistic, missing pair, and changed candidate command. Both real older candidate vetoes were rejected. Six-pair t intervals are exploratory and do not certify freedom from within-run drift or contention. No candidate timing ran this round. Neither the synthetic ratio nor any veto qualifies a promotion or SBCL parity result. The frozen runner, runtime behavior and defaults were left unchanged.

### Round 73: baseline audit now checks actual retained outputs

Spectralnorm's real preflight vetoed on load 15.00 and background CPU 99.1%; no arms launched. `/private/tmp/spectralnorm-clbg5500.I2xroz/r73-preflight/manifest.json`, SHA-256 `dbef75db715bc786111536a8944b5d1621f3c5e04f2bec491afa1d1be615ec17`.

The AI-authored `tools/bender-codegen/verify-spectralnorm-panel.py` now goes beyond the round-59 structural checks. On a complete report it binds commands and replacement environment to the hashed exactness receipt, rehashes all frozen inputs, reopens **55** stdout/stderr pairs (including warm-up), requires literal oracle bytes, and confirms three native registrations as one diagnostic line and each positive finite SBCL kernel value against stderr. The independent read-only runner review confirmed the `{block.index}-{arm}.stdout`/`.stderr` naming and the exact provenance map. A synthetic completed report verified all six wall comparisons without launching workloads. Tests rejected changed bytes, native registration, kernel receipt, environment, omitted provenance input, and the real veto report. The verifier cannot authenticate that a manifest came from actual execution, and sampled telemetry still does not certify total contention or thermal conditions. No timing result, runner change, or promotion.

### Round 74: separate canonical N-body timing adapter

Spectralnorm preflight withheld before launches (load 5.81 / background CPU 88.0%; `/private/tmp/spectralnorm-clbg5500.I2xroz/r74-preflight/manifest.json`, SHA-256 `e005a3bb2c98e9d43e03bd62f2d39ebd19624d194b3635a5e42193c1a3ce0132`).

The historical seven-arm N-body `timing.py` remains untouched. It mixes the two tvec bounds alternatives with the five canonical arms, hashes the installed SBCL executable at startup without matching a frozen digest, and rotates/reverses a circular arm order. The latter balances positions and relative order but exercises only 14 of 42 possible directed adjacent pairs. Those are scope/design distinctions, not defects in the retained exactness evidence or timing claims from the vetoed panel.

The AI-authored scratch `/private/tmp/nbody-clbg50m.91eIwv/canonical-panel.py` (SHA-256 `e5992c30d1635131ed23a37c98ff269ecc7464ef99937b7f2be1888b9781d566`) binds the 50M launch contracts to both pinned receipts and pins SBCL 2.6.11 explicitly. It excludes the two optional tvec arms and uses the frozen five-arm engine: ten scored blocks (each directed adjacency twice) plus excluded warm-up, unchanged guard, explicit `--run-panel`, and a predeclared 360 s cap per arm. Requires the exact two-line oracle, five native registrations and finite positive SBCL kernel receipts. Real canonical preflight also withheld (load 4.03 / background CPU 134.8%; `r74-canonical-preflight/manifest.json`, SHA-256 `712a21157623009d83dd2e986d1a43f54420029f2fe174596c1c4b53d7ccd601`). Dry controls passed default no-child behavior, synthetic completed and vetoed panels, and wrong registration rejection. Delegated review was unavailable, so this was verified directly. The Spectralnorm-specific verifier is not an N-body verifier. No target timing, runtime/FP changes, or promotion.

### Round 75: quiet-host handoff and SBCL launch-chain pins

Spectralnorm's single real guard vetoed at load 3.33 / background CPU 129.7%, before launching any arms. `/private/tmp/spectralnorm-clbg5500.I2xroz/r75-preflight/manifest.json`, SHA-256 `0ed41f7853c180a9d7980882f1702bc6dd94e9552841c6ba9d287f8a34ec3d3b`.

The historical `sbcl_exe` hash is for the Homebrew **shell wrapper**, not the Mach-O executed by it. The AI-authored `python3 tools/bender-codegen/verify-sbcl-launch-chain.py` now records the current wrapper target and hashes wrapper, `/bin/bash`, SBCL 2.6.11 executable, `sbcl.core`, and its Homebrew zstd dylib. It passed on the retained host and rejected wrong-target and same-length byte mutations. Keep this read-only check before and after a future local panel along with the frozen input/receipt verifier. Current hash receipt `/private/tmp/sbcl-r75-launch-chain.tf2bdY/chain.json`, SHA-256 `06141b8a53b786ca66809c551bf4cb0842afd4866930dfb96de46d4b0db640b6`. This does not retroactively attest old executions, pin Apple's dyld shared cache, or establish that a different machine has equivalent libraries.

Independent read-only relocation review found the three Bender program images are Darwin ARM64 Mach-O, with libSystem linkage and no `LC_RPATH`; the two AOT images record macOS min 26.0 / SDK 27.2. FASLs bind SBCL implementation, version and architecture. Copying images to another folder does not rewrite the command paths, `TMPDIR`, checkout source and driver, `BENCH_FASL`, embedded source metadata, or Homebrew runtime paths. Never silently rebind an old manifest. On the same machine, prefer the unchanged frozen locations and the existing audited command. On a different host, create a **new** baseline: identify the OS/architecture, CPU and compilers; materialize a detached `ac3ab662e20bdad6293a124cb4cca91ae44a8563` checkout with separately hashed source state; record the actual runtime/archive flags and `--aot` and `--aot --native --no-auto-pgo` launch recipes; compile both SBCL sources to new FASLs using the new pinned launch chain. For reconstructing the local source state, the frozen checkout diff is the five-file normalized-load patch (SHA-256 `a16ea7daefbe6e875f2d51ed72b03dc1c361c37626559c54ee6ee66dc8f427d6` at `/private/tmp/tvec-inline-qualify.c0pzFz/breadth-integrated.patch`); normalization is default off. Do not claim that matching revision or source alone reproduces binary bytes. Freeze all new source, tool, command and environment identities; re-run the five exact N=5500 arms (including three native registrations and SBCL kernel output with matched 2048/8 MiB settings); only then use the same ten-block guard/design on that one host. Do not pool pairs across hosts or compare their absolute walls as same-host parity. This is a handoff specification, not a tested migration or permission to launch elsewhere.

### Round 76: provenance-bound local timing entry point

The new AI-authored `tools/bender-codegen/run-frozen-spectralnorm.py` wraps the unchanged frozen runner. It creates a fresh private evidence directory, pins the runner and both auditors, saves and compares SBCL launch-chain receipts before/after, then requires complete manifest status and independent input/output/statistics verification for a full run. Default is **preflight only**; `--run-panel` explicitly enables timing. Use a new output path, with no concurrent campaign work:

```sh
# Check quiet eligibility without timing (use a new path each time).
python3 tools/bender-codegen/run-frozen-spectralnorm.py /private/tmp/spectralnorm-quiet-check
# In a reserved quiet window, with a different nonexistent path:
python3 tools/bender-codegen/run-frozen-spectralnorm.py /private/tmp/spectralnorm-quiet-panel --run-panel
```

Exit 0 means either an eligible no-timing preflight or an independently verified complete pilot, depending on mode; exit 2 means a recorded veto; exit 1 means failure/incomplete. Use `session.json`, not the underlying runner's exit alone. A real round-76 default invocation saved matching SBCL receipts but withheld at load 1.85 / background CPU 127.7%, with no arms. `/private/tmp/spectralnorm-r76-audited/session.json` SHA-256 `622234d552babd981c7c651fbe2f550603ff066f08c79c9fd5ece3e6283cdd8d`. Mocked controls passed for eligible preflight, complete accepted report, and veto, and refused an existing directory, unfinalized state, missing report, changed launch chain, nonzero runner exit and auditor failure. Independent read-only review corroborated the success-status requirement, new directory and pre/post identity checks. Receipts are not a continuous observation of execution, host contention, or OS dependency identity. No real timing or runtime changes.

### Round 77: local static evidence archive

The provenance-bound wrapper was invoked in full mode. Its real first preflight sample vetoed at load 3.02 / background CPU 106.0% (exit 2, no benchmark children, zero blocks). `/private/tmp/spectralnorm-r77-audited/panel/manifest.json` SHA-256 `c5526c1f9277e502446eb797ed10b5f476c3a0134085aadf316ca446f5c73ac6`. This is neither a completed pilot nor a partial timing result.

The AI-authored local, **untracked** `.local-evidence/sbcl-parity-static-r77.zip` preserves 27 byte-identical static listings (two SBCL listings and one Bender bytecode listing for each workload) plus an inventory with workload, artifact/oracle hashes and a reduced veto summary. The archive is 237,460 bytes, SHA-256 `9d5f67c7dcc770dc4dd80e5cf57cb729dff5c0eeb60cd21504ec1f46b375beda`. Reopened ZIP, checked every member against its pinned hash and size, checked CRC, and found no original `HOME`/`PATH`/`TMPDIR` environment or `/Users`/`/private/tmp`/Homebrew path strings in the archived texts. No executables/FASLs, raw process traces, full manifest environments, large input/output files or benchmark samples are in the archive. Independent read-only review supported those exclusions. This preserves static evidence if `/private/tmp` expires; it cannot drive a fresh run or attest native execution. A valid timing run still requires the frozen host-local artifacts and quiet window, or a separately rebuilt/requalified baseline on a new host. Do not stage or publish the archive as part of unrelated changes.

### Round 78: independent N-body and Fannkuch report audit

The provenance-bound Spectralnorm full invocation was vetoed before arms (load 8.12 / background CPU 94.8%); exit 2. `/private/tmp/spectralnorm-r78-audited/panel/manifest.json` SHA-256 `b2d9965f059ee9e58869b20c9971fb348ef8c8abab1f1c5d6e7ce280de76f75e`.

Use the AI-authored `python3 tools/bender-codegen/verify-canonical-pilot.py /path/to/manifest.json` for a completed report from the hash-pinned N-body canonical adapter or Fannkuch adapter. It verifies the predeclared 50M/360 s/five-executor or N=12/2400 s/two-executor contract respectively, rebuilds and rehashes the pinned launch/command map without running benchmarks, checks the complete guarded design, reopens 55 stdout/stderr pairs, and independently recalculates six wall comparisons. Both synthetic complete reports passed, and wrong native registration and both genuine historical preflight vetoes were rejected. Successful evidence audit is not authentication of actual execution or a performance qualification by itself. The retained Fannkuch adapter pins the wrapper and original FASLs; the separate launch-chain check should also be run before/after a real panel. No measurements, runner changes, or optimization promotion.

### Round 79: historical TTFX target and raw receipt audit

The provenance-bound full Spectralnorm request was vetoed on one-minute load **6.125** (other CPU 49.7%), before any arms. `/private/tmp/spectralnorm-r79-audited/panel/manifest.json` SHA-256 `dc2d9ba154286fe0acfb219a4f844071145821dc7f420770d66da38f5a092db8`.

The [authoritative TTFX roadmap](ttfx-driven-compiler-work.md) records **at least 1.10× the speed of both Rust and Node on each comparable benchmark**, i.e. for equal work a Bender/comparator elapsed ratio at most `1/1.10` (about 0.9091). No averaging away failing effects. The [stopped P1 decision](ttfx-p1-target-decision.md) is unchanged. Synthetic P1 kernel/wall results, GUI FPS, CLBG diagnostic tables and application bounded-dump wall each measure different things; none is an isolated time-to-first-frame receipt.

An AI-authored read-only audit pinned the historical `b08173f0a` five-effect refresh raw JSON (`/private/tmp/janet-bench.H6zCPP4e/ttfx-results.json`, SHA-256 `7a0344944b07f5351e752d6da3680ebfff0655b1fe9b84e42248e64ae34b74a4`), verified the logo input hash, checked all 245 unique effect/round/engine wall rows, and reconciled the 35 **pre-timing** parity rows in the log. The native-AOT/Rust geometric wall ratios by effect were **7.895–12.095**. These are historical full bounded CLI dumps with startup included, seven rotated rounds on a loaded host, **no Node arm**, and no per-timed-launch byte capture. Every Bender/Rust observed pair was slower in this historical receipt; ratios are not a qualified `ac3ab662e` timing or statement about startup in isolation. Audit `/private/tmp/ttfx-r79-audit.MYOb2u/historical-audit.json`, SHA-256 `ffed5b17c822e99cda6a610ecd7ace7f0b05964ad2db2e5e3bf5819145da40c0`. To qualify the current roadmap target, freeze unchanged application work and both matching comparators, prove output parity, choose the wall/first-frame boundary explicitly, and run a guarded current matrix. No TTFX benchmark launched, no P1 reopening, and no promotion.

### Round 80: campaign checkpoint (not complete)

The provenance-bound full Spectralnorm invocation vetoed on background CPU **122.4%** (load 3.51), with matching before/after SBCL launch-chain receipts and no arms. `/private/tmp/spectralnorm-r80-audited/panel/manifest.json`, SHA-256 `def235fd1ba3a541d8fcf7845d7c71f8a261f597e9f0788b7b92edbb578962a4`.

The AI-authored end-of-round audit rechecked 196 exactness files (63 canonical rows plus two optional N-body rows), 45 supporting files, and the nine frozen static code inventories. An explicit scan of the retained Spectralnorm baseline and candidate timing directories found **26 manifests, all preflight vetoes with zero blocks and no reported ratios**. Independent review corroborated the no-result disposition. The local, untracked `.local-evidence/spectralnorm-veto-census-r80.json` retains just the status, failing scalars, relative receipt identifiers and hashes; SHA-256 `dd29f5de8cdc1404cf2eeda5b7f70a4d1cb61b1328bf70f15509509f46cc6d26`. The seven vetoes in the earlier pinned support inventory are a subset of the broader campaign's evidence, not additional qualified results.

**Next valid measurement:** reserve a genuinely quiet window (or separately qualify a new host), then run `python3 tools/bender-codegen/run-frozen-spectralnorm.py /private/tmp/spectralnorm-next-audited --run-panel` with a fresh output directory. Require final `verified complete pilot`, all ten scored blocks, exact bytes and matching launch identities. A valid Spectralnorm pilot covers only one of nine workloads; it neither qualifies the scratch candidate nor fills the remaining timing matrix. Do not reuse a vetoed output directory or salvage partial blocks.

**Unfinished:** guarded published-size SBCL speed matrix; separate scratch-candidate profitability and integration authorization; production-safe callprof admission and time attribution; Rust/C parity and the unchanged 1.10× Rust/Node TTFX requirement. The automatic run is at its configured cap, not a success condition. No runtime/default/ABI changes or publication; earlier stopped tracks remain closed.
