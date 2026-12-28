# Chez Scheme warm microbenchmarks

This AI-authored port runs the eight JuliaLang/Microbenchmarks workloads on
one thread. The panel uses Chez's native compiler at optimization level 3
and records the selected executable's version. Install Chez (`chez` or
`chezscheme` on `PATH`), or set `CHEZ_BIN` to its path or command name.
The port requires Chez flvectors and a Unix `/dev/null`. It has been checked
with Chez 10.4.1 on macOS arm64.

```sh
make bench ARGS="--list --require-complete"
make test-chez-warm
```

`make test-chez-warm` runs the full-size untimed `--check` mode and a
Chez-only panel smoke run. The check emits `chez-check,<row>,ok` for each
passing row. The normal run validates one untimed warm-up and five measured
repetitions, reporting the minimum with `chez,<row>,<ms>`. It uses Chez's
monotonic clock and exits nonzero if a check fails. The smoke run verifies
the panel protocol; it provides no qualified timings.

| Row | Work and check |
|---|---|
| `recursion_fibonacci` | Two recursive calls per non-base case; `fib(20) = 6765`. |
| `parse_integers` | Generate, format and parse 1,000 random unsigned 32-bit values in hexadecimal; check each round trip in the loop. |
| `userfunc_mandelbrot` | Accumulate escape counts on a 21×26 grid with an 80-update cap; total `14791`. |
| `recursion_quicksort` | Generate and sort 5,000 flonums using a lower-center pivot; verify every value against a library sort of the replayed input. |
| `iteration_pi_sum` | Evaluate 500 sums of 10,000 terms and store all 500 results; each must match `1.644834071848065` within `1e-12`. |
| `matrix_statistics` | 1,000 sets of four 5×5 normal blocks; check the two sample standard deviation/mean ratios and a fixed fixture for the `P`/`Q` Gram traces. |
| `matrix_multiply` | Generate two 1,000×1,000 Float64 operands, transpose the right operand and calculate the product with row dot products; check every row with `(AB)x = A(Bx)` and verify an exact small rectangular fixture. |
| `print_to_file` | Open, write and close `/dev/null` for 100,000 lines from `1 2` to `100000 100001`; verify the same formatter's complete text separately. |

The matrix kernels are scalar Scheme and do not call BLAS. Chez's seeded
uniform stream and polar Box–Muller normal generator produce different
operands from other peers. Mandelbrot reduces rather than materializing
the counts. Result checks, apart from the parse round trips, run outside
the measured intervals.
