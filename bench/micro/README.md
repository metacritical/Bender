# Desktop JIT and Bender microbenchmarks

This AI-authored port follows the user's direction to publish the desktop
JIT and its benchmark evidence separately from other development. It starts
at `a55ec4f55` and ports selected changes from `ac3ab662e..890c88608`, not
that history. Principal sources: scalar strips and count-poll replay
(`4cf33e169`, `8d165632a`, `a7dc56425`), empty-timer fast path (`ce3cfd6ca`),
opcode re-entry validation (`81123a4f5`), opt-in root-turn reuse (`2447439f1`),
short hex reader (`893efaf20`), shared emitter (`4c9b64136`), and the desktop
JIT and replay gates (`46a0b7b78` through `890c88608`). The scalar planner
keeps the original-word and control-flow proofs without porting typed-vector
residency, nursery GC, or native-v2 changes.

- [Desktop JIT command and limits](../../tools/desktop-jit/README.md)
- [One-million-fiber trampoline wave and same-host JIT-era rerun](trampoline-wave-screen/README.md)
- [Focused emitted-C and replay checks](desktop-jit/README.md)
- [Eight-workload untimed parity check](jit-offline/README.md)
- [AOT](aot/README.md), [VM PGO](vm-pgo/README.md), and
  [pi-sum scheduler experiments](pi-sum/README.md)
- [Matrix statistics and BLAS preparation](matrix-index/suite-results.md)

