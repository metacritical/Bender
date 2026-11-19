# AOT phase 3: language standing, native boundaries, coverage, typed opcodes, JIT

Continues phase 2 (docs/internals/aot-capabilities-phase2-plan.md). Same rules: opt-in, fail-closed, resumable frames/GC/interrupts/strict FP preserved, independent review for codegen/VM changes, measured against matched control. No default changes, no pushes. Parent coordinates and reviews only.

Direction (user): target SBCL-class speed. Two execution modes, both supported long-term: AOT everywhere (mandatory on iOS and other no-JIT platforms), JIT on normal machines. Interpreter stays fast-to-load; hot code is compiled later with inferred/observed types.

## Track L: where Bender stands vs other languages (measurement, runs first)
L1. Ports: Mandelbrot, n-body, spectral-norm, fannkuch, binary-trees in Python, Ruby, JavaScript (Node/Bun/Deno), Lua/LuaJIT, Chez Scheme. Byte-identical output vs Bender. Versions disclosed.
L2. Measure Bender default + best opt-ins vs every port, balanced blocks, output-checked; ratio table and ranking.
L3. Explanation doc: why JITs/SBCL stay fast despite runtime calls vs Bender's VM-exiting region boundaries; grounded in this session's evidence or cited sources.

## Track N: native division and direct native helper calls inside regions (next implementation)
N1 design (native div with exact JOP_DIVIDE semantics; direct native cfun call under the VM C-call contract) → N2 independent review → N3 opt-in implementation + differential tests + golden + full native → N4 measure Mandelbrot vs 621 ms and inline SBCL; zero per-pixel VM exits expected.

## Track K: coverage
K1 census of the nine programs (hot functions, exact refusal reason per emitter, ranked blockers) → K2 minimal capability plan by hot time unlocked → K3 execute top items, re-measuring native coverage after each.

## Track T: typed opcodes and AOT-time type inference
Principle: AOT/JIT compile time is not the constraint. Whole-program inference over the call graph and surrounding code, iterated to a fixpoint, seeded by PGO/runtime type observations, persisted to a sidecar keyed by bytecode identity, injected as hints. User :hint honored; inferred types become hints. Every hint enforced by a guard where the value enters (function entry, call return, capture read) — wrong hint = guard failure + generic fallback, never wrong results. Every pass and injection point documented in code (why sound, how enforced).
T1 inventory → T2 design (full guarded typed-opcode coverage; local + interprocedural + PGO-seeded inference; sidecar; one path for user and inferred hints; in-code docs) → T3 staged implementation, differential tests, measure.

## Track J: JIT (new)
J1. Research + design (read-only plus feasibility probes, no runtime changes): (a) what the Goose project does for runtime codegen (TCC/libtcc or otherwise) — find the prior Goose research docs in this repo; (b) candidate JIT backends, measured on this host with existing emitted native.c artifacts: libtcc in-memory (availability/ARM64-macOS status, compile latency, code quality), clang subprocess → dylib → dlopen (latency, quality), LLVM ORC (dependency cost), direct ARM64 emission from bytecode (prior ARM64/LLVM backend prototypes and docs/internals/native-backend-comparison-results.md); (c) architecture: the existing pieces are JIT-ready — runtime descriptor registration (native_registry), resumable frames, PC0/arbitrary-PC entry, fallback to the interpreter at the original PC (= deoptimization) — so a JIT can reuse the C emitter and register compiled executors at runtime; tiering policy from existing counters; background compilation (subprocess or worker thread; fibers for scheduling); runtime type feedback → guarded specialization (shares Track T facts); macOS code memory (MAP_JIT, pthread_jit_write_protect_np, hardened-runtime allow-jit entitlement; dlopen path avoids W^X work); build flag so iOS/no-JIT targets compile it out and use AOT only. Deliverable: docs/internals/jit-design.md with a recommended backend and staged plan, plus latency/quality numbers from the probes.
J2. Independent review of the design.
J3. Prototype opt-in BENDER_JIT=<backend> on the recommended path: hot-function detection, emit C via the existing tools, compile, register, enter at next PC0/poll; differential tests vs interpreter; golden; full native.
J4. Measure warm-up and steady state on the five ported programs vs AOT and vs the interpreter; compare with Node/LuaJIT/SBCL from Track L.

## Ordering
L1 ports, N1, K1, T1, J1 run in parallel (read-only or untimed). Builds/probes stop before L2 timing. Then N2→N4; K2/K3, T2/T3, J2/J3 interleaved by priority after review.