# Two warm-ups train unhinted spectral norm

AI-authored CPU pilot, following the user's two-warm-up, three-measurement
schedule. It runs the existing PGO training and parity gate; it does not
introduce a new compiler tier or make profiling the default.

## Experiment

The runner removes only the four native `:hint` forms from the stock
Benchmarks Game source. The VM, cold native image and trained native image
take the same unannotated source and the same input. All runs, including
both observations, check stdout against the C port built with
`-ffp-contract=off -fno-fast-math`. The PGO install also does its own
interpreter replay before publishing the image. This verifies the printed
benchmark answer, not the bits of all intermediate values.

* **VM control:** two ordinary warm-up launches; three measured `--no-jit`
  launches. No PGO.
* **Cold native control:** build with `--native --no-auto-pgo --no-jit`,
  then two ordinary warm-up launches and three measured launches. AOT's
  guarded loop executors can still run; there is no runtime machine-code
  emitter.
* **Warm-up PGO:** build, observe launch 1, build, observe launch 2,
  build/replay/install, then measure launches 3–5 with profiling off.
  Builds, PGO observations and measured launches are reported separately.
  The third build includes the parity gate; its replay is not a measured
  launch. Separate work-counter diagnostics check that both `Au` and
  `Atu` actually execute native operations.

## Results

At `N=600` on macOS ARM64, all arms printed `1.274224131`. These are
whole-process milliseconds, including launch. The three measured launches
are rotated across arms. No quiet-host qualification was performed.

| Arm | Launch 1 ms | Launch 2 ms | Median of launches 3–5 ms | Median retired instructions |
|---|---:|---:|---:|---:|
| VM, no profile | 849.163 | 849.909 | 864.352 | 10,695,803,339 |
| Cold native AOT, no profile | 540.073 | 28.530 | 31.193 | 540,738,958 |
| Warm-up PGO AOT | 2,232.845 | 2,206.706 | 30.224 | 540,639,043 |

The cold arm's first launch was an outlier. These measurements do not
break down first-run process overhead or attribute the outlier to a cause.
Offline cold build took 1,115.983 ms. The three PGO builds took 1,047.234,
1,116.677 and 2,541.413 ms, respectively; the third includes replay and
installation. None of that time is included in the measured medians.

The trained build retired **0.018%** fewer instructions than cold AOT.
The roughly 3.1% difference in process medians is not qualified; the
individual times overlap. Both native images reported exactly **20
entries and 72,120,060 native bytecode operations per hot function** in a
separate diagnostic. The original executor words matched. The generated C
differed (including executor entry masks and a generic call branch in
`main`), but not the guarded unboxed hot loop bodies. The source-JIT
diagnostic showed **zero native entries**.

## Where the type information travels

The existing profiler records parameter types, numeric ranges, receiver
types, edges and call targets. The AOT inference pass uses the observations
as tentative types, not as facts about every invocation. For the unhinted
program it seeds `A` with two numbers and `Au`/`Atu` with a number and two
arrays. In this specific program, both builds know the `A` call target
statically and emit the helper's body inline. Do not credit warm-up PGO
with creating that inline path. The emitted C checks the live callee
against the verified helper descriptor, tests receiver and index bounds,
and checks each loaded array element before using it as a number.
After those checks the term, product and sum use numeric locals. A failed
check exits to the original bytecode PC with the original frame values.

The `A` scalar wrapper still refuses the inferred generic `divim` case.
Inlining the helper in a verified loop strip works without a standalone
wrapper or a global division rewrite. Ordinary arrays can change or hold
mixed types, so the observations do not license deleting the element check.

## Next experiment

The existing public PGO consumption path is AOT. The source loop JIT has
its own in-process admission logic and does not read these profiles.
Reuse the observed backedge, call target and receiver to **select** a
source-JIT candidate. Bind the candidate to exact bytecode words and frame
shape, then reuse the guarded call, indexed read and original-PC exit
contract. Hash mismatch must cause refusal or reanalysis, not execution
of an old plan. Qualify this on `Au`/`Atu` with exact output bits, guard
misses, tracing, polls and GC checks before extending coverage to the next
loop. Keep `--no-jit` and verified AOT priority intact.

## Reproduce

Requires macOS ARM64, Clang, Python 3, and a fresh evidence directory:

```sh
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-spectral-warmup-pgo \
  BENCHMARK_OUT=build/spectral-warmup-pgo </dev/null
```

The program sources, output checks, build and profile receipts, generated
C as text, and instruction samples are kept. Benchmark executables are
removed after the run. Original evidence and a verified bundle are kept in
`~/Bender-Recovery/2026-12-17/spectral-warmup-pgo/`.
