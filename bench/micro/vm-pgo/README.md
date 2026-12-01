# Does Clang PGO speed up the VM across Julia's eight microbenchmarks?

AI-authored experiment under user direction. On this Apple M2 Pro, a single
suite-trained VM reduced whole-suite process time **4.7%**, but the
equal-weight geometric mean of the eight kernel time ratios improved only
**0.7%**. The full run is dominated by matrix statistics. Matrix multiply and
pi sum both slowed down. This is a workload-specific result, not a case for
changing the default VM build.

| Vendored workload | Julia ms | Standard VM ms | PGO VM ms | Paired change in VM time (exploratory 95% interval) |
|---|---:|---:|---:|---:|
| Recursive Fibonacci | 0.0242 | 0.503 | 0.490 | −2.4% [−4.0, −0.9] |
| Parse integers | 0.0418 | 0.181 | 0.178 | −2.1% [−4.0, −0.3] |
| Mandelbrot | 0.0403 | 0.495 | 0.508 | +2.7% [+1.3, +4.2] |
| Recursive quicksort | 0.253 | 2.065 | 2.044 | −0.6% [−1.4, +0.2] |
| Pi sum | 4.319 | 74.132 | 75.629 | +2.0% [+1.1, +2.9] |
| Matrix statistics | 3.135 | 833.044 | 778.145 | −6.6% [−7.1, −6.2] |
| Matrix multiply | 39.892 | 96.797 | 103.538 | +7.0% [+6.3, +7.8] |
| Print to file | 5.769 | 21.520 | 20.550 | −4.6% [−5.1, −4.0] |

**Whole-process medians**, including startup, validation in the vendored
program, warm-ups and timing repetitions: Julia 2.267 s, standard VM 6.234 s,
PGO VM 5.949 s. The PGO VM finished before the standard VM in 12/12 blocks.

**What was trained:** Clang 21 compiled the same Bender shell and runtime at
`-O2`. A separate instrumented executable ran one warm-up and one invocation
of each of the eight programs at its published microbenchmark size, with RNG
seed 1777 instead of 1776. Clang used the merged profile to rebuild the VM.
All scored Bender launches interpreted the original, unchanged `.ben` file
with normal scheduling. This is PGO of the interpreter executable, not
Bender's native-AOT `--pgo` or a JIT. The earlier pi-only training experiment
is not a prediction for this suite-trained binary.

**What was measured:** Julia 1.13.4 and both VMs ran sequentially for 12
blocks (each three-arm order twice). Each time column is the median of the
vendored program's reported minimum of five warm times. The change column
uses the geometric mean of within-block PGO/standard ratios and a log-*t*
interval with 11 degrees of freedom; intervals are not adjusted for eight
comparisons. Load ranged from 2.12 to 8.14 on the interactive host.

The two VMs returned identical round-trip numeric values for all eight
programs in a separate untimed run and wrote all 1,177,795 expected print
bytes. This checks the values exposed by these ports (for example a selected
matrix element), not every matrix element. Julia retained its own assertions.
Random inputs, matrix implementations and output collection differ across
languages; Julia times describe the vendored port, not a pure backend effect.
The [four-language inventory](../pi-sum/README.md#four-runtime-suite-inventory)
also includes SBCL and Node.

[Raw timings, output checks, build commands and hashes](results-2026-12-01.json).
Reproduce on macOS with Xcode and Julia, after `make NATIVE_EXECUTORS=1`:
`python3 -I bench/micro/vm-pgo/run.py "$RUN"` with a fresh output directory.
