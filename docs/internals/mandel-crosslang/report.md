# Matched Mandelbrot cross-language check

AI-authored C and Rust translations and measurement under user direction. Same full PBM N=1600 grid, arithmetic grouping and escape order as the pinned SBCL inline and experimental resident Bender AOT. Each independently matched the full N200 and N1600 PBM byte digests (N200 checked-in oracle; N1600 previously validated). N must be a positive multiple of eight for the C/Rust study programs. Single-thread source, scalar expressions, no explicit SIMD, no fast-math; compilers may automatically vectorize or otherwise optimize, so this is **not** a verified no-vector-instructions comparison. C/Rust drivers use native integer indices and buffers; runtime and output scaffolding differ from Bender/SBCL. They are not equalized microkernels.

C compiled with Apple clang 21.0.0: `clang -O3 -fno-fast-math -ffp-contract=off mandelbrot.c -o mandelbrot-c`. Rust compiled with Homebrew rustc 1.99.1: `/opt/homebrew/bin/rustc -C opt-level=3 mandelbrot.rs -o mandelbrot-rust`; Rust default strict floating semantics, no fast-math flags. Exact sources and binaries are alongside this report. Pinned SBCL inline FASL and resident AOT are from the preceding comparison, with byte hashes and commands in [arms.json](arms.json). No Chez, Racket, Guile, or other Scheme executable was found on PATH or checked common Homebrew/application locations; none was installed or timed. SBCL is Common Lisp, not Scheme.

One warmup per arm; eight sequential four-arm cyclic/reversed balanced blocks. Every timed process was output-hash checked. Fresh-process monotonic parent wall time includes startup, stdout capture and output work; no counter data. Full raw records and order in [raw.jsonl](raw.jsonl), runner [measure.py](measure.py). No samples pooled with earlier studies.

| Arm | Median wall time | Paired geometric Bender/arm ratio |
|---|---:|---:|
| C | 166.67 ms | 4.048 |
| Rust | 165.07 ms | 4.057 |
| SBCL inline | 204.42 ms | 3.231 |
| Bender resident AOT | 673.36 ms | 1.000 |

Eight blocks are a short confirmation, not a general ranking or a narrow uncertainty estimate. Benchmarks exercise one machine, algorithm, input and implementation per language. The Bender resident is an experimental guarded opt-in retaining polls and generic resume; SBCL is the checked inline translation. Relative performance includes all runtime, compilation, layout and driver differences.
