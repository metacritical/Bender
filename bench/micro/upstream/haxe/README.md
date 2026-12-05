# Haxe (HashLink HL/C) port

**AI-authored translation** of the official JuliaLang C port (`../c/perf.c`). It is **not** an
official JuliaLang benchmark port. It was added so that Bender's AOT-to-C compiler can be compared
with HashLink's C target (HL/C): the same programs, the same clang and the same flags. HL/C is the
toolchain Dead Cells shipped with.

- **Build:** `./build.sh [outdir]`. This runs `haxe` (HL/C), then `clang -std=c11 -O2
  -fno-fast-math -ffp-contract=off`, the same optimisation flags as Bender's AOT images, linked
  against `libhl`.
- **Run:** `<outdir>/haxe-perf` prints `haxe,<row>,<ms>`. It exits non-zero with `CHECK FAILED` if
  any check fails. `HAXE_MICRO_PRINT_FILE` overrides the print target (default `/dev/null`).

## Deviations from the C port

- **RNG.** dSFMT and randmtzig are replaced by xorshift128 with Marsaglia polar normals. Values that
  depend on the RNG differ from C.
- **fib.** Haxe has no `volatile`, so the fib argument is made data-dependent (always 20) to stop
  constant folding. `pi_sum` stores its result into a static field.
- **Matrix rows.** `matrix_multiply` and `matrix_statistics` are scalar loops over
  `haxe.ds.Vector<Float>`; there is no BLAS.
- **Timing.** `haxe.Timer.stamp()` measures wall-clock time.
