# Bender: direction and design principles

This document records decisions the user (Bender's author) made in discussion on 2026-12-05. The
user directed them; this record was AI-authored. Consult it before designing or changing Bender;
it is the reference for what we build and why. Update it when a decision changes, and say why.

## 1. Vision and positioning

> “Lisp readability. Rust-class performance. Spec-driven correctness. Garbage-collected memory safety.”

On 2026-12-30 the author chose to prioritize executable specifications
and testing so developers can validate behaviour without writing proofs.
Use [Spec contracts and replay](clj-spec.md#function-contracts-and-replay)
to record expectations and preserve failing inputs across compiler modes.
Passing tests provide evidence for the cases exercised. Removing a safety
check still requires sound compiler analysis or a runtime guard.

These goals guide Bender’s design. The [benchmarks](benchmarks.md) report
performance on specific workloads, and the [architecture guide](architecture.md)
describes what the compiler verifies today.

- **What Bender is for.** Bender is a **general-purpose language for machine-learning research that
  can also write its own ML kernels**: one language from research to production. Today's usual path
  is research in Python, production rewritten in C++. Bender should make that rewrite unnecessary.
- **Not a kernel DSL.** Bender is not a kernel DSL like Mojo or Triton, which target GPU kernels
  with Python-like syntax. It is a whole language, which can eventually also emit its own device
  kernels (MSL, CUDA).
- **Small and dynamic.** Bender is a Lisp-like language targeting small binaries
  and few external dependencies. Binary size varies by target and build features.
- **Learnable in about 20 minutes.** Julia is dynamic and fast too, but it carries a large
  conceptual load (type system, multiple-dispatch rules, type stability, compile latency). Bender
  keeps very few constructs. That simplicity is a core advantage and must be protected.
- **Long-term goals:**
  - rewrite a foundational machine-learning course and a deep-learning course in Bender;
  - port **d2l.ai** (Dive into Deep Learning);
  - keep publishing performance numbers.

## 2. Performance targets and how we report them

- **Targets.** Beat or match **Julia now**, and **Rust later**. On the vendored JuliaLang
  microbenchmarks (single thread), the geomean relative to C is ≈0.99 for Julia and ≈0.82 for
  Rust.
- **Reporting is honest and like-for-like:**
  - same host, same thread count, warm start, alternating runs, receipts kept;
  - rows doing different work from Julia are flagged as such;
  - when multi-core or device paths exist, single-thread vs single-thread is reported separately
    from multi-core vs multi-core and from each device.
- **No benchmark-specific code.** A benchmark's Bender port may change only to mirror the Julia
  source more faithfully.
- **Performance pages.** Publish the results across languages: Julia, C, Rust, Zig, Go, SBCL,
  LuaJIT, Java, JavaScript, Python, Swift and Fortran.

## 3. Core principles

1. **Automatic, not flags.** The compiler and runtime decide, and features are on by default with
   automatic policies. Fewer flags is better: every flag must be documented and understood, and
   users should not need internals.
   - Example: quantum preemption is *dormant* while a VM is uncontested and arms itself on
     contention, with no flag.
   - Diagnostic knobs, if needed, stay internal and undocumented.
   - Existing flags (137 `BENDER_*` env vars in a 2026-12-05 snapshot) are to be cleaned up; see
     `docs/internals/flag-cleanup-initiation.md`.
2. **Speed from the compiler, never from new syntax.**
   - Type hints are optional and never needed for correctness. Wrong or missing hints only cost
     speed, through guarded fallbacks.
   - Tensors and `linalg` are library functions.
   - Devices, threads and precision are arguments with good defaults (`:auto`), not new concepts.
   - Optimizations stay invisible: tiered native code, loop strips, recursive executors,
     vectorization.
3. **Exact semantics.** Compiled code is bit-exact with the VM: same IEEE results, no FMA, no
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
- **Static analysis serves the dynamic language invisibly.** Rust's borrow checker costs nothing at
  run time; checking ownership at run time inside a VM would. Bender instead uses compile-time
  proofs (bounds-check hoisting, alias analysis, type inference) to remove checks without any user
  annotation.
- **Position.** Application and research code should not need static types. Compilers, and
  AI-assisted tooling, should infer what performance needs. Optional hints remain available as
  documentation and as a speed aid, never required for correctness.

## 4. Tensors and `bender.math.linalg`

See [Tensors and machine learning](ml.md) for the current API and device
coverage, and the [linear algebra design](internals/linalg-design.md) for
the implementation.

- **Written in Bender, not C.** Kernels are Bender code compiled AOT to C, and precompiled into
  `libbender` so the interpreter is fast too.
  - The i→k→j GEMM order keeps each output's summation order, so vectorized code stays VM-exact.
  - Only thin bridges are not Bender: GPU shaders, the ANE, the thread-pool primitive.
- **No external BLAS on the CPU path.** We build our own BLIS-style kernels: cache tiling, packing,
  register blocking, SIMD, multi-core.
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
- **ML layers in Bender:** [`bender.ml`](ml.md) includes model operations, cross-entropy,
  parameter-tree gradients, Adam, training policies, and data helpers.
  Broader model and device coverage is future work.

## 5. Compiler backend decisions

- **Keep generating C.** Emitting Zig or Rust would not make Bender faster: clang, rustc and Zig
  all optimize through LLVM.
- **What helps instead:**
  - `restrict` where non-aliasing is proven;
  - `musttail`;
  - **LTO** across generated code and `libbender`, so runtime helpers inline;
  - PGO for images.
- **Zig is useful as a cross-compiling toolchain** (`zig cc`), not as an output language.
- **AOT first** for predictable deployment. The [guarded JIT](jit.md) may
  specialize hot code not covered by verified AOT on supported builds.

## 6. Runtime decisions made so far

- **Exact preemption:** a poll-count quantum. Automatic dormancy and arming (§3.1) remove its cost
  when uncontested. An in-place refill handles the contended single-runnable case.
- **Generated native executors:** self-recursion, unboxed loop strips (with typed arrays and
  vectorized kernels), and guarded fallbacks to the VM everywhere.

## 7. Related tools and side projects

- **Logical worktrees** (`~/Development/git-inworktree`): database-backed worktrees so many AI
  agents can work in parallel without physical copies. It is a separate project; see its
  `DESIGN.md`, `IMPLEMENTATION.md` and `HANDOFF.md`.
- **Learned optimizer (paused).** A local small-model proposer plus verifier, intended later as an
  AOT pass with whole-program analysis. Notes are in `build/llm-opt-bench/RESUME.md` (local).
- **Measurements this session showed:** the VM's own work is never the issue; overheads are
  semantic (boxing, frames, preemption). We fix those in the compiler and runtime, not by changing
  languages.
