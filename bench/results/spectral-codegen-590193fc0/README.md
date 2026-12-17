# What SBCL and Clang do with the spectral-norm loop

AI-authored audit of `Au` in Benchmarks Game spectral norm, using Bender
`590193fc0`, SBCL 2.6.11, and Apple Clang 21 on ARM64. It checked the
published `N=100` result, `1.274219991`, before comparing code. The experiment
uses the repository's AI-authored SBCL and C ports and preserves the
Benchmarks Game workload.

SBCL runs compiled functions as native machine code and has a garbage
collector. The reason it can avoid GC work here is that the compiler picks
a representation for each temporary based on its inferred or declared type
and its uses. It can load a packed double straight into an FP register,
compute with raw doubles across many operations, and materialize a Lisp
object only when an interface requires one.

## The allocation experiment

All SBCL variants ran 512 calls to `Au` with `N=128`, using vectors allocated
before the probe. All five produced identical binary64 bits for the sampled
first row. The allocation counter reports 8,388,608 inner iterations per arm.

| SBCL code | Bytes consed | What changes |
|---|---:|---|
| Stock boxed vectors, safety 3 | 135,200,768 | `Au` calls the helper `spectralnorm-a` for every term |
| Stock plus a global `inline` declaration, safety 3 | 983,040 | The helper call is inlined |
| Boxed vectors with the best port's declarations, safety 3 | 983,040 | Also declares fixnum counters |
| Packed double-float vectors, safety 3 | 0 | Loads and stores raw doubles; array bounds checks remain |
| Packed double-float vectors, safety 0 | 0 | The existing aggressive best-port policy |

Adding **only** the inline declaration removed exactly 134,217,728 reported
bytes, or 16 bytes per inner iteration. In the stock machine code `Au` calls
`spectralnorm-a` via `BLR`. Disassembling `A` independently shows a native
`FDIV` followed by allocation from `mixed-tlab` and a store of the result
into a heap double-float. With that helper inlined, the caller uses the
floating-point register directly. With boxed vectors, the checked native
caller still loads an object from the vector and then loads its double
payload; its disassembly still shows allocation on boxed result stores.

In the packed, safety-3 arm, `Au` checks array bounds, loads the element
with `LDR D2`, multiplies, and updates the sum with `FADD D0`. `STR D0`
writes the final row into the packed output:

```asm
FDIV D1, D2, D1
LDR  NL1, [R1, #-7]
CMP  NL0, NL1, LSR #1
BHS  L4                       ; invalid vector index trap
ADD  TMP, R1, NL0, LSL #3
LDR  D2, [TMP, #1]
FMUL D1, D1, D2
FADD D0, D1, D0
```

The private temporaries and accumulator stay in native registers. `Au` is
456 bytes in the stock boxed build, 208 bytes in the packed checked build,
and 164 bytes in the packed safety-0 build. These are code sizes.

A separate AI-authored `labels` probe uses `notinline` to keep a local call
intact. The caller emits `BL L2`, the local callee computes `FDIV D0, D1, D0`
and returns, and the caller consumes `D0` directly in `FADD`. The allocation
sequence comes after that addition, when the outer function returns to its
generic caller. An internal call can therefore keep its arguments and result
unboxed even without inline expansion.

