# `linalg`: built-in dense linear algebra for Bender (design)

AI-authored design, written under user direction (2026-12-05). The user's decisions:

- **No external BLAS.** Every kernel is Bender's own C.
- **Reuse the user's `tensor` project.** That is `github.com/metacritical/tensor`; a local checkout is
  at `~/Development/tensor_rb`. Its storage, element-wise kernels, reductions and ANE bridge are
  MIT-licensed, and their notices are kept.
- **Add a Metal backend.**
- **Port the `matrix_statistics` and `matrix_multiply` rows** of the vendored Julia suite to
  `linalg`, so Bender does the same work as Julia's source.

## Implementation, Phase 2 part 1 (AI-authored, 2026-12-05)

This section records what was built. It was written by an AI agent under the
user's direction and binding rules (`docs/design-principles.md`); it
supersedes the C-kernel layout (§0, §3–§6) wherever they disagree. The
sections from "REVISED DIRECTION" on, and "Devices", "Multi-core CPU" and
"Portability" at the end, remain binding.

### Files

| File | Role |
|---|---|
| `src/linalg/device.ben` | Device table and `:auto` resolution (CPU only in this build). |
| `src/linalg/rng.ben` | The linalg random stream: 256 interleaved MRG32k3a lanes, uniforms, ziggurat normals. |
| `src/linalg/tensor.ben` | Tensor values, constructors, element access, the crossing counter, native attach. |
| `src/linalg/shape.ben` | Views (transpose, slice, reshape), copies, `cat`/`hcat`/`vcat`, `astype`, conversions. |
| `src/linalg/elementwise.ben` | Element-wise ops with broadcasting; `sum`, `mean`, `std`, `trace`, `dot`. |
| `src/linalg/gemm.ben` | GEMM kernels and driver, `gram`, matrix `pow`. |
| `src/linalg/graph.ben` | Lazy graphs, rewrites, `eval`. |
| `src/linalg/batch.ben` | Batched kernels (lanes = iterations). |
| `src/linalg/bprog.ben` | `map-eval`: graph -> register program, tiles, threads (Phase 2b). |
| `src/linalg/linalg.ben` | Wiring (late bindings, `stats`, the attach roots). |
| `src/core/linalg_rt.c` | The thin C bridge: `linalg/native-attach`, `linalg/cpu-info` (OS helpers). |
| `src/core/linalg_native_gen.c` | Generated: Tier-B executors for the core-image linalg functions. |
| `tools/linalg-native-gen.ben`, `tools/linalg-native-roots.ben` | Build-only generator and exact live-root adapter (`make linalg-native`). |
| `test/suite-linalg.ben`, `test/fixtures/linalg-diff.ben` | Differential tests. |

All tensor code is Bender. The C bridge holds no numeric kernel.

### Precompiled into libbender

1. `boot.ben` compiles `src/linalg/*.ben` into the core image (after the rest
   of boot.ben, in the order of `LINALG_SOURCES`), so `linalg/*` are core
   functions in every VM, interpreted or AOT.
2. `make linalg-native` (or the Meson `linalg-native` target) runs the
   AI-authored generator against the freshly built runtime. The tool follows
   a checked chain of existing function constants to the private linalg
   attachment roots and passes those exact function definitions to the
   shared Tier-B emitter. It does not recompile the linalg sources: their
   top-level form spans only locate existing typed-array hints. Call targets
   are selected only where the caller's live constants prove the same
   function object, including across source files. Unknown targets keep
   the VM fallback.
3. The checked-in `src/core/linalg_native_gen.c` has telemetry off, private
   identifiers prefixed `la`, and no AOT image installer. Setup, debug-only
   work, and small drivers excluded by the linalg generator stay interpreted.
   The normal build consumes the checked-in file without running the generator.
   It is appended at the end of the amalgamation or compiled separately in
   `BENDER_NO_AMALG` builds, and is inert when the native tier is disabled.
   Default Make builds enable that tier in `build/libbender.a`, not in the
   CLI/ordinary AOT VM; `NATIVE_EXECUTORS=1` enables it there too.
4. On first use per VM, `linalg/native-attach` tries the linked descriptors
   through the unchanged `bender_native_register` validator. The bytecode,
   frame shape, constant count, and primitive constant bits must match; opaque
   constants are loaded live. A mismatch leaves the function interpreted.
   `make test-linalg-native-fresh` checks identical regeneration with hostile
   emitter settings; `make test-linalg-native-identity` checks every linked
   descriptor against the actual image and refuses word/count mutants.

`test/suite-linalg.ben` checks that the interpreter and AOT images still
produce identical output bits.

### Evaluation contract (exact)

- Element-wise ops: one IEEE operation per element, as the VM computes it
  (f32 results rounded by the store, as the VM does).
- `matmul`: every `C[i,j]` is the left fold over `k = 0, 1, …` of
  `acc + A[i,k]*B[k,j]` starting from `+0.0`, for f64 and f32 (f32 rounds the
  accumulator at every step, as an f32 store does). This is exactly a naive
  Bender triple loop, so results are VM-exact and independent of blocking
  and thread count. No FMA, no reassociation: speed comes from loop
  structure (vector lanes span different `C[i,j]`).
- `gram` and squares of symmetric matrices compute the upper triangle and
  mirror it; `C[j,i]` has the same products in the same order as `C[i,j]`,
  so this is exact. A result's `:symmetric` flag is only a hint (its storage
  stays writable through `set-at!`, views and tvec puts): a square, `pow` or
  fused trace checks the values (`a[i,j] = a[j,i]`, O(n²)) before using it.
- `pow`: binary powering, right to left (squares of the base; products into
  the result in increasing bit order).
- `sum`: below 4096 elements, left to right from `-0.0` (the identity, so a
  sum of `-0.0`s is `-0.0`); from 4096 on, the elements are cut into blocks
  of 65536; each block is summed with 256 lanes (lane `l` adds elements
  `l, l+256, …` of the block in order, from `-0.0`) and then the fixed
  pairwise tree over the lanes (`acc[l] += acc[l+h]`, h = 128, 64, …, 1); the
  block sums are added left to right from `-0.0`. `mean = sum/n`;
  `std` is the sample deviation (n − 1, as Julia): `sqrt(sum((x-mean)^2)/(n-1))`
  in the same order; `dot = sum(x .* y)`; `trace` is a left-to-right sum of
  the diagonal from `-0.0`.
