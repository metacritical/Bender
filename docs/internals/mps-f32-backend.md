# Explicit MPS f32 matrix multiplication

This AI-authored backend implements the user's Metal/MPS device order without changing CPU `:auto` selection. On supported macOS systems it encodes Apple's `MPSMatrixMultiplication`, not the custom Metal shader or a CPU GEMM. No performance claim is made.

```bender
(def a (linalg/from-array [1 2 3 4 5 6] 2 3 :dtype :f32 :device :mps))
(def b (linalg/from-array [7 8 9 10 11 12] 3 2 :dtype :f32 :device :mps))
(def c (linalg/matmul a b))
(linalg/device c)    # :mps
(linalg/to-array c)  # @[58 64 139 154]
```

- Choose `:mps` explicitly on both operands or transfer with `linalg/to`. `linalg/devices` reports the MPS capability independently of the custom Metal shader. Unavailable requests fail with a reason. `:cpu` and `:auto` keep the exact CPU contract.
- MPS uses the same VM-local, non-marshallable `linalg/metal-buffer` owner, private Metal storage, and synchronous command queue as `:metal`. `linalg/to` between the two GPU backends checks the destination capability and shares the existing immutable buffer and view; it does not copy or convert values. Mixed-device matmul still requires explicit transfer.
- Packed zero-offset inputs (including prefixes of larger buffers) are used directly. Matrix descriptors use the true packed stride (`columns * sizeof(float)`), not a padded staging stride. Strided or nonzero-offset views use the existing host readback/pack/upload policy; that copy is not CPU GEMM. Empty outputs allocate a logical empty GPU tensor without a command. A nonempty product with inner extent zero is filled with positive zeros by a GPU blit, without calling MPS.
- The initial scope is f32 storage, constructors, transfers/accessors, views and matrix multiplication (including `gram` through matmul). GPU mutation, casts, elementwise operations, reductions, lazy GPU RNG and GPU batching are unsupported. Eager RNG initialization occurs on CPU before upload. ANE and CUDA are not implemented here.

## Precision and qualification

Inputs and outputs use `MPSDataTypeFloat32`. Apple controls the summation order and implementation; no bit equality with CPU, with the fixed increasing-k custom Metal kernel, or across GPU/OS versions is promised. Explicit CPU `:fp` modes are rejected. Exceptional values, signed zero outside the zero-inner-extent case, NaN payloads, and subnormals do not carry CPU-exact guarantees.

The C bridge test verifies an actual completed MPS command, using a 17×7 by 7×13 signed f32 product and comparing each result against a fixed f64 reference over those same f32 inputs. Its finite-value test bound is `2*k*FLT_EPSILON*sum(abs(A[i,p]*B[p,j]))` for that case, not a universal error guarantee. The MPS completion count increases only after a successful MPS compute command; the custom Metal count does not increase. Empty and zero-inner-extent products do not increment either compute counter.
