# Metal f32 backend: initial AI-authored implementation

This branch adds real synchronous Metal storage and compute on supported macOS hardware. It is not CUDA, ANE, MPS, autodiff, or a CPU wrapper. Integration qualification is in progress; no GPU speedup is claimed.

## Explicit device contract

- `:auto` and `:cpu` retain the existing exact CPU path. GPU execution requires explicit `:device :metal` and `:dtype :f32`, or `linalg/to` of an existing f32 tensor.
- `linalg/devices` includes Metal capability information. Unavailable Metal requests fail with a reason; they do not silently execute on CPU.
- Metal tensors contain a private `linalg/metal-buffer` owner, not a typed-vector pretending to reside on a GPU. Upload and readback use actual Metal buffers/blits. `linalg/to t :cpu` is explicit download; `linalg/to-array`, `to-nested`, and `at` perform synchronous readback.
- `linalg/matmul` accepts two Metal f32 matrices and returns a Metal tensor. Mixed-device inputs require explicit transfer. Views are materialized when necessary; metadata-only contiguous views may retain the same owner.
- Initial Metal support is bounded: constructors, transfers/readback, views and matrix multiplication. Lazy Metal RNG, in-place mutation, elementwise arithmetic, reductions, concatenation and casts are not GPU implementations; unsupported operations fail explicitly. No hidden CPU arithmetic is labeled Metal compute. RNG initialization is performed on CPU before an explicit upload.

## Numerical contract

The Metal shader accumulates f32 in increasing k order using explicit FMA, with safe/non-fast compiler settings. This is **not** the CPU f64/f32 storage path's VM-exact arithmetic contract. Explicit CPU `:fp` modes on Metal matmul are rejected rather than making an exactness promise. GPU NaN payload/sign, exceptional-zero and subnormal behavior are not promised bit-identical to CPU. Tests use exact small-integer cases and a cancellation-aware tolerance against a fixed CPU reference for nontrivial matrices. Transfers preserve f32 storage bits, subject to platform buffer semantics.

## Ownership and completion

The runtime owns retained Metal buffers in non-marshallable abstracts. Operations complete synchronously before returning, with no asynchronous callback into the VM. Actual completed command buffers and a completion counter distinguish dispatch from nominal device selection. GC/marshal/thread-boundary behavior requires independent review before integration approval. Empty outputs and zero-inner-dimension products are handled explicitly and do not count as a compute dispatch.

## Example

```bender
(def a (linalg/from-array [1 2 3 4] 2 2 :dtype :f32 :device :metal))
(def b (linalg/from-array [5 6 7 8] 2 2 :dtype :f32 :device :metal))
(def c (linalg/matmul a b))
(linalg/device c)     # :metal
(linalg/to-array c)   # @[19 22 43 50], synchronous GPU readback
```

Standalone backend evidence on the development Mac: Apple M2 Pro; actual MSL 17×11 by 11×13 dispatch completed and all 221 values met the declared f64-reference bound (maximum observed error about 9.2e-8). This is correctness evidence for the standalone bridge, not proof that this example or all language integration tests passed, and not benchmark data.