- Opt-in FMA mode (`:fp :fma`, Phase 2b; `:fp :exact` stays the default):
  see "Evaluation contract (:fp :fma)" below.

### Kernels (`gemm.ben`)

- Loop structure i-k-j with register blocking: a pass handles 4 rows of C and
  4 values of k; the 16 `A` values live in locals and the innermost loop runs
  over j (`la-k44`). The AOT compiler turns that loop into an outlined C
  kernel over raw `double*` that clang vectorizes to NEON (`fmul.2d`,
  `fadd.2d`; no `fmla`). Edge kernels: 1 row × 4 k (`la-k14`), 1 × 1 (`la-k11`);
  f32: 4 rows × 1 k with a store every k (`la-k41s`, `la-k11s`).
- Cache blocking: the j range is cut into `NC` columns (4 rows of B and C
  in half of L1) and k into `KC` (a KC × NC panel of B in a quarter of L2),
  from `linalg/cpu-info` (sysctl on macOS, sysconf/sysfs on Linux,
  `GetLogicalProcessorInformation` on Windows).
- Packing: row-major operands are used in place (i-k-j reads rows of B);
  strided views are copied row-major first (`contiguous`). A transposed
  left operand is read in place (the gram case).
- Small matrices take the same path; for many small products per call use
  `map-eval`, whose batched kernels run the iteration index innermost.

### Compiler support added for these kernels

`tools/native-loop-strip-vector.ben` (vectorizable kernels):
- a written typed array may be accessed through several index expressions
  (rows of one matrix) when their element ranges `[base, base+m)` are
  pairwise disjoint, checked at run time (else the scalar strip runs);
- key offsets loaded by `ldi` (immediates too wide for `addim`, e.g.
  `(+ l 256)`) are folded into the affine key.

`tools/native-loop-strip-plan.ben` (general strips): a slot whose type
differs on the paths into a join (a register reused for a boolean and a
number) no longer refuses the strip when the slot is dead there
(whole-definition liveness); it is then never read and not published at
exits (the VM never reads it before writing it).

### Threads (`src/core/linalg_pool.c`)

- A persistent pool of worker threads (one per performance core, from
  `linalg/cpu-info`), created on the first parallel call. Each worker owns a
  Bender VM of its own (`bender_init` plus the core image, quantum off: a
  private compute VM) and runs Bender code: the same linalg functions, bound
  to the same precompiled executors.
- `(linalg/parallel entry tasks threads)` (internal) runs `(entry ;task)` for
  every task tuple on at most `threads` workers and returns when all are done.
  Task arguments are numbers and f64/f32 tvecs; a tvec reaches the worker as a
  borrowed view of the caller's storage (`bender_tvec_borrow`: no block, so
  the worker's GC never frees it), detached (length 0) before the task is
  reported done. Workers never touch the caller's heap.
- GC safety: the calling fiber stays inside that one C call until every task
  has finished, so the caller's storage cannot move or die and its GC cannot
  run meanwhile. The pool serves one call at a time; a call from another VM
  while it is busy, or from a worker, returns false and the caller runs the
  tasks itself (same results).
- Determinism: tasks get disjoint output ranges and each element is computed
  by exactly one task with the single-thread code, so results are
  bit-identical for every thread count (tested for 1..8 threads).
- Users: matmul (row chunks of C, about four per thread, taken in order),
  element-wise ops from 2^20 elements (chunks), sums from 32 blocks of 65536
  elements (blocks summed per task, then added left to right).
- Thread count is automatic: one thread below ~3e7 flops, else the
  performance cores (at most one per 16 rows). `:threads n` caps it per call
  (`linalg/matmul a b :threads 1`).
- `BENDER_NUM_THREADS=n` (a positive integer, read once per process; same
  role as `OMP_NUM_THREADS`, a resource cap and not an optimisation switch)
  caps the automatic core count used by every automatic fan-out (matmul,
  element-wise ops, sums, `map-eval`). Unset means automatic as before; an
  invalid value is ignored. An explicit `:threads n` is the caller's own
  request and still applies (limited by the performance cores, not by the
  variable). `(linalg/threads)` reports the automatic cap. The benchmark
  panel sets `BENDER_NUM_THREADS=1` so Bender is single-threaded like the
  other languages. Results are bit-identical for every thread count.
- Portability: pthreads and `pthread_once` on POSIX; Win32 threads,
  critical sections, condition variables and `InitOnceExecuteOnce` on
  Windows. No OpenMP.

### RNG

