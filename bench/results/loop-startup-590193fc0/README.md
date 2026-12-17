# Fresh-process loop JIT versus native AOT

AI-run on an Apple M2 Pro, macOS 26.6.2, using local `master` at `590193fc0`.
Eight rotated blocks per workload, one new process per arm per block.
The stock Bender and Julia pi-sum kernels use the same 500 sums of 10,000
terms and check the exact binary64 result. The Mandelbrot arm uses Bender's
stock scalar kernel and an AI-authored Julia port of the same scalar order,
grid, escape test and sum, instead of the stock Julia complex-array port.
Every call was checked. This is a local diagnostic; the host was not
qualified as quiet.

| Workload | Mode | Launch to ready (ms) | First call (ms) | Launch to first result (ms) | Warm call (ms) |
|---|---|---:|---:|---:|---:|
| pisum | Bender VM | 7.839 | 45.937 | 54.019 | 45.917 |
| pisum | Bender loop JIT | 8.325 | 5.391 | 13.774 | 5.332 |
| pisum | Bender native AOT | 8.416 | 4.522 | 13.017 | 4.606 |
| pisum | Julia | 97.333 | 8.439 | 155.249 | 4.583 |
| mandel | Bender VM | 7.903 | 0.381 | 8.384 | 0.379 |
| mandel | Bender loop JIT | 8.210 | 0.126 | 8.439 | 0.100 |
| mandel | Bender native AOT | 8.378 | 0.055 | 8.432 | 0.048 |
| mandel | Julia | 89.139 | 8.733 | 154.379 | 0.051 |

The parent times launch to the flushed `ready` marker and to the first
flushed result. The latter includes runtime startup, setup outside the
kernel timer, and printing. The child times the first invocation and six
following invocations. The warm column is the median of each process's
six-call median. Julia uses dynamic dispatch inside the interval to keep
first-call kernel compilation in the clock. These are separate medians;
subtracting columns does not isolate JIT work or produce a measured setup
phase. For example, Julia publishes the `loaded` marker at **109.086 ms**
for pi-sum and at **100.889 ms** for Mandelbrot, and the first printed result
also includes work after that marker and outside the kernel timer.

Separate one-call Bender runs confirmed that both regions entered native code
on the first call: 4,999,245 pi-sum iterations and 14,080 Mandelbrot
iterations. Encoding and executable-page publication in those two runs were
**0.0068 ms** and **0.0070 ms**, respectively; the first-call column includes
warm-up iterations and all native and interpreted work as well. Native AOT
was already built when the process clock started. Its separate build took
**812.768 ms** for pi-sum and **435.352 ms** for Mandelbrot in one build each.

The [larger multilingual table](../hot-loop-ef017bec6/README.md) compares
different stock workloads. In that separate panel, native AOT had the lower
median on 24 of 28 comparable Bender rows: seven warm micros, all eleven
extended programs, and six Benchmarks Game programs. This startup panel
measures two matched workloads more narrowly; it does not replace the stock
panel's timings.

```sh
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 </dev/null
python3 -Bu bench/micro/desktop-jit/startup-panel.py build/new-loop-startup </dev/null
```

Raw launch and call receipts, generated source drivers, and AOT build logs
are retained in `~/Bender-Recovery/2026-12-17/loop-startup-590193fc0/`.
