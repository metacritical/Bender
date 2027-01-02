# Tensor execution and training

AI-authored by OpenAI GPT-6.3 Astra under Pankaj Doharey's direction.
The original design drew on the MIT-licensed
[tensor project](https://github.com/metacritical/tensor). Preserve its
notices with the corresponding sources.

## Kernel ownership

`src/boot/boot.ben` assembles the `src/linalg/` sources into the core.
`tensor.ben` defines tensor construction and element access, `shape.ben`
handles views, and `linalg.ben` wires late-bound operations. A tensor carries
its shape, strides, dtype and device. A strided view can share storage;
callers that need independent storage must request a copy.

The CPU kernels are written in Bender. The build supplies generated native
executors in `src/core/linalg_native_gen.c`. `src/core/linalg_rt.c` bridges
between the core image and native registration; `tensor.ben` requests
attachment for the current VM. The presence of generated C alone does
not establish which executor ran. See [build modes](../building.md).

## Evaluation contract

`elementwise.ben` broadcasts trailing dimensions when equal or singleton.
Its small sum runs left to right from negative zero. The large sum partitions
the input into blocks, reduces lanes within each block in a fixed tree and
combines the block sums in order. Parallel scheduling preserves this order.
`trace` walks the diagonal from left to right.

In `gemm.ben`, each exact output element starts at positive zero and
accumulates products in increasing inner-dimension order. The inner loop
across output columns exposes independent operations to vectorization.
Strided operands may be packed. Float32 stores round after each step.
The explicit fused mode has separate Float64 kernels; substituting a
fused operation in the exact path can change rounding.

## RNG

`rng.ben` interleaves 256 MRG32k3a generators. Sample `k` comes from
lane `k mod 256` at offset `k div 256`. Uniform draws are in the open
unit interval. Normal draws use the ZIGNOR ziggurat method. Reusing an
advancing stream and initializing a new stream from the seed have
different effects on subsequent samples.

## Graphs, eval, map-eval

`graph.ben` evaluates lazy graphs. For graphs with complete batch-kernel
coverage, `bprog.ben` compiles a register program and `batch.ben` provides
the batched operations. Random nodes draw before tiled execution in
iteration, creation and row-major element order. Other graphs use repeated
evaluation. This is a tensor evaluator, separate from the compiler's
whole-program analyses.

## Multi-core CPU

`src/core/linalg_pool.c` keeps a VM per worker. Workers borrow typed
vector storage and detach the views before signaling completion. The
caller waits for every task, keeping its storage alive. Tasks must write
disjoint output ranges. `tensor.ben` handles thread selection and
`BENDER_NUM_THREADS`; the setting concerns CPU resources, not device choice.

## Devices

`device.ben` resolves omitted and `:auto` requests to CPU. `:metal` and
`:mps` require explicit `:f32` and an available backend. They can share GPU
storage but use different multiplication paths. Check `linalg/devices`
at runtime and the operation's documented coverage. Unsupported requests
raise an error. CUDA reports metadata without probing hardware, and `:ane`
is unavailable through the public device selector.

## Differentiation and library boundaries

`autodiff.ben` traces supported operations on concrete CPU Float64 inputs.
`training_frontend.ben` exposes layers and losses. `training_tree.ben`,
`training_adam.ben` and `training_step.ben` handle parameter trees,
optimizer state and training steps. `training_mps_capture.ben` and
`training_mps_plan.ben` implement a separate, restricted accelerator path.

`lib/bender/math/linalg.ben` exposes tensor operations. `lib/bender/dl.ben`
reuses the neural operations and exports the concrete matrix helpers in
`dl/layers.ben`. Those forward-only helpers do not add differentiation
rules. `dl/tardigrad.ben` owns the scalar graph and delegates tensor
differentiation. `lib/bender/ml.ben` retains compatibility aliases and
adds classical ML functions. See [examples and device limits](../ml.md).

## Verification

From a clean `make -j4 NATIVE_EXECUTORS=1 all` build, run
`build/bender test/suite-linalg.ben`,
`build/bender test/suite-linalg-autodiff.ben`,
`build/bender test/suite-math-namespaces.ben` and
`build/bender test/suite-tardigrad.ben`. The Metal and MPS suites require
the corresponding platform capabilities for hardware coverage.
