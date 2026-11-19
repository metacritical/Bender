# Final opt-in AOT Benchmarks Game rebenchmark

AI-authored experiment under user direction. The “best” arm sets `BENDER_NATIVE_PC0_ENTRY=1`, `BENDER_NATIVE_REGION_PROOF=resident`, and `BENDER_NATIVE_POLL_VISIBLE=1` at emission time. Control disables those three. Main-region, deferred publication, and known-call are not enabled. All 18 AOT images link the same existing enabled runtime (SHA-256 `df9fab052c3cf08249a6c687f76a65e3e01b2b5a675dc305a499b5de589b830a`) and same compiler/flags; commands, generated C/binary/input/source hashes and scratch paths are in [manifest.json](manifest.json). Runtime was not rebuilt during this study. Builds stopped before timing.

[Protocol](protocol.md) was written before builds. Each arm passed checked-in small output and full performance-size paired output parity; each timed full fresh process rechecked its binary/source/input hashes and stdout SHA-256. Shared FASTA input is generated at N400000 as in `compare-tuples.py`. One warmup and **12** alternating balanced paired blocks per program, rather than 24 per user direction. Wall includes startup, I/O and output capture; fixed-seed paired-block bootstrap 95% intervals are conditional on this machine/session. No sample trimming or prior-study pooling. Raw output, order and exact argv are in [raw.jsonl](raw.jsonl); full statistics are in [analysis.json](analysis.json).

| Program / repository performance input | Control median ms | Best median ms | Best/control paired geometric wall ratio [95% CI] | PC0 / proof region / poll view |
|---|---:|---:|---:|---|
| fasta 700000 | 1744.51 | 1751.68 | 1.000 [0.992, 1.008] | no eligible loop emitted |
| binary-trees 16 | 2478.48 | 2458.95 | 0.990 [0.979, 0.999] | no eligible loop emitted |
| mandelbrot 1600 | 923.05 | 621.31 | **0.675 [0.671, 0.679]** | all three active |
| revcomp, FASTA400000 | 376.85 | 366.63 | 1.052 [0.996, 1.121] | no eligible loop emitted |
| k-nucleotide, FASTA400000 | 2704.97 | 2725.51 | 1.003 [0.986, 1.022] | no eligible loop emitted |
| regex-redux, FASTA400000 | 1116.76 | 1118.71 | 1.001 [0.989, 1.017] | no eligible loop emitted |
| nbody 5000000 | 12173.96 | 12285.11 | 1.007 [0.994, 1.021] | no eligible loop emitted |
| spectralnorm 2000 | 3448.85 | 3442.62 | 0.996 [0.989, 1.002] | no eligible loop emitted |
| fannkuch 10 | 3694.97 | 3682.33 | 1.002 [0.984, 1.023] | no eligible loop emitted |

Binary-trees' narrow 12-block interval excludes 1, but no selected feature was emitted there: do **not** attribute its difference to the three opt-ins. Separate compilations can alter binary layout and scheduling; multiple comparisons and session variability also apply. Revcomp's median ordering differs from its paired geometric ratio due to per-block variation; the latter is the stated estimator. This is not an across-suite weighted speedup claim.

## Activation evidence

All eight non-Mandelbrot best generated native sources contain **zero** PC0 clone, region hook, and poll-view accessor sites, so those three selected transformations cannot execute there. This is an emission-scope finding, not a claim that no other existing native executor ran. Mandelbrot best emits one PC0 clone and one certified-region hook, with two accessor sites (PC0 and generic resume). A separately compiled, untimed N1600 probe using the frozen generated source reported **2,560,000 PC0 entries, 306,388 resumes, 56,594,233 certified region visits, 2,866,388 successful poll-view accessor acquisitions, zero failed acquisitions**, and the correct PBM digest; see [activation.json](activation.json). Accessor success is per invocation, not a count of dynamic fast poll decisions. Instrumented probe was not timed. Full output parity cannot prove every input/mode equivalent.

## Same-session Mandelbrot cross-language check

The previously compiled C, Rust, SBCL inline executables/FASL were reused only after matching recorded hashes. These scalar-source, single-thread references have no explicit SIMD; compiler auto-vectorization was not ruled out. Runtime/driver/compilation differences remain. Twelve full-output-checked blocks with four arms, fresh process, no pooling:

| Arm | Median wall ms | Paired best/arm ratio [95% CI] |
|---|---:|---:|
| Best Bender AOT | 622.07 | 1.000 |
| C | 163.74 | 3.565 [3.155, 3.798] |
| Rust | 164.38 | 3.750 [3.676, 3.796] |
| SBCL inline | 203.82 | 3.020 [2.922, 3.095] |

**Schedule limitation:** the preregistered 12-block cyclic/reverse schedule for four arms did not complete an integer number of eight-block Latin/reverse cycles: arm-by-position counts vary from 2 to 4 instead of three. This is not fully position-balanced and may bias ratios under drift. The C series has one 338.9 ms outlier; it was retained, widening/distorting the paired ratio. No adaptive rerun was done. These factors limit precision of the cross-language comparisons; they do not affect the two-arm suite's balanced AB/BA orders.

No Scheme executable was found in the prior environment inventory, and none was timed. No production edits, commits or pushes by this measurement agent.
