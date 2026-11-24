# Nine-program Bender/SBCL baseline

AI-authored measurement and audit under user direction. This is a fresh-process,
full-program comparison, not a claim that every implementation has identical
machine representation.

## Protocol

- Source tree: current working tree based on `f42bc2a2` plus the outstanding
  Track N3 containment/division changes and six AI-authored SBCL ports.
- Host/runtime: Darwin arm64, SBCL 2.6.10, Apple Clang toolchain.
- Five retained paired observations per arm after one warmup; arm order reverses
  each block.
- Every invocation exited zero and matched its performance-size stdout oracle.
- The offline audit reproduced 162 warmup/retained records and all 18 paired
  bootstrap summaries.
- Original evidence root:
  `build/benchmarksgame-nine-resume-sCtPBOvu/` (local generated evidence;
  hashes and trial JSON were inside its manifest). That ignored local directory is
  no longer present in this workspace, so the numeric table below is a retained
  historical report and cannot currently be independently re-audited from its
  stated evidence root. Do not treat this document alone as frozen provenance.

`comparison_over_control` below is Bender default native-AOT elapsed time divided
by SBCL elapsed time. Intervals are the fixed-seed 2.5%/97.5% percentile
bootstrap endpoints used by the harness.

| Program | SBCL median | Bender median | Bender / SBCL | Bootstrap interval |
| --- | ---: | ---: | ---: | ---: |
| binary-trees | 129.60 ms | 2425.07 ms | **17.433x** | 15.414–18.639 |
| fannkuch-redux | 242.55 ms | 3598.26 ms | **14.912x** | 14.606–15.225 |
| fasta | 184.78 ms | 1737.24 ms | **9.345x** | 9.105–9.578 |
| mandelbrot | 242.66 ms | 936.31 ms | **3.851x** | 3.720–3.987 |
| spectral-norm | 1004.66 ms | 3370.30 ms | **3.358x** | 3.346–3.371 |
| k-nucleotide | 1052.82 ms | 2488.49 ms | **2.392x** | 2.317–2.481 |
| reverse-complement | 294.70 ms | 397.70 ms | **1.319x** | 1.253–1.365 |
| n-body | 9052.18 ms | 11816.32 ms | **1.302x** | 1.284–1.315 |
| regex-redux | 1814.96 ms | 1103.53 ms | **0.611x** | 0.606–0.619 |

The default/off AOT ratios all straddled or were very near 1.0; these programs
emitted no tuple specialization, so this study is a baseline rather than a
claim for the tuple optimization.

## Interpretation and priorities

1. **Binary-trees and fannkuch are the largest gaps.** They need allocation,
   representation, and mutation/loop profiles before choosing a compiler change.
2. **Fasta is the largest simple scalar/I/O gap.** The SBCL port preallocates a
   byte vector while Bender uses a bounded streaming buffer, so separate compute
   from output/allocation before attributing the full 9.3x ratio to the VM.
3. **Mandelbrot and spectral-norm remain resident numeric-loop targets.** Existing
   evidence points to polls, state publication, call boundaries, and unboxed
   residency rather than a replacement backend.
4. **N-body is close enough for the historical Track U typed-body work to be the
   first recovered candidate.** Historical commit `bac32bf4` reported typed
   n-body at 0.885x SBCL, but it lives on a large divergent compiler line and
   must be forward-ported/revalidated rather than cherry-picked blindly.
5. **Regex-redux is not a regex-engine comparison.** Bender uses PEGs and the
   SBCL port uses an AI-authored fixed ANSI Common Lisp matcher. The row is valid
   full-program/output evidence only.

No optimization should be promoted from this table alone. For each selected
program, first capture native residency, VM exits, allocations, instruction
counts, and a separately sampled profile; then test one reusable mechanism with
exact output and independent-workload gates.