[`upstream/`](upstream/README.md) is a snapshot of
[JuliaLang/Microbenchmarks](https://github.com/JuliaLang/Microbenchmarks)
with its [MIT license](upstream/LICENSE.md) and AI-authored ports, including
Bender, SBCL and [Chez Scheme](upstream/chez/README.md).
The upstream benchmark sources retain their original attribution.
This tree is separate from the Benchmarks Game.

## Latest eight-workload results

The AI-authored refresh at `6e798421f` ran 14 configurations in each of five
serial, rotated blocks on an Apple Silicon Mac. Bender's compiler and
executor-enabled runtime had been built from scratch in a clean worktree.
Plain and native AOT used the unchanged vendored Bender source, default JIT
policy, and no PGO. These are **in-process milliseconds**, not startup or
build time. Each cell is the median of five port-reported times; the ports
keep their own inner timing and warm-up rules.

| Runtime | Fibonacci | Parse integers | Mandelbrot | Quicksort | Pi sum | Matrix statistics | Matrix multiply | Print to file |
|:---|---:|---:|---:|---:|---:|---:|---:|---:|
| Bender source | 0.538 | 0.094 | 0.508 | 2.068 | 73.839 | 835.091 | 90.739 | 12.074 |
| Bender plain AOT | 0.532 | 0.097 | 0.505 | 2.036 | 73.762 | 833.470 | 90.961 | 11.936 |
| Bender native AOT | 0.556 | 0.090 | 0.195 | 1.576 | 123.411 | 460.120 | 173.046 | 12.157 |
| Julia 1.13.4 | 0.025 | 0.043 | 0.040 | 0.258 | 4.473 | 3.189 | 40.858 | 5.863 |
| C | 0.019 | 0.060 | 0.040 | 0.249 | 4.650 | 2.224 | 43.317 | 8.228 |
| Go | 0.022 | 0.050 | 0.042 | 0.268 | 4.458 | 4.252 | 46.197 | 7.348 |
| JavaScript (Node) | 0.045 | 0.216 | 0.118 | 0.394 | 4.579 | 32.114 | 1,103.139 | 4.145 |
| LuaJIT | 0.042 | 0.060 | 0.074 | 0.344 | 4.466 | 4.585 | 45.896 | 5.067 |
| Numba | 0.027 | 0.410 | 0.038 | 0.294 | 4.411 | 18.338 | 12.293 | 18.307 |
| Python/NumPy | 0.550 | 0.436 | 1.746 | 7.930 | 160.445 | 18.357 | 11.956 | 18.475 |
| Rust | 0.019 | 0.031 | 0.039 | 0.254 | 4.623 | 2.669 | 43.347 | 2.758 |
| SBCL | 0.039 | 0.086 | 0.048 | 0.323 | 4.443 | 138.295 | 6,277.239 | 6.305 |
| Scala | 0.020 | 0.206 | 0.069 | 0.388 | 4.513 | 23.337 | 165.430 | 9.425 |
| Swift | 0.000024 † | 0.065 | 0.038 | 0.275 | 4.534 | 3.740 | 48.410 | 11.174 |

† The Swift Fibonacci time is consistent with optimized-away work. It is
shown as reported, not ranked as a full Fibonacci execution.

The Bender check matched all eight returned values and the exact print
bytes across its three modes. Native AOT registered 18 frame executors; an
unscored audit counted 65,519,629 AOT native entries across its suite run,
and a separate audit counted zero live JIT compilations and entries.
Matrix multiplication compares library bindings, RNGs and allocation as
well as languages: Bender uses Accelerate, Julia uses single-threaded
OpenBLAS, and the SBCL and Node ports use explicit loops. The host had
roughly 12.5–12.7 GiB of swap in use during the panel. Do not interpret small
differences as stable rankings or treat these numbers as a full-demand
parity result. [Primary timing receipt](refresh-6e798421.json)

### Scalar strips are now the default

The table above is the pre-change panel. `--aot --native` now enables the
verified scalar loop strip unless `BENDER_NATIVE_SCALAR_STRIPS=0`. On the
unmodified port, pi sum falls from **119.857 to 8.039 ms** and the suite total
from **766.98 to 656.07 ms (−14.5%)**, with all eight returned values and the
exact 1,177,795-byte print file unchanged. The disabled arm is also unchanged
from the pre-change image. This is a three-launch probe, not the five-block
panel. [Probe receipt](scalar-strip-default.json)

### Native telemetry is off by default

The per-operation work counters are now opt-in: `--aot --native` builds
without them unless `--native-telemetry` is given. `--pgo` and `--pgo-auto`
force them on because they collect evidence, and `--work-profile` refuses an
image built without them. Same runtime, three launches per arm:

| Row | Default (off) | `--native-telemetry` | Ratio |
|---|---:|---:|---:|
| Matrix multiply | 124.227 | 172.038 | 0.722 |
| Print to file | 11.315 | 12.466 | 0.908 |
| Quicksort | 1.430 | 1.566 | 0.913 |
| Matrix statistics | 427.621 | 459.908 | 0.930 |
| Mandelbrot | 0.186 | 0.192 | 0.969 |
| Fibonacci | 0.533 | 0.542 | 0.983 |
| Pi sum | 7.892 | 8.013 | 0.985 |
| Parse | 0.090 | 0.091 | 0.989 |
| **Total** | **573.29** | **654.82** | **0.876** |

[Probe receipt](native-telemetry-default.json)

### Java and Fortran follow-up

Java's jblas port could not load its native DGEMM implementation on this
host, so the follow-up used the vendored pure-Java EJML variant. Default
Fortran reported zero for pi sum; compiling the modules and driver as
separate translation units restored a measurable pi workload without
changing the source operations. These are five new serial blocks, with
Bender native AOT and Julia rerun as references.

| Runtime | Fibonacci | Parse integers | Mandelbrot | Quicksort | Pi sum | Matrix statistics | Matrix multiply | Print to file |
|:---|---:|---:|---:|---:|---:|---:|---:|---:|
| Bender native AOT | 0.571 | 0.090 | 0.194 | 1.570 | 123.820 | 462.003 | 175.765 | 12.534 |
| Julia | 0.025 | 0.045 | 0.040 | 0.257 | 4.436 | 3.235 | 42.189 | 5.776 |
| Fortran (separate compilation) | 0.005 | 0.041 | 0.036 | 0.302 | 4.461 | 3.590 | 43.136 | 58.756 |
| Java/EJML | 0.048 | 0.208 | 0.061 | 0.513 | 4.525 | 12.938 | 352.371 | 12.239 |

C#, R, Octave, MATLAB, and Mathematica were not run; their runtime tools
were unavailable. [Follow-up timing receipt](refresh-followup-6e798421.json)

### Tuned AOT experiment

The earlier cumulative AOT recipe was rerun on the same fresh Bender build,
with live JIT off. This is **not** the ordinary native image above: it uses
benchmark-specific preparation, linked numeric modules and opt-in native
lowering. Ten position-balanced blocks compared nine Bender arms and Julia.
All Bender arms passed exact return and print checks; separate witnesses
checked the DGEMM inputs, zero initialization, full product, and Mandelbrot
poll/resume behavior. The Julia port passed its own checks; cross-language
output demand and BLAS are not matched.

| Workload | Panel baseline (ms) | Tuned Bender (ms) | Julia (ms) | Tuned / Julia |
|:---|---:|---:|---:|---:|
| Fibonacci | 0.549 | 0.206 | 0.02485 | 8.29× |
| Parse integers | 0.0935 | 0.093 | 0.04342 | 2.14× |
| Mandelbrot | 0.1885 | 0.114 | 0.04031 | 2.83× |
| Quicksort | 2.274 | 1.584 | 0.25419 | 6.23× |
| Pi sum | 8.2215 | 8.3475 | 4.41365 | 1.89× |
| Matrix statistics | 478.812 | 41.9525 | 3.26054 | 12.87× |
| Matrix multiply | 99.1915 | 14.134 | 41.24327 | 0.34× |
| Print to file | 5.846 | 5.9035 | 5.74740 | 1.03× |

The panel baseline already uses the panel's scalar-strip and direct-print
settings. The final array-region arm lowered quicksort from **2.247 to
1.584 ms** versus its immediate control, winning all ten pairs. Matrix
statistics remains the largest tuned gap. The faster tuned matrix multiply
is an end-to-end result with Accelerate vs OpenBLAS, not matched-BLAS parity.
[Tuned timing receipt](refresh-tuned-6e798421.json) ·
[Reproduce the cumulative recipe](aot-parity/array-scan/ordinary.md#cumulative-historical-suite-screen)

## Refresh the eight Julia workloads

The AI-authored [`refresh.py`](refresh.py) runs the vendored ports serially.
Give it a clean checkout built with a plain `make -j6` (the native executor
tier is the default) on arm64 macOS:

```sh
python3 -B bench/micro/refresh.py \
  --runtime /path/to/fresh/checkout --out build/eight-row-refresh
```

The runner builds plain and native Bender images before timing, with no PGO
and the default JIT policy. An unscored check compares all eight Bender
returned values and all 1,177,795 print bytes across source, plain AOT, and
native AOT. Native work is measured only in a separate `--native-telemetry`
image with identical emitted C; a separate run of the ordinary native image
audits live JIT activity. Each
other port must complete with eight finite, positive timing rows and pass its
own checks. Incomplete ports never contribute a partial score.

The experiment runs five rotated blocks by default and reports each port's
median across launches, rather than taking the fastest launch. It saves
`receipt.json` with the per-process timing rows and separate process wall
times. Additional language adapters may fetch
dependencies into the experiment directory. They don't edit the vendored
sources. The original per-port timing loops, numerical libraries, and output
demand differ, so this is a same-host port comparison, not the full-demand
parity gate.

If the default Java and Fortran builds fail their preflights as on this
host, [`refresh_followup.py`](refresh_followup.py) runs a separate panel with
the vendored pure-Java EJML port and a two-translation-unit build of the same
Fortran source. It reuses the Bender and Julia commands from the primary
receipt to give both alternatives same-session reference timings.

Older timing receipts are historical. Some reproduction scripts reference old revisions,
scratch-built runtimes, or external dependencies. Those are experiment
inputs, not bundled tools. The focused desktop, reduction replay, and
eight-workload untimed checks build and run on the publication tree.

For a separate matched-input matrix multiply comparison across Bender CPU,
custom Metal, MPS and the opt-in private ANE prototype, see the
[backend benchmark](apple-matmul/README.md#bender-runtime-backend-comparison).
