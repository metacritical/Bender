# Zig port

**AI-authored translation** of the official JuliaLang C port (`../c/perf.c`). It is **not** an
official JuliaLang benchmark port.

- **Algorithms:** the same algorithms, sizes, min-of-5 timing and output format (`zig,<row>,<ms>`)
  as the C port.
- **RNG:** Zig's Xoshiro256 and `floatNorm` replace dSFMT and randmtzig.
- **System calls:** libc externs are used for the clock and I/O.

**Build:** `./build.sh [outdir]` runs `zig build-exe -OReleaseFast -lc`, linked against OpenBLAS
for `matrix_multiply`. Zig's default floating-point mode is strict, comparable to `clang -O2`.
