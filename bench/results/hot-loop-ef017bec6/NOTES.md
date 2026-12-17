# Reproducing the loop JIT comparison

AI-run on an Apple M2 Pro. The launcher contains the independently reviewed
runtime corrections in `ef017bec6`. The timed stock micros use the
within-process timing fields from the benchmark ports; the report then
takes a median across three launches. The source JIT arms differ only in
`BENDER_JIT_LOOPS`, and the separate AOT arm has JIT hard-disabled.

The optional JIT saved **41.525 ms** across the eight warm CPU micros.
The busy explicit matrix-statistics loop is still **59.940 ms slower**
with it enabled. The optional JIT covers some initialization in that
workload; the indexed inner calculation still runs in the VM, and these
timings do not isolate the cost of individual backedge checks.

At the full benchmark sizes, Game Mandelbrot went from **1,719.827 to
607.899 ms** and extended nsieve from **3,625.836 to 1,963.500 ms** with the
loop JIT. The larger source-mode gaps are concentrated in uncovered loops:
Game spectral norm alone took **103,688.196 ms** vs Julia's **1,835.328 ms**.
The same Bender program took **1,421.026 ms** in native AOT.

Game fannkuch was slower with the opt-in, **3,899.665 vs 3,237.295 ms**.
A separate four-pair check returned the expected output with zero native
entries and **28.02% more retired instructions**. Its tight backedges pay
admission checks without qualifying. Game binary trees also took longer in
the wall-clock panel, but a separate paired check showed just **0.03% more
instructions** and zero entries. The wall-clock difference there does not
establish a cost from the loop JIT. Keep the JIT opt-in.

The matrix companion initially timed out at eight Julia BLAS workers.
The four- and eight-worker retries also timed out. A fresh one-worker
process completed the same Float32 operand file and checked all outputs.
Its result is kept as a separate retry; the Bender GPU numbers are from
the original run. The GPU delta is against that **one-worker** CPU result,
not a claim against multithreaded BLAS or Julia GPU execution.

```sh
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 </dev/null
sh bench/micro/bench-all --no-build-bender --blocks 3 \
  --suites eight-row --matrix-threads 8 --matrix-julia-threads 1 \
  --langs bender-loop-jit,bender-jit,bender-aot-native,julia,c,rust,sbcl \
  --out build/new-loop-micro </dev/null
python3 -B bench/micro/desktop-jit/competitive-table.py \
  build/new-loop-micro build/new-loop-table </dev/null
```

For the larger panels, select the same language columns and three blocks with
`--suites extended`. Then build and run Benchmarks Game with
`--arms bender-loop-jit,bender-jit,bender-native,julia,c,rust,sbcl-best`
and `--size perf --pairs 3`. Supply `--extended` and `--game` with the result
directories to `competitive-table.py`. The full-size Game run used the
pair sampler without the separate quiet preflight; all 27 original timed
blocks were flagged, so these results report observed gaps, not quiet-host
language rankings.

The original panel JSON, logs, input hash, and Julia retry records are
retained under `~/Bender-Recovery/2026-12-17/hot-loop-merge-ef017bec6/`.
