# Bender: direction and design principles

Pankaj Doharey sets Bender's design goals. This AI-authored guide describes
how those goals shape the language, compiler and runtime.

## 1. Vision and positioning

> “Lisp readability. C-like performance. Spec-driven correctness. Garbage-collected memory safety.”

On 2026-12-30 the author chose to prioritize executable specifications
and testing so developers can validate behaviour without writing proofs.
Use [Spec contracts and replay](clj-spec.md#function-contracts-and-replay)
to record expectations and preserve failing inputs across compiler modes.
Passing tests provide evidence for the cases exercised. Removing a safety
check still requires sound compiler analysis or a runtime guard.

These goals guide Bender’s design. The [benchmarks](benchmarks.md) report
performance on specific workloads, and the [architecture guide](architecture.md)
describes what the compiler verifies today.

- **General purpose.** Keep scripts, applications, ML experiments and
  numerical kernels in the same language. The research goal is to take a
  model from exploration to deployment without rewriting the hot path.
- **Small and dynamic.** Favor a compact language with few dependencies.
  Keep type declarations optional. Use library APIs to select devices.
- **Readable behavior.** Keep established collection semantics. Use a
  qualified name for a different contract, such as `clj/map` for a lazy
  computation. Make a failing example easy to inspect and replay.
- **Long-term goals:**
  - rewrite a foundational machine-learning course and a deep-learning course in Bender;
  - port **d2l.ai** (Dive into Deep Learning);
  - keep publishing performance numbers.

## 2. Performance targets and how we report them

- **Targets.** Aim to match optimized C and Rust on comparable programs.
  Use SBCL as a mainstream
  Lisp reference, with separate default and declared builds. Include
  Julia, C, Rust, Go and other runtimes where the work matches.
- **Reporting.** Compare the same inputs on one host. Check outputs before
  timing, rotate launch order and publish medians and output checksums. Distinguish startup,
  warm batches, parallel work and device transfers. Record host load and
  differences between implementations. See [Benchmarks](benchmarks.md).
- **Compiler selection.** Recognize reusable operations from semantics or
  bytecode, independent of program names. A fixed implementation selected
  by an exact instruction sequence needs a documented contract, negative
  tests and a separate comparison. The [permutation experiment](architecture.md#how-bytecode-patterns-become-c)
  remains opt-in. Keep reference ports faithful to the original workloads.

## 3. Core principles

1. **Automatic decisions.** The ordinary build should work without tuning.
   Explain the choices in the [profile guide](compiler.md#run-a-script-or-build-an-executable).
   - Example: quantum preemption is *dormant* while a VM is uncontested and arms itself on
     contention, with no flag.
   - Keep experiments explicit and record all overrides used in a measurement.
2. **Speed from the compiler, never from new syntax.**
   - Proper tail calls work in the VM, including named and mutual recursion.
     The optional [compatibility form `recur`](clojure-style.md#tail-calls-and-recur)
     adds compile-time checks for self calls.
   - Type hints are optional and never needed for correctness. Wrong or missing hints only cost
     speed, through guarded fallbacks.
   - Tensors and `linalg` are library functions.
   - Devices, threads and precision are arguments with good defaults (`:auto`), not new concepts.
   - Optimizations stay invisible: tiered native code, loop strips, recursive executors,
     vectorization.
3. **Exact semantics.** Compiled code must agree with the VM: same IEEE results, no FMA, no
   reassociation. The only exception is an explicitly declared library contract (for example
   `linalg`'s documented evaluation order, or an opt-in FMA scope).
4. **Cross-platform.** macOS comes first, but everything must eventually build and run on **Linux
   and Windows**, with clang, GCC and MSVC:
   - portable threads: pthreads or Win32, no OpenMP;
   - SIMD: NEON on arm64, SSE2/AVX2/AVX-512 on x86-64 via runtime dispatch, plus a portable C path;
   - OS services behind helpers;
   - Apple-only backends compiled only on Apple;
   - new files added to the Makefile, `meson.build` and `build_win.bat`.
5. **Minimal boundary cost.** As few crossings as possible between Bender and C (one or two calls
   per expression, not one per element). No FFI for core numeric work; no per-element boxing or
   conversion.
6. **Review before publish.** Every change to the VM, GC, scheduler or native code generation gets
   an independent review, and every bug found is fixed before merging.

## 3a. Safety model (user discussion, 2026-12-05)

- **Ordinary Bender code uses GC-managed values and checked operations.**
  Explicit FFI and `unsafe/` primitives can expose raw pointers and sit
  outside that safety contract.
- **No implicit shared mutable heap across OS threads.** Threads run separate
  VMs and normally communicate by message passing. Explicit shared carriers
  have their own ownership and synchronization rules.
- **The trusted core is where memory bugs can live:**
  - the C runtime;
  - the native code generated by the AOT compiler;
  - device bridges.

  These are protected by sanitizers (ASan/UBSan), bit-exact differential tests against the VM,
  edge-case fuzzing, and an independent review of every change. Generated native code must
  preserve every safety check of the VM, or prove it redundant, and fall back to the VM on any
  failed guard.
- **Static analysis serves the dynamic language.** Type inference, alias
  analysis and induction bounds let the compiler avoid repeated checks.
  The runtime checks facts that depend on live values.
- **Position.** Application and research code should not need static types. Compilers, and
  AI-assisted tooling, should infer what performance needs. Optional hints remain available as
  documentation and as a speed aid, never required for correctness.

## 4. Tensors and `bender.math.linalg`

See [Tensors and machine learning](ml.md) for the current API and device
coverage, and the [linear algebra design](internals/linalg-design.md) for
the implementation.

- **Kernel language.** Prefer Bender kernels compiled ahead of time and
  shared between the interpreter and compiled applications.
  - Preserve the documented accumulation order for each output. See
    `src/linalg/gemm.ben` for the exact and fused kernels.
  - Use native bridges for platform operations such as GPU submission.
- **CPU multiplication** uses Bender kernels and output tiling. Native
  attachment is handled by `src/linalg/tensor.ben`. The explicit MPS device
  uses a separate platform implementation.
- **An N-dimensional tensor core from day one:** shape, strides, views and broadcasting, with
  matrices as the 2-D case.
- **A lazy expression graph,** evaluated in one call (`eval`, and `map-eval` for repeated small
  graphs). Reverse-mode differentiation is available through `grad` and `value-and-grad`
  for supported operations.
- **Multi-core CPU:** a persistent thread pool. Thread count is automatic above a size threshold,
  and an optional in-code `:threads n` exists.
  - Output blocks are disjoint and each element is computed by exactly one thread in a fixed order,
    so results are **bit-identical regardless of thread count**.
  - Reductions use a fixed tree order.
- **Devices are part of the API, not env flags.** `:auto` currently resolves
  to `:cpu`. Metal and MPS are explicit Float32 paths on supported macOS builds.
  Requests that can't run on the selected device fail rather than silently
  changing precision or placement.
  - The ANE path remains a private, opt-in prototype, not a general tensor
    device. CUDA has capability metadata, not a compute implementation.
- **Library boundaries.** Use `bender.ml` for preprocessing, regression
  and metrics, `bender.dl` for neural layers and training, and
  `bender.dl.tardigrad` for scalar graphs and gradient steps. Existing
  `ml/` aliases remain available. `bender.plot` produces SVG text without
  a display or GPU. See the [library guide](ml.md).

## 5. Compiler backend decisions

- **Keep generating C.** The portable native backend can reuse the host
  C toolchain. Target-specific JIT and machine-code paths require separate
  qualification on each supported architecture. Compare equivalent
  workloads and check
  [what executed](architecture.md#how-to-verify-which-backend-ran)
  before extending direct emission to a new workload.
- **Optimization opportunities to measure:**
  - `restrict` where non-aliasing is proven;
  - `musttail`;
  - **LTO** across generated code and `libbender`, so runtime helpers inline;
  - the incremental benefit of profile ranking over the same WPO build
    with `--no-pgo`. Profile observations cannot replace a live guard.
- **Zig is useful as a cross-compiling toolchain** (`zig cc`), not as an output language.
- **AOT first** for predictable deployment. The [guarded JIT](jit.md) may
  specialize hot code not covered by verified AOT on supported builds.

## 6. Runtime decisions made so far

- **Exact preemption:** a poll-count quantum. Automatic dormancy and arming (§3.1) remove its cost
  when uncontested. An in-place refill handles the contended single-runnable case.
- **Generated native executors:** self-recursion, unboxed loop strips (with typed arrays and
  vectorized kernels), and guarded fallbacks to the VM everywhere.

Use execution counters and matched timings to identify costs before
changing representation, dispatch or polling. See [Benchmarks](benchmarks.md).