`(linalg/rng seed)` is 256 interleaved MRG32k3a generators (L'Ecuyer 1999):
number `k` of the stream is output `k div 256` of lane `k mod 256`, so one
block is one branch-free, vectorized step of every lane; every lane yields
the classic MRG32k3a sequence (tested against a scalar reference).
Uniforms are in (0,1) with MRG32k3a's 32-bit resolution. Normals use
Doornik's ZIGNOR ziggurat (128 layers): attempt `i` uses primary uniforms
`2i` and `2i+1`; ~98.8% pass the rectangle test in a call-free strip, the
rest continue exactly as ZIGNOR (wedge/tail tests, restarts) with uniforms
from the stream's auxiliary lanes. The sequence is a pure function of the
stream state, however draws are split into calls.

### Graphs, eval, map-eval

Inside `(linalg/graph f)` (or a function passed to `map-eval`),
constructors return nodes and every op on a node returns a node
(`{:op :args :attrs :shape :dtype :id}`: plain data, ready for a vjp table
for reverse-mode autodiff). `eval` evaluates on demand with memoization;
RNG nodes draw first, in creation order. Rewrites (exact): `(transpose X)*X`
reads X in place (gram); `trace(X*Y)` never forms `X*Y`; `trace(pow(X,2^k))`
becomes `trace(H*H)` with `H = pow(X, 2^(k-1))`. `map-eval` evaluates all n
iterations at once when every node has a batched kernel (iteration index
innermost: element e of iteration b at `e*n + b`), else loops over `eval`;
iteration b is bit-identical to the b-th of n consecutive evals. One
`map-eval` call is one crossing (`linalg/stats`).

### Measurements (2026-12-05, Apple M2 Pro, AI-run)

GEMM, `linalg/matmul` on `rand(n,n)` f64 operands, best of 7, interpreter
with the precompiled kernels (AOT images call the same code):

| n | 1 thread | 2 | 4 | 8 | automatic |
|---|---|---|---|---|---|
| 256 | 12.6–14.2 GFLOP/s | 25.0 | 44.8 | 78.8 | 72.8 |
| 512 | 18.2–18.3 | 35.9 | 68.4 | 122.6 | 127.0 |
| 1000 | 21.3–21.5 | 41.5 | 78.5 | 152.4 | 151.2 |

For context (measured earlier on this host, not linked): Julia's
single-thread BLAS 46.7 / 51.5 / 52.5 GFLOP/s at 256 / 512 / 1000 (it uses
FMA); naive loops: Julia 13.8, Bender's Phase 1 kernel 11.3 GFLOP/s at
n = 1000. The exact kernels issue a separate `fmul.2d` and `fadd.2d` per
product (no `fmla`, verified in the disassembly of all 27 vector kernels),
so their ceiling is about half of an FMA kernel's; single-thread they reach
about 77% of that no-FMA peak (~28 GFLOP/s at 3.5 GHz) at n = 1000.

`bench/micro/upstream/bender/perf.ben` as an AOT `--native` image (built as
in the earlier tasks), 5 alternating blocks, 400 ms busy spin before each
run, medians (ranges in brackets):

| Row | master (FFI/BLAS, loops) | linalg, automatic threads | linalg, matmul `:threads 1` | Julia (this host) |
|---|---|---|---|---|
| matrix_statistics | 166.7 ms [165.5–168.2] (loops) | 5.68 [5.44–5.87] | 5.64 [5.52–5.81] | ≈3.1 ms |
| matrix_multiply | 59.9 [59.3–60.6] (Accelerate via FFI) | 21.1 [20.2–23.6] | 103.9 [101.4–106.6] | ≈39 ms single-thread |
| matrix_statistics_loops | — | 167.9 [163.6–168.4] | 167.6 [167.2–167.9] | — |

`matrix_statistics` runs single-threaded either way (map-eval is not
threaded yet); the single-thread `matrix_multiply` column is a scratch copy
of the port with `:threads 1` (the committed port uses the automatic
default, as Julia's source does). The other six rows are unchanged within
noise, and their check values and print bytes are identical to master.

### Not done yet (Phase 2 part 1)

- The opt-in FMA contract (`:fp :fma`): done in Phase 2b (below).
- Metal, MPS, ANE and CUDA backends (only the device table and `:auto`
  exist); x86 SIMD dispatch (the kernels are plain C that compilers
  vectorize, so x86 gets SSE2/AVX through the compiler only).
- Reverse-mode autodiff (nodes are ready for a vjp table).
- Batched (`map-eval`) kernels cover rand/randn, transpose (2-D), cat,
  matmul/gram/pow/trace, element-wise ops on equal shapes and
  sum/mean/std/dot; other graphs fall back to repeated `eval` (same bits).
- f32 GEMM stores after every k (exact) and is therefore slower than f64;
  f32 element-wise ops use the general (unvectorized) strip.
- Reductions along an axis (threads for map-eval: done in Phase 2b).
- The AOT same-file-macro issue found on the way (a macro defined and used in
  one file compiles to a plain call in plain AOT images) is pre-existing and
  not fixed here; linalg sources use no macros.

## Phase 2b (AI-authored, 2026-12-05): FMA mode, faster kernels, threaded map-eval

Written by an AI agent under the user's direction; it extends the Phase 2
part 1 section above and supersedes it where they disagree.

### Evaluation contract (`:fp :fma`)

`:fp` is an in-code argument with the default `:exact`; `:fma` is opt-in, per
call (`(linalg/matmul a b :fp :fma)`, `gram`, `pow`, `dot`) or per graph
(`(linalg/eval g :fp :fma)`, `(linalg/map-eval g n :fp :fma)`; a node's own
`:fp` wins). It is deterministic: fixed order, identical bits for every
blocking, tiling and thread count, and interpreter = AOT image.

- `matmul`, `gram`, every product of `pow`, and fused traces: `C[i,j]` is the
  left fold over `k = 0, 1, ...` of `acc = (math/fma A[i,k] B[k,j] acc)` from
  `+0.0`, i.e. a naive triple loop with one fused multiply-add (one
  rounding) per k. Symmetric products (gram, squares of symmetric values)
  still compute one triangle: `fma` is commutative in its two factors, so
  `C[j,i]` has the same terms in the same order.
- `dot` (f64): the sum order of `sum` with each product fused into its
  accumulator: below 4096 elements `s = fma(x_k, y_k, s)` from `-0.0`; from
  4096 on, lane `l` of each 65536-element block accumulates
  `fma(x, y, acc[l])` from `-0.0`, then the same pairwise lane tree and the
  block sums left to right.
- f32: an f32 product is exact in f64, so `fma` equals `a*b + acc` there and
  `:fma` gives the `:exact` bits (same kernels). A `dot` of f32 operands is
  `:exact`.
- `(math/fma x y z)` is the IEEE fused multiply-add (C99 `fma`, correctly
  rounded), a core math function usable anywhere.

### `math/fma` in compiled code

The AOT loop strips treat a call site of the core `math/fma`
(`push3 x y z; ldc t K; call d t`) as one fused op (tools/native-loop-strip-plan.ben
`fma-site`). The general strip keeps JOP_CALL's semantics: at the `push3` it
checks the native-stack flag, no pending argument and room for three pushes,
and charges the call's one poll against the chunk reservation; any failure
exits before the `push3` and the boxed code performs the call. The live
constant is checked to be `math/fma` at entry. Vectorizable kernels admit
such sites and charge `1 + sites` polls per iteration in bulk; a strip with
only fma sites continues a chunk while a whole further iteration fits.
The emitted operation is C `fma()`, which clang/GCC lower to one fused
instruction where the target has it (arm64 always; x86 with FMA3 enabled at
compile time) and to libm `fma` otherwise, so every path computes the same
correctly rounded value. As with `*` and `+`, two NaN operands with
different payloads propagate in the order the C compiler picks. Boxed
executors call `math/fma` directly (`bender_native_pure_math_cfun` arity 3);
Tier-A kernels call C `fma`.

Assembly of the `la-k44f` vector kernel (arm64, `build/bender`):

```
fmla.2d v28, v27, v1[0]
fmla.2d v28, v26, v2[0]
fmla.2d v28, v30, v3[0]
fmla.2d v28, v25, v4[0]
str     q28, [x12, x17]
```

against the exact `la-k44`: `fmul.2d v27, v26, v1[0]; fadd.2d v25, v25, v27; ...`.

### Kernels and generator settings

- `la-k44f`, `la-k14f`, `la-k11f` are `la-k44`/`la-k14`/`la-k11` with fused
  steps (4 rows of C x 4 k per pass, j innermost). Measured alternatives on
  this host (kernel alone, n = 960): 4x4 37.9 GFLOP/s, 4x3 35.3, 3x4 34.7,
  8x2 29.1, 4x8 / 8x4 lower (the 32 A values spill); clang interleave 2
  adds about 4%.
- The generator (tools/linalg-native-gen.ben) emits the linked executors with
  two settings of its own (not user flags): `BENDER_NATIVE_TVEC=1` (boxed
  executor code reads and writes tvec elements inline; before, every read of
  an A value in the per-k driver left the executor, about 1 us per k step)
  and `BENDER_NATIVE_CONT_STATIC=1` (new: native-to-native continuation at
  every statically resolved executor-to-executor call;
  tools/callgraph-executors.ben). The shared tvec helpers it embeds are
  renamed with the `la` prefix, as core sources define them too.

### map-eval (bprog.ben)

A batchable graph is compiled once per call into a register program (a
flat f64 tvec of 16-field instructions over batched registers, plus a tvec
of constants). Transposes are strided views (never copied unless an op needs
the plain value); gram and squares of symmetric values are computed
mirror-free (upper triangle; readers map `(i,k)` with `i > k` to `(k,i)`;
a `MIRROR` op completes one only when an output or element-wise op needs
it). All RNG draws happen first on the caller, in the sequential order. The
program runs over tiles of 512 iterations with its registers allocated once
and reused; with several threads each pool worker runs it on a disjoint
iteration range (`linalg/bprog-task`; automatic above the usual work
threshold, `:threads n` caps it). Every lane performs the single eval's
operations in order, so results are bit-identical for every tile size and
thread count (tested 1, 2, 3, 4, 8 threads and automatic).

### Measurements (2026-12-05, Apple M2 Pro, AI-run)

GEMM `linalg/matmul` on `rand(n,n)` f64, best of 5, interpreter with the
precompiled kernels:

| n | exact 1 thread | exact auto | fma 1 thread | fma auto |
|---|---|---|---|---|
| 256 | 20.3 GFLOP/s (was 12.6-14.2) | 76.6 | 26.0 | 113.4 |
| 512 | 22.1 (was 18.2) | 126.7 | 31.6 | 194.7 |
| 1000 | 23.7 (was 21.4) | 167.4 | 38.9 | 259.1 |

Julia's single-thread OpenBLAS: 46.7 / 51.5 / 52.5.

`perf.ben` AOT `--native` images, 5 alternating blocks after a 400 ms spin,
medians [ranges], ms. The port is unchanged (`:exact`, automatic threads);
the other columns are scratch copies with `:fp :fma` and/or `:threads 1`
on both rows:

| Row | exact, auto | fma, auto | exact, 1 thread | fma, 1 thread | Julia |
|---|---|---|---|---|---|
| matrix_statistics | 2.81 [2.75-3.09] (was 5.68) | 2.77 [2.69-2.80] | 4.58 [4.48-4.73] (was 5.64) | 4.67 [4.45-5.20] | ~3.1 (1 thread) |
| matrix_multiply | 20.28 [19.42-20.93] | 15.64 [15.37-16.09] | 91.49 [89.33-92.45] (was 103.9) | 61.48 [58.67-61.92] | ~39 (1 thread) |

`matrix_multiply` includes drawing the two 1000x1000 uniform matrices.
Single-thread `matrix_statistics` profile: batched GEMM kernels ~25%, RNG
(normals) ~25%, register clears ~8%, the rest driver and call overhead.

### Not done yet (Phase 2b)

- A register-resident micro-kernel (C tile in registers across k, packed A
  and B panels). The j-innermost kernels plateau near 38-40 GFLOP/s with
  FMA (C rows are loaded and stored every 4 k; 32 A values spill); BLAS-class
  speed needs a k-innermost kernel, which needs strided (non-unit,
  loop-variant) keys in vectorizable strips.
- Executor-to-executor calls and strip entries cost ~0.1-0.3 us each, which
  dominates small batched products; the RNG's normals (~11 ns each) are a
  quarter of single-thread `matrix_statistics`.
- x86: the strips are emitted for arm64 only (GCC or clang since the
  AI-authored GCC parity fix; before it, clang only; GCC gets clang's strict
  FP through `optimize("trapping-math", "signaling-nans")`). User CFLAGS
  `-fno-signed-zeros`, `-fassociative-math` or `-freciprocal-math` break
  exactness (strips and boxed code alike) and cannot be detected portably
  (clang defines no macro for them), so they are not guarded; FMA3
  dispatch on x86 therefore has no compiled path yet beyond C `fma()`.

## REVISED DIRECTION (user decision, 2026-12-05): `linalg` is written in Bender

This section supersedes §0 and the C-kernel layout in §6. §0 is kept as the record of the earlier
reasoning.

The user's point: if `linalg` is Bender code, compiled AOT (or precompiled), there are no
conversions at a C/Bender boundary. Three findings make this workable:

1. **Exact and fast are compatible.** Order the GEMM loops i, then k, then j (innermost). Each
   `C[i,j]` then keeps the scalar loop's k summation order, and the SIMD lanes span distinct
   outputs. So clang can vectorize the AOT-emitted C with no change in rounding. Tiling and
   packing are loop structure and copies, which Bender can express.
   - Without FMA, peak throughput is about half that of a fused kernel.
   - An explicit, opt-in FP-contract scope (`(with-fp :contract ...)`) can allow FMA later, as
     `linalg`'s documented contract.
2. **No JIT is needed.** `linalg.ben` is precompiled by Bender's own AOT compiler when Bender is
   built, and linked into `libbender`. The interpreter calls the compiled code. AOT programs compile
   it together with user code, so whole-program fusion crosses the library boundary.
3. **The work lands in the compiler and helps all numeric code.** The compiler needs:
   - typed float64/float32 arrays (raw storage, no per-element type check or unboxing);
   - bounds checks hoisted out of loops (proved once per loop);
   - vectorizable unboxed loop strips over typed arrays (chunked exact polls stay).

**What stays outside Bender:**

- Metal compute shaders (MSL; Bender may generate them later);
- the ANE bridge to Apple's private API;
- a minimal thread-pool primitive.

**Revised order of work:**

1. Typed float arrays, hoisted bounds checks and vectorizable strips. Validate with a GEMM and a dot
   product written in Bender, and check that clang emits NEON.
2. `linalg.ben`: matrices over typed arrays; `gram`, `matmul`, `power`, `trace` and statistics; the
   lazy graph and `map-eval`.
3. Precompile `linalg.ben` into `libbender` at build time.
4. Port `matrix_statistics` and `matrix_multiply`; keep `matrix_statistics_loops`.
5. The opt-in FMA scope, Metal (MSL), the ANE bridge, and threads.

The boundary-cost rules in §0.1 still apply. With Bender-written kernels they hold by
construction: the only C/Bender crossings left are the GPU and ANE bridges, and each of those is
one call per evaluated graph.

## 0. Why C kernels, and what is written in Bender (superseded; kept for the record)

The user asked why `linalg` is written in C and not in Bender. Four reasons put the hot kernels in
C for now:

1. **No JIT.** Interpreted Bender runs at interpreter speed, so a GEMM written in Bender is only
   fast in AOT images. A 1000×1000 product is 2×10⁹ multiply-adds: seconds to minutes when
   interpreted, ~20–50 ms as a C kernel. With C kernels, the REPL, scripts and `eval` are fast too.
2. **The contract is different.** Compiled Bender code is VM-exact: no FMA, no reassociation.
   GEMM's speed comes from FMA and from reordering sums across SIMD lanes and tiles. That needs the
   separate, declared `linalg` floating-point contract (§2), which Bender source cannot express yet.
3. **Missing primitives.** Bender has no SIMD vector types and no typed float arrays with alignment
   control. It has no prefetch, and no shared-memory OS threads outside the GC and fiber model.
4. **Precedent.** Julia's dense float GEMM is OpenBLAS. A pure-language GEMM matching it
   (Octavian.jl) depends on LLVM SIMD types and LoopVectorization.

Bender still owns the intelligence:

- **The generator is Bender.** `tools/linalg-kernelgen.ben` decides tiling, packing order,
  register-block shapes and autotuning, and emits the C, as BLIS, Exo and Halide do.
- **High-level operations are a Bender module.** Matrix power, statistics, concatenation,
  dispatch and the API call a thin C primitive layer: GEMM, micro-kernels, packing, the thread
  pool and element-wise loops.

**Roadmap.** As Bender gains typed float arrays, SIMD vector types and an explicit relaxed-FP
region (`(with-fp :contract ...)`), the generator will emit Bender source. The AOT compiler then
lowers that to the same SIMD C. The interpreter keeps calling the precompiled kernels.

## 0.1 Boundary cost (a hard requirement from the user)

Crossing between Bender and C must be rare. Each crossing costs argument checks, boxing and
dispatch; per-element conversion costs more than the arithmetic itself. Targets: one or two native
calls per user-level expression, and zero per element.

1. **No `ffi/`.** All `linalg` entry points are native core functions (`BenderReg`), like
   `math/*` and `buffer/*`. The `matrix_multiply` row's FFI call to Accelerate is removed.
2. **Opaque matrices.** A matrix is an abstract value holding raw float storage. Elements stay
   unboxed from creation (`randn`, `zeros`, `from-buffer`) to the final scalar reduction. Only
   scalars, or explicit `to-array`/`to-buffer` conversions, cross the boundary.
3. **Lazy expression graphs.** Products, transposes, powers, concatenations and reductions build a
   small graph without computing it. One call evaluates the whole graph in C: `linalg/eval`, or the
   first access to a result. Evaluation fuses:
   - a transpose into the product (`AᵀA` becomes a `gram` kernel; no transposed copy);
   - a power into repeated squaring;
   - `trace(X·Y)` into a single pass that never builds the full product.
4. **Batched evaluation.** `linalg/map-eval graph n` runs one graph over n iterations inside C,
   with RNG nodes drawing from a stream held in C, and returns the results as one native vector.
   It is a general API: the graph is whatever the user built, and nothing in it is specific to a
   benchmark.
5. **AOT fusion (later).** With the whole program in view, the AOT compiler may fuse straight-line
   `linalg` calls on non-escaping values into one generated C function.
6. **Gate.** Count native calls per iteration with a debug counter; the `matrix_statistics` port
   must make O(1) calls in total when it uses `map-eval`.

## 1. Scope

**Values.** A matrix value holds:

- a dtype: float64, float32, or float16 (storage only);
- a shape (rows × cols, plus an N-d extension later);
- strides;
- a reference-counted buffer allocated from the Bender GC heap. Small matrices are inline.

**Operations, the first set.** These are what the two rows need, plus the obvious neighbours:

| Group | Operations |
|---|---|
| Construction | `zeros`, `ones`, `fill`, from array/buffer, `randn`/`rand` with a Bender RNG |
| Shape | transpose (a stride view), `hcat`, `vcat`, `reshape`, slices |
| Products | `matmul` (GEMM), matrix power by squaring, `gram` (`AᵀA`, SYRK-shaped), dot product |
| Element-wise | add, sub, mul, scale |
| Reductions | `sum`, `trace`, `mean`, `std` (sample, Bessel-corrected, as in Julia) |

**Operators.** `*` on two matrices means GEMM. Scalar loops written by users are never
rewritten: they stay VM-exact.

## 2. Semantics and determinism

- The `linalg` contract is IEEE arithmetic with the module's *defined* order of evaluation. It is
  not the order of a naive triple loop.
  - FMA is used, so each product-sum is rounded once.
  - Results are **bit-reproducible**: for every output element, the k-summation order is fixed by
    the block sizes chosen at build time.
  - Each output block is owned by exactly one thread. So results do not depend on the thread
    count, and are the same from run to run.
- The interpreter and the AOT image call the same C kernels, so they agree bit for bit.
- The benchmark check values for the two ported rows are regenerated from the same kernels. The
  change of summation order is stated in the receipt.
- NaN, ±inf and −0.0 propagate as IEEE requires. Reductions use a fixed pairwise order.

## 3. GEMM: BLIS-style

The structure follows the BLIS loop nest:

- **Cache tiling.** The loop order is jc (`NC` columns of B, sized to the shared cache), then pc
  (`KC` panel depth, sized to L2), then ic (`MC` rows of A, sized to L2), then jr, then ir (the
  micro-tile).
  - Block sizes come from the cache sizes, which are read at startup (`sysctlbyname` on Darwin;
    sysfs or `cpuid` elsewhere).
  - The generator then refines them per target with a small autotune at build time.
- **Packing.** Each A block is packed into MR-row micro-panels, and each B panel into NR-column
  micro-panels. The buffers are contiguous, 64-byte aligned, and in the exact order the micro-kernel
  reads them. They are per thread and reused across calls.
- **Micro-kernel.** An MR×NR accumulator tile lives entirely in vector registers.
  - On arm64 NEON (32 × 128-bit registers), the float64 starting point is MR=8, NR=6: 24 registers
    of accumulators, plus A and B operand registers.
  - For float32 the starting point is 8×12 or 16×6.
  - The inner loop over k is fully unrolled by a small factor. It uses `fmla` by element, with a
    software prefetch of the next panels.
- **Edges.** A masked or scalar tail kernel handles partial tiles. There is no padding of user
  data.
- **Threads.** A small persistent pthread pool belongs to the module, not to Bender fibers.
  - Work is split over jc and ic blocks of C, so writes are disjoint: no locks, atomics or false
    sharing, because C tiles are cache-line aligned in the packing order.
  - Threading starts above a FLOP threshold. The default thread count is the number of
    performance cores. `BENDER_LINALG_THREADS` overrides it.
  - The scheduler and the GC see a GEMM call as one C call. It runs without allocating from the
    Bender heap and holds no Bender values across threads.
- **Small matrices.** Below a size threshold, direct register-blocked kernels skip packing.
  Examples are the 20×20 and 10×10 matrices of `matrix_statistics`. For n ≤ 8 there are fully
  unrolled fixed-size kernels. For those rows, per-call overhead and allocation dominate, not FLOPs.
  So matrix values with at most 64 elements are inline, and `gram`, power and trace avoid
  temporaries.

## 4. The kernel generator (AOT, not JIT)

Bender's parity rule is no JIT. So kernels are generated as C at build time.

- `tools/linalg-kernelgen.ben` emits the micro-kernels, the packing routines and the small fixed
  kernels for a target ISA. It is parameterised by MR, NR, unroll, dtype and prefetch distance.
  - arm64 NEON uses intrinsics from `<arm_neon.h>`.
  - x86 AVX2 and AVX-512 come later.
  - There is a portable C fallback, which uses clang vector extensions.
- `make linalg-tune` builds a few candidate shapes and times them on the machine. It writes the
  winner to a checked-in table per target, so builds are reproducible.
- Only the micro-kernel is ISA-specific. A new architecture is a new generator target, not
  hand-written assembly.

## 5. Accelerator backends (opt-in, float32/float16)

- **Metal.** These are our own compute shaders: tiled GEMM in threadgroup memory, element-wise
  operations and reductions. They are float32 only, because Apple GPUs have no float64. The device
  and pipeline cache are created lazily. Matrices move through shared-storage `MTLBuffer`s, with no
  copy on Apple Silicon. Selected with `:backend :metal`.
- **ANE.** This is the bridge from `tensor` (`tensor_ane.m`). It uses Apple's private Neural Engine
  API: float32 inputs, float16 compute. It is explicit, never used automatically, and refused when
  the private runtime is unavailable.
- **Default.** The CPU kernels. No backend is chosen behind the user's back for float64 work.

## 6. Module layout (AGENTS.md: own modules, ≤500 lines each)

| File(s) | Role |
|---|---|
| `src/core/linalg.c` / `.h` | Values, allocation, dispatch, Bender bindings (`linalg/…`) |
| `src/core/linalg_ops.c` | Element-wise operations, reductions, shape operations |
| `src/core/linalg_gemm.c` | The BLIS loop nest, packing, thread pool |
| `src/core/linalg_kernels_<isa>.c` | Generated micro-kernels and small kernels |
| `src/core/linalg_metal.m` | Metal backend (macOS builds only) |
| `src/core/linalg_ane.m` | ANE bridge from `tensor` (macOS builds only) |
| `tools/linalg-kernelgen.ben` | Kernel generator |

Each file is wired through the Makefile, `meson.build`, the amalgamation list and the installed
tools. Objective-C files are compiled only on macOS, behind a feature flag.

## 7. Verification

- **Unit and differential tests** compare against a reference implementation in Bender (naive
  loops) with a tolerance. They cover:
  - shapes 1..300, including primes;
  - transposed and strided views;
  - NaN/inf/−0.0 propagation;
  - float32 and float64;
  - 1..N threads.
- **Bit-exactness checks:**
  - across thread counts;
  - between the interpreter and AOT;
  - between runs.
- **Performance gates:**
  - GEMM GFLOP/s at 256/512/1000/2000 against the machine's peak. For context only, also against
    Accelerate and OpenBLAS (they are not linked into Bender).
  - The two ported rows against Julia.
- **Sanitizers** (ASan/UBSan) on the CPU paths, and an independent strong-tier review of the
  GEMM, the threading and the generator.

## 8. Benchmark ports

- **`matrix_statistics`** mirrors Julia exactly:
  - four 5×5 `randn` matrices a, b, c, d;
  - `P = [a b c d]` and `Q = [a b; c d]`;
  - `v[i] = tr((PᵀP)^4)` and `w[i] = tr((QᵀQ)^4)`;
  - both ratios `std/mean` are returned.

  The current scalar-loop port is kept as a separate row (`matrix_statistics_loops`) to track the
  compiler.
- **`matrix_multiply`**: `rand(1000,1000) * rand(1000,1000)` with `linalg`, replacing the
  Accelerate/OpenBLAS FFI call.

## 9. Order of work

1. Values, element-wise operations, reductions and shape operations, plus the
   `matrix_statistics` port (small kernels).
2. The GEMM loop nest, packing, the generator and the NEON micro-kernel, then threads, plus the
   `matrix_multiply` port.
3. The Metal backend.
4. The ANE bridge.
5. x86 generator targets.


## Devices (user direction, 2026-12-05)

The user wants Metal, MPS, ANE and eventually CUDA support. Device choice is automatic by default,
and selectable in code, as in CUDA or PyTorch. It is **not** an environment flag.

- **Device is a property of the data:**
  `(linalg/randn m n :dtype :f32 :device :metal)`, with `:device` one of
  `:cpu | :metal | :mps | :ane | :cuda | :auto` (default `:auto`). `(linalg/to x :cuda)` transfers
  explicitly.
- **`:auto` policy** decides by dtype, size and where the data already lives:
  - small or float64 work stays on the CPU (Apple GPUs and the ANE have no float64);
  - large float32 or float16 work goes to Metal, or MPS;
  - Neural Engine-shaped float16 work goes to the ANE when available.

  Data stays resident on its device. A lazy graph or `map-eval` is dispatched to one device in a
  single call.
- **One internal backend interface:** alloc, free, copy-in, copy-out, gemm, element-wise ops,
  reductions, and sync.
  - **CPU:** Bender kernels (the Phase 2 core); threads later.
  - **Metal:** own MSL compute shaders (tiled GEMM in threadgroup memory).
  - **MPS:** Apple Metal Performance Shaders, as an option the user asked for. The "no BLAS" rule
    applies to the CPU path.
  - **ANE:** the bridge from the user's `tensor` project (`~/Development/tensor_rb/tensor_ane.m`):
    float16, private API, opt-in or auto for suitable shapes.
  - **CUDA:** interface and stub now. Implement and test later on the user's separate CUDA machine,
    either with own kernels or with cuBLAS as an option. CUDA supports float64, though consumer
    cards run it slower.
- **Precision contract per device:** deterministic per device and dtype; GPU and ANE results are
  documented as not bit-equal to the CPU. Tests compare against the CPU reference with documented
  tolerances. Scalar Bender code stays VM-exact.
- **Order of work:**
  1. CPU `linalg` and the two row ports;
  2. the device abstraction and `:auto`;
  3. Metal and MPS;
  4. the ANE;
  5. the CUDA skeleton, then a CUDA implementation on the user's CUDA machine.
- **Benchmarks:** compare against Julia on the CPU, and against Julia with Metal.jl as a stretch.


## CUDA capability skeleton (AI-authored)

The current build provides metadata only, not a CUDA compute backend. `linalg/cuda-info`
returns `:backend :cuda`, `:available false`, `:hardware :unknown`, and a reason;
`(linalg/devices)` exposes the same information. Hardware is not probed, and no
CUDA driver or toolkit is loaded. Explicit `:cuda` requests fail, including
transfers; `:auto` remains CPU. This says nothing about whether a machine has an
NVIDIA device.

A future implementation needs a reviewed internal ABI for allocation, release,
transfers, execution, errors, and synchronization. Device storage must have an
explicit owner and lifetime across views, collection, and in-flight work; host
buffers must not be borrowed beyond their lifetime. Cross-VM sharing or marshalling
of device owners must be forbidden unless a safe ownership protocol is designed.
These are requirements for future design, not claims about an existing CUDA ABI.

On the user's CUDA machine, first build a future CUDA-enabled revision with its
documented prerequisites and commands; record revision, build options, OS,
driver/toolkit and GPU. Run `make all` followed by `make test-linalg` for the
portable contract. The future implementation must additionally supply and run a
hardware-specific test command proving an actual completed CUDA operation,
transfers, synchronization, ownership, f32/f64 accuracy against CPU references,
and explicit failure paths; record that command and results. The current tests do
not validate CUDA hardware or execution.

## Multi-core CPU (user direction, 2026-12-05)

The user asked for this explicitly, citing `tensor`'s OpenMP support.

- **Thread pool.** A persistent pthread pool inside the runtime; not OpenMP, because Apple clang
  lacks it by default.
- **Call model.** Each `linalg` operation, or whole lazy graph, enters the runtime once. The compiled
  kernel then runs on tiles in parallel, and the call returns once.
- **Memory safety.** The calling fiber blocks inside that call, so the GC cannot run underneath the
  workers. Inputs are read-only and outputs are disjoint blocks, so there are no locks or atomics.
- **Determinism.** Each output element is computed by exactly one thread in a fixed k-order, so
  results are bit-identical regardless of the thread count. Reductions use a fixed tree order.
- **Thread count.** Automatic: single-threaded below a FLOP or size threshold, the performance
  cores above it. An optional in-code `:threads n` argument exists. There is no environment flag.
- **Scope.** The pool also serves element-wise operations and reductions (`sum`, `mean`, `std`,
  `axpy`).
- **Benchmark reporting.** Report three numbers:
  - single-thread vs Julia single-thread (the like-for-like row);
  - multi-core vs Julia with BLAS threads unpinned;
  - each device separately.


## Portability (user direction, 2026-12-05): binding requirement

macOS comes first, but everything must eventually compile and run on **Linux and Windows**.

- **Threads.** Go through Bender's existing threading layer: pthreads on POSIX, Win32 threads on
  Windows. Do not depend on OpenMP.
- **SIMD:**
  - arm64 NEON;
  - x86-64 SSE2/AVX2/AVX-512, chosen at run time via cpuid;
  - always a portable C path.
  
  Kernels written in Bender compile to plain C that the C compiler vectorizes. Explicit intrinsics
  appear only behind `#if` guards.
- **Compilers.** The generated C must build with clang, GCC and MSVC. No unguarded
  `__attribute__`, vector extensions or `__builtin_*`; provide MSVC equivalents or plain fallbacks.
- **OS helpers:**
  - cache and core detection: `sysctlbyname` on macOS, sysfs/`sysconf` on Linux,
    `GetLogicalProcessorInformation` on Windows;
  - aligned allocation: `posix_memalign` vs `_aligned_malloc`.
- **Devices.** Metal, MPS and the ANE are compiled only on Apple; Objective-C (`.m`) files are
  excluded elsewhere. A future CUDA backend may build on Linux and Windows when the toolkit is
  present; the current CUDA skeleton is metadata only. The device interface and CPU backend are
  always built. `:auto` never selects an unavailable device.
- **Build lists.** Every new file goes into the Makefile, `meson.build` and the Windows build script
  (`build_win.bat`).
- **Checks.** During Phase 2, keep Linux (GCC, a container or CI) and Windows (MSVC via the Windows
  build path) compiling. Run full test suites on those platforms when working on them.

### Explicit matrix reverse product

The AI-authored `linalg/matmul-vjp` is a concrete matrix primitive, not a
reverse-mode graph engine or RNG differentiation. For A[m,k], B[k,n], and
cotangent G[m,n] it returns `[G Bᵀ, Aᵀ G]` using two existing matmuls.
This is the formal real-valued matrix-product VJP, numerically approximated
using the selected floating-point backend, not a derivative of rounded operations.
Inputs must have the same supported dtype and device; CPU supports f32/f64,
explicit Metal and MPS require f32. Options follow matmul, including GPU
rejection of CPU `:fp` modes. Declared ranks, shapes, dtypes, devices and
options are checked before either product. Public tensor metadata is mutable:
forged storage or allocation failure can still fail after the first product,
so execution is not transactional. Lazy graph nodes are not accepted. A strided
or offset GPU cotangent is packed once and reused by both reverse products.
Packing an already row-major offset view makes a synchronous device-side copy
into new private storage; a zero-offset packed view still returns itself.
A nonempty matrix with unit inner stride, nonoverlapping rows, and at most
64 rows packs with one synchronous device blit command. The row cap bounds
encoder work, not a measured crossover point. Other nonpacked views continue
to compact through host staging.
`make test-linalg-vjp-transfers` counts successful copy and transfer bridge calls
on Metal and MPS, without adding counters to the shipping runtime. The same
fixture verifies readback extents: scalar access stages one element, packed
views stage only their logical range, and nonempty views with nonnegative
integer strides stage the interval from the first to the last addressed
cell, including any gaps, before compacting on the CPU. Unsupported stride
metadata retains the full-buffer path. Empty views stage no bytes.
The native range helper validates ownership and bounds before copying.

### Bounded graph reverse mode

AI-authored `linalg/value-and-grad f inputs` invokes `f` once with distinct
traced leaves for concrete CPU f64 tensor inputs and returns a numeric value
and a tuple of gradients; `linalg/grad` returns the latter. A matmul pullback
skips the reverse product for a captured concrete operand but still validates
all operands. The public `linalg/matmul-vjp` still returns both partials.
Graph reverse mode supports matmul, Gram (rank-two inputs), square matrix
powers with nonnegative safe-integer exponents, transpose, sum, mean of
nonempty tensors, trace of square matrices, same-shape
dot, concatenation, scalar arithmetic, and equal-shape or numeric-constant
elementwise operations. Concatenation requires equally ranked tensors whose
non-axis dimensions match; its pullback copies each logical window of the
incoming gradient into separate storage and accumulates repeated operands.
Gram preserves the existing lazy evaluator and `:fp` option. Its pullback
adds `A * transpose(G)` and `A * G` for incoming cotangent `G`. Forming the
products separately avoids overflowing `G + transpose(G)` before multiplication.
Matrix power keeps the existing forward evaluator and `:fp` option. Its
pullback treats exponent zero as constant and exponent one as identity. For
larger safe integers (through `2^53 - 1`), it reverses the binary powering
schedule, accumulating both edges of each square. For a power materialized
in the differentiated forward pass, reverse mode reuses the recorded products.
A fused trace can bypass that materialization; reverse mode then replays the
schedule without changing the fused forward result. Tape size and product count
grow logarithmically with the exponent. Ordinary evaluation retains no tape.
Trace preserves the lazy forward evaluator, including fused
trace-of-matmul; its adjoint writes the incoming scalar on the diagonal and
leaves off-diagonal elements zero. Dot preserves its
selected `:exact` or `:fma` forward mode; each operand's adjoint is the incoming
scalar times the other operand. Mean preserves the eager reduction's
forward order and divides the incoming adjoint by the logical element count;
empty mean is rejected before graph evaluation in this API only. Sample
standard deviation preserves the existing forward reduction; its pullback
multiplies the incoming scalar by `(x - mean(x)) / std(x) / (n - 1)`. The
reverse-mode API requires at least two elements and rejects differentiated
standard deviations that evaluate to zero, infinity, or NaN. Add and subtract
can broadcast a differentiable numeric scalar over a tensor. The scalar edge
sums the output cotangent in logical reduction order and negates it on the
right of subtraction; the tensor edge retains its shape. A rank-zero tensor
remains a tensor. Differentiable scalar multiplication/division broadcasts and
unequal tensor shapes remain unsupported. The VJPs approximate real-valued derivatives, not
derivatives of rounding. Reachable unsupported and RNG graph nodes are rejected
before graph evaluation. Arbitrary callback effects during graph construction
cannot be prevented or rolled back; mutated or forged graph/tensor metadata and
allocation failure are not transactional. GPU and f32 graph differentiation,
higher derivatives, and unsupported operators are not implemented.
