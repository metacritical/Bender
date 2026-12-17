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

The original panel JSON, logs, input hash, and Julia retry records are
retained under `~/Bender-Recovery/2026-12-17/hot-loop-merge-ef017bec6/`.
