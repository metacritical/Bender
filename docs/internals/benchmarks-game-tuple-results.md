# Benchmarks Game rerun after enabling verified tuple paths by default

AI-authored code, tests, SBCL ports, and benchmark work under the user's direction. Implementation `5f56e781`, based on `1c4f0a6f`. **Native AOT now enables the two existing verified immutable tuple shapes by default. None of the nine current Benchmarks Game programs contains either exact shape.** The measured improvements in the [tuple fold](native-tuple-read-results.md) and [dot-product](native-tuple-dot-results.md) witnesses do not carry over to these nine programs.

Set `BENDER_NATIVE_TUPLE_READ=0` and/or `BENDER_NATIVE_TUPLE_DOT=0` in the **AOT build environment** to disable generation. The corresponding C macros still support compile-time removal. This does not enable the experimental private ABI or modify the bytecode interpreter, other math lowerings, or any workload source.

## Full-program measurements

Apple M2 Pro, macOS 26.6.2, Apple Clang 21, SBCL 2.6.10. Bender both arms: standard unprofiled hybrid native AOT from a clean runtime archive; all nine use the exact checked-in programs and README sizes. Ratios are paired geometric means, not the quotient of the displayed medians. Timings are full-process wall time, including startup, I/O and teardown, not compilation. Five retained paired blocks per workload; no dropped trials or repeats.

| Program / input | Bender tuple-off median | Bender default median | Paired default/off | SBCL median | Paired Bender/SBCL [95% interval] |
|---|---:|---:|---:|---:|---:|
| FASTA 700,000 | 1.790 s | 1.777 s | 0.980× | — | — |
| Binary trees depth 16 | 2.574 s | 2.533 s | 1.009× | — | — |
| Mandelbrot 1,600 | 0.980 s | 0.977 s | 0.987× | 0.237 s | **4.11×** [4.08, 4.13] |
| Reverse complement, FASTA 400,000 | 0.390 s | 0.391 s | 1.010× | — | — |
| K-nucleotide, FASTA 400,000 | 2.789 s | 2.788 s | 1.005× | — | — |
| Regex redux, FASTA 400,000 | 1.151 s | 1.153 s | 1.001× | — | — |
| N-body 5,000,000 | 12.423 s | 12.499 s | 0.999× | 9.306 s | **1.31×** [1.26, 1.35] |
| Spectral norm 2,000 | 3.586 s | 3.637 s | 1.026× | 1.044 s | **3.48×** [3.41, 3.55] |
| Fannkuch 10 | 3.761 s | 3.866 s | 1.032× | — | — |

### What the comparison establishes

- **Tuple coverage: 0 of 9.** Each off/default pair emitted byte-identical native C. In total, these produced 25 ordinary executor descriptors and one scalar wrapper (spectral norm). Separately collected small-input work profiles matched deterministic counters for every pair; eight recorded ordinary native entries, and binary trees recorded zero. The small Bender ratios, even where a five-pair interval narrowly excludes 1, are not attributable to a tuple specialization that was never emitted. The independently built files differ in serialized image metadata/link layout, so this is not a byte-identical-executable experiment.
- **Fresh SBCL gaps for three full programs only.** The three AI-authored single-threaded translations preserve algorithms, inputs and exact stdout bytes at both sizes; Mandelbrot matches the full binary PBM. The compared programs still use different compiler choices and runtime work. SBCL Mandelbrot explicitly allows inlining and writes a typed byte vector; n-body and spectral norm use general vectors containing double-floats. SBCL does not share Bender's polling/boxing/call semantics. These are not upstream leaderboard submissions or a boundary-matched inner-loop comparison; six programs have no SBCL arm in this run. No measured claim about the SBCL gap for the new tuple kernels.
- **Correctness:** repository source/plain image gate **19/19**; all 18 hybrid builds pass reference and performance-size parity. All three SBCL arms match, and all **126** timed/warmup invocations returned zero and matched the respective output oracle. Offline audit reproduced all 12 paired summaries. Defaults-unset matches explicit on for each tuple witness; explicit 0 emits generic-only C. Both seven-configuration tuple matrices, full native suite (**33,566/33,566**, zero skips), and golden control (**492** unchanged cases) pass. Diagnostics from setup-only retries are retained and are not benchmark observations.

[Protocol](benchmarks-game-tuple-protocol.md) · [Raw timings, digests, generated C and verification](benchmarks-game-tuple-evidence/). Large stdout payloads are retained once locally per observation in the scratch run, with sizes and hashes in every committed trial record; the committed archive stores small stdout and raw stderr. The offline auditor can use full outputs when present and recomputes all summaries against the compact archive too. Historical studies were not rerun or revised.
