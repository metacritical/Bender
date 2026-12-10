# Apple accelerator screen: same Float32 tensors

AI-authored native backend experiment under user direction. We compiled the
existing `tensor_rb` ANE bridge from the supplied checkout, without changing
it, and separately exercised public Metal Performance Shaders. `tensor_rb`
itself defaults to CPU BLAS; `backend: :ane` is opt-in. Its bridge calls the
private ANE framework (see that project's Orion attribution and license).
This screen is neither a Bender accelerator integration nor a new score for
the Float64 Julia suite.

One Apple M2 Pro, two 1000×1000 Float32 operands, reusable result, no RNG in
the clock. Original archived Bender inputs were converted once to row-major
Float32. A separate Float64 DGEMM on the **rounded inputs** is the reference.
After each completed call the host inspected all 1,000,000 output cells for
finiteness and error. The input distribution is positive uniform and does not
test cancellation, overflow or model accuracy.

| Backend / boundary | Warm median (ms) | Min–max (ms) | Max relative error |
|---|---:|---:|---:|
| Accelerate SGEMM on host buffers | 1.943 | 1.627–2.188 | 1.99e-6 |
| Metal MPS, shared GPU buffers already populated | 1.731 | 1.272–3.762 | 1.99e-6 |
| Same MPS with two input copies and one output copy | 1.897 | 1.581–2.260 | 1.99e-6 |
| `tensor_rb` ANE bridge, Float16 computation → Float32 output | 4.749 | 4.207–6.085 | 5.21e-4 |

12 order-balanced warm blocks in one process. Relative to Accelerate the
paired geometric time ratios were 0.950 (exploratory 95% interval
0.769–1.174) for resident Metal, 0.990 (0.895–1.094) with copies, and 2.488
(2.288–2.704) for the ANE bridge. **No resolved GPU advantage for this one
product.** This measures the bridge's host-visible latency, not bare ANE
compute throughput. Both Metal timings include command encoding, dispatch
and waiting for completion. No PCIe transfer is implied by the host-to-shared
buffer copies.

Setup is not free: Metal device/queue/buffer/kernel setup took 35 ms. The
first resident MPS call then took 309 ms, the first ANE bridge call 212 ms,
and the first SGEMM call 5.09 ms (the CPU reference DGEMM had already run).
These are single first-call samples, not compiler-only timings. The two
Metal paths share one kernel. The ANE bridge compiled/cached a padded
1024×1024×1024 shape and allocates, fills and reads IOSurfaces per product.
The CPU reference and error checks are outside the measured intervals.

**Recommendation:** keep Float64 CPU BLAS as the exact workload; first fix
Bender's [~105 ms host preparation cost](../matrix-index/dgemm-phases.md).
For AI, test **a chain of operations** on persistent Float32/Float16 tensors
with recycled buffers; compare total forward-pass latency and accuracy
against CPU, with cold and warm results separated. Prefer public MPS/Metal or
Core ML for shipping Apple devices; leave the private bridge as an explicit
desktop experiment. No language JIT is required to call these backends.

### Reproduce

`T` is the `tensor_rb` checkout; `DATA` is the [full-product snapshot](../matrix-index/suite-results.md#reproduce)
(`selection/dgemm/mode-0.bin`, SHA-256 `d599f8ab95dd31b951ff27116dcef4028079ef4ce5cb4492c239cf0a97d045a8`).
`tensor_rb` revision `d65b0978eaf04f963ac5c7908e6594bcfec5cf6e`, bridge
SHA-256 `a28adc8057995e00c2b9d2b5faf3a32308829a864a6cb7a44857382430b9b7d0`.

```sh
xcrun clang -O2 -fobjc-arc -I"$T" bench/micro/apple-matmul/probe.m "$T/tensor_ane.m" \
  -framework Foundation -framework IOSurface -framework Metal \
  -framework MetalPerformanceShaders -framework Accelerate -o "$OUT/probe"
VECLIB_MAXIMUM_THREADS=1 OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 "$OUT/probe" "$DATA"
```

[Individual synchronized timings and errors](calls-2026-12-02.tsv). A refusal
is reported explicitly; the probe does not replace an ANE request with CPU work.

## Bender runtime backend comparison

The AI-authored `bender.ben` companion uses the **actual Bender runtime**.
It does not change the stock Julia microbenchmark. That row times random
Float64 input generation plus multiplication. Bender's stock CPU linalg
uses an ordered Float64 fold; Julia calls OpenBLAS. The optional BLAS
adapter in the panel does not replace Bender's stock CPU kernel. Neither
GPU backend implements that Float64 contract, and `:auto` remains CPU.

Build in an isolated checkout. `NATIVE_EXECUTORS=1` also enables the native
linalg kernels on the source-run CLI, avoiding a bytecode-only CPU baseline:

```sh
make -j4 NATIVE_EXECUTORS=1 all
for mode in cpu metal mps; do
  BENDER_NUM_THREADS=1 BENDER_LANES=0 BENDER_NO_PROFILE=1 \
    build/bender bench/micro/apple-matmul/bender.ben "$mode" 1000 7
done
```

The ANE prototype is opt-in, private and not distribution-ready. Only run
it intentionally in an isolated, externally time-limited child (the private
framework can block). A successful evaluation does not prove physical ANE
hardware execution:

```sh
make -j4 NATIVE_EXECUTORS=1 BENDER_ANE=1 all
BENDER_NUM_THREADS=1 BENDER_LANES=0 BENDER_NO_PROFILE=1 \
  python3 -c 'import subprocess,sys; sys.exit(subprocess.run(sys.argv[1:], timeout=120).returncode)' \
  build/bender bench/micro/apple-matmul/bender.ben ane 1000 7
```

Each fresh process uses the same seeded positive Float32 inputs. CPU Float64
uses exactly those rounded values promoted to Float64. Before timing, the
harness builds an ordered Float64 reference. It checks every output element
of every call using `abs(actual-reference)/max(1,abs(reference))`, with a
separate tolerance for each numerical contract. This input distribution and
error check are not a general numerical qualification. Explicit backends
never silently fall back: unavailable capabilities exit 77, errors fail,
and successful GPU/private ANE calls must advance their completion counter.

Input generation, checks and reference construction are outside the clock.
CPU includes output allocation. Resident Metal and MPS include allocation,
encoding, and waiting for completion but exclude uploads and readback. The
second GPU row includes both uploads and a full typed-tensor download, not
conversion to a boxed array. ANE includes IOSurface staging, private
execution and host readback; it has no resident path and uses declared
Float16 computation with Float32 I/O. `first_ms` is the first timed call
for that boundary (not process startup; the GPU transfer row runs after
resident warm-up); warm statistics exclude it. These results do not replace
the Julia Float64 score or establish an equivalent-precision speedup.

### Initial Bender runtime snapshot

Apple M2 Pro, base `4b959c003`, native-executor build with the ANE prototype
enabled; one CPU worker, one launch per backend, seven warm calls per row.
Same seeded 1000×1000 operands; all million cells checked per call.

| Backend | Resident/prebuilt median (ms) | Upload + product + download median (ms) |
|---|---:|---:|
| CPU ordered Float64 | 86.074 | — |
| CPU Float32 storage | 173.461 | — |
| Custom Metal Float32 | 12.818 | 19.535 |
| MPS Float32 | 1.726 | 5.581 |
| Private ANE, declared Float16 compute | — | 4.878 |

The private call took 141.853 ms on its first invocation and reported
hardware `:unknown`. Maximum scaled error was 2.09e-6 or less for Float32
rows except ANE, at 5.26e-4 or less. These serial per-backend samples are
exploratory, not a paired comparison; in particular the small difference
between the MPS transfer row and private ANE does not establish a win.
`test/suite-linalg-metal.ben` (258 checks) and `test/suite-linalg-mps.ben`
(51 checks) passed on the same build. Local raw receipts are under
`build/apple-matmul.9Sobig/` in the originating checkout.