This matches SBCL's [object representation documentation](https://www.sbcl.org/manual/#Representation-of-Objects)
and its [representation-selection pass](https://github.com/sbcl/sbcl/blob/master/src/compiler/represent.lisp):
the compiler chooses representations for temporaries based on types and
uses, then inserts the required conversions. The
[ARM64 float operations](https://github.com/sbcl/sbcl/blob/master/src/compiler/arm64/float.lisp)
show both `double-reg` arithmetic and the explicit allocation operation
when converting a register double to a boxed descriptor. The manual also
describes [unboxed local calls](https://www.sbcl.org/manual/#Non_002ddescriptors-in-Local-Call).

## What this says about Bender bytecode

The stock inner backedge covers PCs 6–15 of `Au`:

```text
 6 (lt 8 7 0)
 7 (jmpno 8 9)
 8 (push2 5 7)
 9 (ldc 9 0)
10 (call 10 9)
11 (call1 9 1 7)
12 (mul 11 10 9)
13 (add 6 6 11)
14 (addim 7 7 1)
15 (jmp -9)
```

`call` enters `A`, whose own body is nine bytecodes including `ret`.
`call1` handles `(v j)`; its array fast path still checks the receiver, key,
and bounds and executes the call's poll. The current loop JIT reported zero
entries. The generated native AOT strip covers the same loop PCs for the
stock source. It checks `bender_native_strip_call_ok(f, 10, 0)` and the
linked image's captured `A_wrapper` identity before executing these
operations (excerpt from `aot-native.c.txt`, with checks in between):

```c
nxls_d10_ = A(nxls_d5_, nxls_d7_);
/* At PC 11, check index and reject nonnumeric array elements. */
nxls_d11_ = nxls_d10_ * nxls_d9_;
nxls_d6_ = nxls_d6_ + nxls_d11_;
```

The strip accounts for the original polls; if an element fails its type
check, it restores the VM slots and returns at PC 11. On the prior `N=5500`
panel the AOT run took 1,421 ms versus 103,688 ms for source JIT, which did
not enter this loop. Those are [load-flagged whole-process measurements](../hot-loop-ef017bec6/README.md);
they show the coverage gap, without a comparison of two native emitters.

On 64-bit Bender, a normal double already fits in the value word; calling
`bender_wrap_number` here stores its representation without heap allocation.
Bender's costs in this loop include dispatch, call/frame handling, polls,
and repeated checks at operations and indexed loads. The transferable
optimization is keeping representations and proven facts across operations.

The default compiler level is 1 (`src/core/compile_api.c`). The stock
`ldc` shows that `A` is a known constant at the source call site;
`function_can_inline` in `src/core/compile_call.c` requires level 2.
At level 2 the call is replaced with arithmetic, but the helper's
`addd`/`muld`/`divd` aliases become generic `add`/`mul`/`div` in `Au`.
`src/core/bytecode_inline.c` deliberately strips final guarded aliases,
leaving the caller's analysis to re-establish any facts. Proven facts about
the caller's induction variables and intermediate values could recover
those specializations without trusting the callee's hints.

Clang's readable LLVM IR (`clang.ll`) and ARM64 assembly were generated
from the repository C port with `-O3 -ffp-contract=off -fno-fast-math`.
Clang inlines `a`, uses integer induction/address calculations, replaces
division by two with multiplication by 0.5, and prepares eight terms at
a time in four pairs. The emitted IR passes the preceding running sum to
the next pair:

```llvm
%59 = fmul <2 x double> %55, splat (double 5.000000e-01)
; ...
%87 = tail call double @llvm.vector.reduce.fadd.v2f64(double %38, <2 x double> %83)
%88 = tail call double @llvm.vector.reduce.fadd.v2f64(double %87, <2 x double> %84)
```

In the assembly, `ldp` loads pairs of vector registers, `fdiv.2d` and
`fmul.2d` compute paired terms, and eight scalar `fadd d22, d22, ...`
instructions apply them to the accumulator in order. This is independent
term preparation without reassociating the reduction. The `.ll` is
evidence from Clang; Bender bytecode remains Bender's sole IR.

## Two measured Bender experiments

Four rotated blocks, JIT hard-off, `N=600`, three source variants. Timing
includes startup. Instruction and elapsed columns are medians across
launches on the local host, not quiet-host qualification.

| Bender source | `Au` inner-loop words | Retired instructions | Process ms |
|---|---:|---:|---:|
| Stock | 10, plus 9 in `A` | 10.698 billion | 886.901 |
| Existing `:optimize 2` inliner | 16 | 5.715 billion | 780.826 |
| `:optimize 2`, multiply by 0.5 instead of dividing by 2 | 17 | 5.989 billion | 558.838 |

The `:optimize 2` source variant inlined `A` and retired **46.58%** fewer
instructions. The setting is file-wide; the instruction count measures
the whole process.
Using multiplication by 0.5 in the inlined version added an `ldc` but ran
**28.43%** faster than the inlined division version in this screen, despite
retiring **4.81%** more instructions. The rendered answers matched strict C
at size 600. In separate checks, both variants matched stock Bender
bit-for-bit for all 182 output values from `Au`/`Atu` on the small input
vectors. This is evidence for the rewrite in this numeric workload; it does
not authorize rewriting overloaded `/` for arbitrary values.

## What to carry into the compiler

1. **Expose known callees at hot sites.** Start from the existing bytecode
   inliner and the AOT strip's identity check. Keep the original bytecode,
   poll and resume semantics outside an admitted native region.
2. **Choose representations for the whole loop.** Prove or guard the
   numeric values, integral index, array type and bounds on entry. Keep
   counters, loaded numeric values and the sum in native registers. Use
   typed vectors for a packed-double fast path; ordinary boxed arrays need
   element checks or an independently proved invariant. Materialize the
   original frame and PC on exits.
3. **Apply numeric rewrites under those proofs.** A proven numeric divide by
   two is a small lowering candidate. Ordered batches of terms are a
   later experiment. Test exact bits and FP state, aliasing, original poll
   positions, errors/debugging and fallback before enabling either broadly.

## Reproduce

Requires macOS ARM64, Python 3, SBCL, and Clang. Use a fresh output directory.
This command builds Bender with the loop JIT opt-in and generates native
disassembly, readable LLVM IR, Bender disassembly, output receipts, and
timing summaries. Benchmark executables and intermediate C are temporary;
the native C excerpt source is kept as text evidence.

```sh
make -j6 NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 bench-spectral-codegen \
    BENCHMARK_OUT=build/new-spectral-audit </dev/null
```

The original artifacts and verified bundle are in
`~/Bender-Recovery/2026-12-17/spectral-codegen-590193fc0/`.
