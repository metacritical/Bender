# Comparability notes

AI-generated notes for the checked-in benchmark panel, source commit recorded in `source-commit.txt`.

- The panel's external single-thread settings cap Julia, BLAS, OpenMP and other configured runtimes, but do not cap Bender's built-in linalg worker pool. The checkout's Bender matrix-statistics and matrix-multiply rows call `linalg/map-eval` and `linalg/matmul` without `:threads 1` and do not use the BLAS adapter. Compare those timings as the ports actually ran, **not** as matched single-thread scores. Any aggregate including them inherits this caveat.
- The current Bender port emits `matrix_statistics_loops` as a ninth, Bender-only diagnostic. It is not an upstream JuliaLang row and is not included in the cross-language table.
- The eight-row suite reports warm in-process timings; the extended suite reports whole-process wall time, including startup and, where applicable, JIT compilation. Do not combine the two into one score.
