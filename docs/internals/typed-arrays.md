# Typed float arrays in the AOT loop strips (Phase 1)

**AI-authored design, implementation, tests and measurements.** The user set
the goal (Julia parity on the vendored JuliaLang microbenchmarks), the phase
scope and the exactness constraints; the agent implemented the work described
here.

## What already existed

- `core/tvec` (`src/core/tvec.c`, `tvec_*.h`): fixed-size typed vectors with
  raw, 64-byte-aligned, GC-opaque storage. Kinds include `f64` and `f32`;
  constructors `double-array` / `float-array` (size, size + fill, or a copy of
  an array, tuple or tvec), `tvec/new`, `tvec/from`, `tvec/from-buffer`,
  `tvec/to-array`, `tvec/copy`, `tvec/slice`, marshal support, and generic
  `get` / `put` / `length` / `(v i)` interop. The VM has fast paths for
  `get`/`in`/`put` on tvecs (`src/core/vm_tvec.h`). Phase 1 reuses all of it
  as the typed float array value; no new value type was added.
- Opt-in native tvec lowering and "regions" in the frame executors
  (`BENDER_NATIVE_TVEC*`, `tools/native-tvec-*.ben`), all default-off.
- The general unboxed loop strip (`tools/native-loop-strip*.ben`): innermost
  loops with doubles in C locals, guarded element access on arrays/tuples,
  exits that publish the frame, exact chunked poll reservation.

## What Phase 1 adds

1. **Kind analysis** (`tools/native-typed-arrays.ben`). Per definition, a
   forward dataflow gives, before every PC, the slots that hold an f64 or f32
   tvec on every path. Sources: hints `:f64-array` / `:f32-array` (aliases
   `:double-array` / `:float-array`) in `:params` and `:returns`; calls to
   `double-array` / `float-array`; moves; calls between compiled definitions
   (an unhinted parameter takes the kind every known call site passes, a call
   result takes the callee's hinted or inferred return kind, through tail
   calls), iterated to a fixpoint. It is loaded only when a program has such a
   hint or constructor call (a gensym-free trigger,
   `tools/callgraph-typed-arrays.ben`), so other programs keep every emitted byte.
   The hints are valid callgraph hints but are not Tier-A ABI types (inference
   sees `:unknown`), so they never become panicking boundary contracts.
2. **Typed receivers** (`tools/native-loop-strip-typed.ben`). A strip receiver
   slot of known kind is guarded at strip entry (abstract type is
   `bender_tvec_type` and the element kind matches), then its data pointer and
   length are read once. A failed guard refuses the strip and the boxed code
   runs (wrong-typed arguments fall back, never panic). Per access the strip
   checks the key exactly as `tv_fast_index` does (number, exact integer,
   `0 <= key < length`), loads with the VM's NaN canonicalization and stores
   `x` (f64) or `(float)x` (f32). Any refusal exits before the op with the
   frame published, so the boxed op raises or returns nil exactly once.
3. **Vectorizable kernels** (`tools/native-loop-strip-vector.ben`). For a
   counted loop (`lt`/`ltim` header, `jmpno` exit, straight-line body,
   `addim iv iv 1`, `jmp`) whose accesses are all `key = iv` or
   `key = invariant + iv (+ immediates)` on typed receivers, the strip calls an
   outlined kernel at the start of an iteration for `m` whole iterations after
   checking once:
   - iv is an integer in `[-2^31, 2^31)`, not `-0.0`; every invariant base is
     an integer with magnitude `<= 2^40`, so every key the VM computes is the
     exact integer `base + t`; `m` iterations satisfy the loop bound;
   - **bounds hoisting**: every access range `[base, base + m)` is inside
     `[0, length)`; the kernel has no per-access check and no exit;
   - **aliasing**: no written receiver's byte range overlaps another
     receiver's accessed range; a receiver read and written in the body uses a
     single index expression (checked at compile time). On overlap the kernel
     is skipped and the guarded strip runs the iterations in order;
   - no receiver may hold foreign NaN bits (below), so loads are plain;
   - **polls**: `m <= cap - done` of the strip's current chunk; the `m` latch
     crossings are charged to it (`done += m`), so quantum polls, parks and
     interrupts land on exactly the same back edge as in the VM. When the
     `m`-th crossing is the chunk's last, the strip joins the scalar latch's
     chunk end (the quantum's final poll is performed there for real, with
     the frame published). Strips with a kernel reserve up to 4096 polls per
     chunk instead of 128.
   After the kernel every written local holds its last-iteration value (iv is
   `j0 + m`), lazy written-flags are set and telemetry counts `m` iterations.

### Exactness

