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