The kernel performs the VM's IEEE operations in program order on C doubles.
It is compiled with `#pragma STDC FP_CONTRACT OFF` (and images are built with
`-ffp-contract=off -fno-fast-math`): no FMA (`fmla`/`fmadd` never appear), no
reassociation. Unlike the per-iteration strip it is not under
`#pragma clang fp exceptions(strict)`, which blocks vectorization; FP
exception flags are not observable to Bender programs and FPCR is checked to
be the default at strip entry (so subnormals are not flushed). Outside strict
mode clang may fold operations with constant operands in ways that change
NaN bits: `x*1`, `x/1`, `x-0` become `x` (a signalling NaN stays
signalling; the VM quiets it) and `x*-1`, `x/-1` become `-x` (a NaN's sign
flips; the VM's dynamic operand propagates the NaN unchanged). Every kernel
constant (immediates, `ldi`, `ldc`) therefore passes an empty
`__asm__("" : "+m"(k))` barrier once per call, outside the loop (AI-authored
review fix; `test/suite-native-typed-arrays.ben` covers it against the
interpreter). The boxed frame executor still folds such constants (a known
baseline issue, see `tools/native-divide.ben`), so the suite compares those
lines with the interpreter only. A loop-carried
value such as a dot-product sum is an in-order scalar recurrence; clang does
not vectorize it without reassociation, so reductions stay exact and scalar
(their element products may still vectorize). An opt-in reassociating FP
contract could relax this later.

f32 elements: the VM computes in double and rounds on store. For a single
operation on two f32 operands the double result rounded to float equals the
float operation (53 >= 2*24 + 2), and clang narrows such kernels to `.4s`
arithmetic itself; longer expressions (GEMM's `c + a*b`) stay widened to
double lanes (`fcvtl`, `fmul.2d`, `fadd.2d`, `fcvtn`), which is what the VM
computes.

Foreign NaN bits: `tv_try_load` boxes with `bender_wrap_number_safe`, which
canonicalizes NaNs whose bits 47..50 are set (the NaN-box tag space); f32
loads widen first (quieting signalling NaNs). Stores of Bender numbers never
create such bits, so `BenderTVec.foreign_nan` (`src/core/tvec_foreign.h`)
records whether a vector may hold them: raw byte constructors
(`tvec/from-buffer`, unmarshal) scan once, raw copies (`tvec/copy`, `slice`,
same-kind `convert`) inherit the flag, it is never cleared. Kernels require
every receiver clean; the per-iteration strip always canonicalizes.

NaN payload caveat: when both operands of one operation are NaNs with
different bits, AArch64 returns the first; C compilers may commute
commutative operations (the vector `fmul` by-element form does), in the VM's
own compiled C as well as in native code. The differential tests therefore
let NaNs meet only canonical NaNs.

### Not done in Phase 1

- The hint is checked per loop entry (strip entry), not at function entry;
  the cost is a few instructions per inner-loop execution, never per element.
- Outer loops of a nest (GEMM's i and k loops) stay in the boxed frame
  executor; only innermost loops are strips.
- Under the default timeslice quantum (`BENDER_QUANTUM_BUDGET` = 200 polls)
  a kernel run still ends every 200 back edges at the quantum's final poll.
  Since the follow-up below, an uncontested expiry no longer leaves the
  strip, but the refill decision and the next chunk's checks cost about
  20 ns per 200 iterations.

## In-place quantum refill in strips (AI-authored follow-up)

At the quantum's final latch poll the general loop strip
(`tools/native-loop-strip.ben`, `emit-expiry`) and the scalar strip
(`tools/native-scalar-strip.ben`) now call
`bender_native_quantum_refill(BENDER_NATIVE_QUANTUM_REFILL_VERSION)`
(`src/include/bender-native-poll.h`) instead of returning
`BENDER_NATIVE_INTERRUPT` straight away. The frame is already published
there, exactly as for that exit. A zero return (contested: a peer task, a
timer, a lane inbox, a due fairness poll, `auto_suspend`, nested fibers,
`BENDER_QUANTUM_REFILL=0`) exits as before. A non-zero return means the
runtime has applied the park/turn/resume bookkeeping; the strip then does
what the resumed executor would: it re-executes the latch `jmp` (executor
entry, tick and edge telemetry, and its poll, which debits the fresh budget;
a poll that trips again repeats the request) and starts the next chunk at the
header. The retire census build keeps the exit. Evidence: lane counters
(`:quantum-refills`, `:tasks-run`, `:wakes`), the deterministic work-profile
counters (native entries, ops) and all outputs, including contested
run-length logs at every quantum phase 0..300, are identical between the
strip image, the strip-disabled image and (outputs) the interpreter, with the
refill on and with `BENDER_QUANTUM_REFILL=0` (internal test hook). Since the
automatic quantum (`quantum-automatic.md`) a sole task never expires; the
fixture's `:io-armed` section (a pending pipe read beside one compute task)
is what exercises the in-place refill now.

## `math/fma` sites (AI-authored, Phase 2b)

A call of the core `math/fma` inside a strip region (`push3 x y z; ldc t K;
call d t`, entered only at the `push3`, `t` the destination or dead after
the call) is one fused op of the general strip and of vectorizable kernels:
`d = fma(x, y, z)` in C, i.e. the cfunction's own correctly rounded
operation, lowered by clang to `fmadd`/`fmla` on arm64. JOP_CALL's checks
(native-stack flag, no pending argument, three pushes within `maxstack`) and
its one quantum poll are performed at the `push3` against the chunk
reservation; a failure exits before the `push3` so the boxed code makes the
call itself. The strip checks at entry that the live constant is still the
core `math/fma`. A kernel charges `1 + sites` polls per iteration in bulk.
As the S4b direct calls, the strip skips JOP_CALL's GC check after the call
(nothing in a strip allocates; only collection timing can differ). Tests:
`test/suite-native-fma.ben`.

## Vectorization evidence

Apple clang, arm64, `-O2 -fno-fast-math -ffp-contract=off`; main loops of
the kernels generated for `test/fixtures/native-typed-arrays.ben` (no
`fmla`/`fmadd`/`fmls`/`fmsub` anywhere in the generated assembly):

- f64 element-wise `a[i] = b[i]*c + d[i]`: `fmul.2d v1, v1, v0[0]`,
  `fadd.2d v4, v1, v4` (four 2-lane groups per iteration, `ldp`/`stp q`).
- f64 GEMM i-k-j inner loop: `fmul.2d v16, v16, v1[0]`, `fadd.2d v5, v5, v7`.
- f32 single op `a[i] = b[i]*c[i]`: `fmul.4s v3, v3, v7`.
- f32 GEMM: `fcvtl v4.2d, v4.2s`, `fmul.2d`, `fadd.2d`, `fcvtn2 v6.4s, v7.2d`
  (double lanes, as the VM computes).
- dot product: `fmul.2d` for the products, then scalar in-order
  `fadd d0, d0, d1` for the sum.

## Measurements (2026-12-05, Apple Silicon, AI-run)

C reference: the same loops in C, `-O2 -ffp-contract=off`. Bender: AOT
`--native` images of a Bender-written benchmark with `:f64-array` hints.
Three alternating blocks; ranges shown.

| Kernel | C | Bender, default quantum | Bender, `BENDER_TIMESLICE=0` |
|---|---|---|---|
| axpy, 1e6 f64 | 0.250-0.291 ms | 0.559-0.573 ms | 0.279-0.281 ms |
| dot, 1e6 f64 | 0.857-0.886 ms | 1.126-1.143 ms | 0.872-1.029 ms |
| GEMM n=256 | 13.8-14.0 GFLOP/s | 2.55-2.56 | 5.84-6.31 |
| GEMM n=512 | 13.7-14.0 GFLOP/s | 3.00-3.22 | 6.17-8.80 |
| GEMM n=1000 | 13.1-13.6 GFLOP/s | 3.38-3.64 | 10.05-10.15 |

With the in-place refill (default quantum, same machine, three blocks,
AI-run; see the follow-up section): axpy 1e6 0.370-0.408 ms, dot 0.909-0.912
ms, GEMM n=1000 5.57-5.66 GFLOP/s (`BENDER_TIMESLICE=0`: 0.250-0.260 ms,
0.859-0.861 ms, 10.41-10.50; C: 0.249-0.251 ms, 0.857 ms, 13.3-13.6). In the
JuliaLang perf.ben image, iteration_pi_sum went from 5.21-5.33 ms to
4.43-4.48 ms and matrix_statistics from 201-203 ms to 196-199 ms; check lines
and print bytes are identical.

Interpreter (same tvec code, 1e6 axpy): 21.8 ms, versus 23.1 ms for the same
loop over boxed arrays.

Reading: without the quantum, element-wise loops are within 1.1x of C and the
dot product matches C (both are latency-bound in-order sums); GEMM reaches
75% of C at n=1000 and is limited at small n by the boxed outer loops and the
per-row strip entry (existing opt-in `BENDER_NATIVE_TVEC=1` lowering of the
outer `get` raises n=256 to about 8.9 GFLOP/s). With the default quantum
(200 polls) every strip parks every ~200 back edges, even with no peer task,
which costs about 50-80 ns per park and dominates: element-wise is 2.1x C.

## Next steps

1. Quantum cost for native strips: the in-place refill removed the exit and
   re-entry; what remains per 200 back edges is the refill predicate (several
   thread-local lookups) and the next chunk's guards. A time-based quantum
   would let vector kernels run whole rows.
2. Strip nests (two-level kernels) or native outer loops for typed arrays,
   and enabling the tvec access lowering for definitions with inferred kinds.
3. Phase 2: matrices over typed arrays (gram, matmul with tiling, power,
   trace), a lazy graph with map-eval, precompiled into libbender.
4. An explicit opt-in reassociating FP contract for reductions.
