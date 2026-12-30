# Archive: December 28 performance assessment

This historical assessment covers the earlier compiler and benchmark
catalog. See [current measurements](benchmarks.md) and [performance analysis](benchmark-performance.md)
for the integrated Spec and WPO build. The engineering proposals below
describe priorities at the time of the study.

## Bender performance report — Why haven't we reached C speeds?

For the later `02bae21bb` compiler, see the [three-workload recursion
rerun](benchmark-archive.md#stage-1-recursion) and [implementation guide](architecture.md).
The broad results below describe `24d35b3f5`. They have not been recomputed.

**AI-authored historical assessment · 28 December 2026.** Sections 9 and 10 record proposals. The examples of runtime costs are hypotheses. Links point to preserved CSV data.

The default run completed with a panel error: Go failed to build and Deno produced an incomplete warm block. Of 2,000 cells, 642 were accepted. Unscored rows remain visible; local error paths are omitted. Only Tak and Takr contribute to the Stalin suite ratio against C.

My assessment is that **we have built substantial compiler infrastructure, but we haven't yet eliminated enough runtime overhead from the generated native code.**

We are approaching C performance on several numerical workloads. However, recursion, object manipulation, hashing, coroutines and certain tight loops remain substantially slower.

There is also an important distinction: the completed cross-language comparison uses the post-WPO compiler with experimental passes disabled. The explicit WPO measurements were affected by unequal system load.

## 1. Full cross-language comparison

**Platform:** Apple M2 Pro, macOS ARM64
**Compiler:** `24d35b3f5`
**Catalog:** 80 workloads, 25 execution modes
**Accepted measurements:** 642 timing cells
**Samples:** Five per accepted cell

[80-workload results (CSV)](../bench/results/default-24d35b3f5/results.csv)

The following ratios use geometric means over workloads successfully measured by both Bender Native and the comparison language.

**Below 1.00× means Bender is faster. Above 1.00× means Bender is slower.**

| Language | Matched workloads | Bender / Language | Bender wins |
|---|---:|---:|---:|
| Chez Scheme | 13 | 🔴 3.22× | 2 |
| C (Clang) | 35 | 🔴 2.66× | 4 |
| Rust | 34 | 🔴 2.64× | 2 |
| Go | 16 | 🔴 2.64× | 0 |
| Swift | 19 | 🔴 2.61× | 2 |
| Zig | 19 | 🔴 2.49× | 1 |
| Fortran | 9 | 🟠 1.45× | 1 |
| SBCL | 29 | 🟠 1.43× | 10 |
| Bun | 34 | 🟠 1.32× | 10 |
| LuaJIT | 25 | 🟡 1.21× | 9 |
| Java | 19 | 🟡 1.17× | 10 |
| Deno | 26 | 🟡 1.11× | 12 |
| **Bender Native** | **41** | **1.00×** | — |
| Node.js | 34 | 🟢 0.90× | 19 |
| Julia | 35 | 🟢 0.72× | 18 |
| Haxe | 18 | 🟢 0.48× | 8 |
| Bender Loop JIT | 41 | 🟢 0.27× | 33 |
| CRuby YJIT | 35 | 🟢 0.26× | 28 |
| Lua | 17 | 🟢 0.22× | 15 |
| Python | 34 | 🟢 0.15× | 30 |
| CRuby | 35 | 🟢 0.12× | 31 |
| Natalie | 20 | 🟢 0.09× | 20 |
| ClojureNative | 31 | 🟢 0.04× | 31 |
| Haxe JIT | 0 | — | — |
| Stalin Scheme | 0 | — | — |

These are pairwise comparisons with different workload coverage, rather than a universal language ranking. Whole-process measurements also include startup, which particularly affects Julia and JVM-based implementations.

## 2. Warm numerical microbenchmarks

Median milliseconds, lower is better.

| Benchmark | Bender | C | Rust | Bender / C |
|---|---:|---:|---:|---:|
| Fibonacci | 0.032 | 0.0186 | —¹ | 1.72× |
| Parse integers | 0.064 | 0.0580 | —¹ | 1.10× |
| Mandelbrot | 0.045 | 0.0379 | —¹ | 1.19× |
| Quicksort | 0.351 | 0.239 | —¹ | 1.47× |
| Pi sum | 4.348 | 4.467 | —¹ | 🟢 0.97× |
| Matrix statistics | 3.768 | 2.167 | —¹ | 1.74× |
| Matrix multiply | 89.28 | 40.73 | —¹ | 2.19× |
| Print to file | 4.998 | 7.994 | —¹ | 🟢 0.63× |
| **Geometric mean** | | | | **1.29×** |

¹ Additional language timings are available in the [complete language panel](../bench/results/default-24d35b3f5/results.csv).

This is encouraging. On warm numerical workloads, we are already within 29% of C in aggregate.

## 3. Extended algorithm benchmarks

| Benchmark | Bender Native (ms) | C (ms) | Bender / C |
|---|---:|---:|---:|
| Spectral norm | 359.4 | 297.3 | 🟡 1.21× |
| OpenSimplex | 350.1 | 226.9 | 🟡 1.54× |
| Nsieve | 547.0 | 261.6 | 🟠 2.09× |
| Merkle trees | 986.5 | 343.9 | 🟠 2.87× |
| Binary trees | 752.8 | 243.4 | 🔴 3.09× |
| N-body | 1,233 | 348.0 | 🔴 3.54× |
| Fannkuch | 630.9 | 177.9 | 🔴 3.55× |
| JSON serialization | 758.3 | 207.3 | 🔴 3.66× |
| SHA-256 | 1,297 | 195.3 | 🔴 6.64× |
| Coroutine prime sieve | 183.1 | 18.32 | 🔴 10.00× |
| LRU cache | 4,352 | 327.0 | 🔴 13.31× |
| **Geometric mean** | | | **3.62×** |

This is where Bender's performance problems become particularly visible.

## 4. Benchmarks Game — cross-language

Median milliseconds.

| Benchmark | Bender | C | Rust | Julia | SBCL | LuaJIT |
|---|---:|---:|---:|---:|---:|---:|
| FASTA | 968.6 | **91.9** | 147.9 | 1,314.2 | 144.4 | — |
| Binary trees | 748.0 | 261.6 | 310.7 | 557.7 | **143.7** | 799.1 |
| Mandelbrot | 271.3 | **174.3** | 200.7 | 688.0 | 237.5 | 482.0 |
| Reverse complement | 147.7 | 149.3 | **12.5** | 328.1 | 91.7 | — |
| K-nucleotide | 1,610.5 | **208.4** | 256.1 | 1,371.9 | 1,990.4 | — |
| Regex redux | 1,161.2 | 1,404.2 | **330.9** | 779.5 | 670.5 | — |
| N-body | 842.0 | 250.9 | **211.9** | 1,032.3 | 270.8 | 448.3 |
| Spectral norm | 1,376.5 | **1,099.0** | 1,099.3 | 1,786.8 | 1,453.1 | 1,200.6 |
| Fannkuch | 621.3 | 210.8 | **200.3** | 691.2 | 250.2 | 322.3 |

**Bender Native / C: 2.49×**

44 of 45 timing blocks were load-flagged.

[Full Benchmarks Game report](../bench/results/default-24d35b3f5/results.csv)

## 5. Startup, recursion and parallel execution

| Benchmark | Bender (ms) | C (ms) | Bender / C |
|---|---:|---:|---:|
| Hello world | 13.49 | 2.91 | 4.63× |
| Primes — 1 worker | 156.6 | 85.84 | 1.82× |
| Primes — 12 workers | 31.29 | 13.47 | 2.32× |
| Fibonacci — 1 worker | 105.3 | 59.08 | 1.78× |
| Fibonacci — 12 workers | 24.33 | 10.34 | 2.35× |
| Tak | 524.4 | 53.98 | 9.71× |
| Takr | 1,586 | 64.76 | 24.49× |

The recursive Scheme workloads expose especially large gaps.

## 6. Where are we losing performance?

```text
Elapsed time relative to C

Print to file        0.63×  █
Regex redux          0.83×  ██
Pi sum               0.97×  ██
C reference          1.00×  ██
Parse integers       1.10×  ██
Spectral norm        1.21×  ██
Quicksort            1.47×  ███
Fibonacci            1.72×  ███
Matrix multiply      2.19×  ████
Binary trees         3.09×  ██████
N-body               3.54×  ███████
JSON serialization   3.66×  ███████
SHA-256              6.64×  █████████████
K-nucleotide         7.73×  ███████████████
Tak                  9.71×  ███████████████████
Coroutine sieve     10.00×  ████████████████████
FASTA               10.54×  █████████████████████
LRU                 13.31×  ███████████████████████████
Takr                24.49×  █████████████████████████████████████████████████
```

## 7. What are we doing wrong?

## A. Native compilation still carries dynamic-language costs

Compiling a program into a native executable does not guarantee that its operations have the same cost as equivalent C operations.

Consider a simplified representation of what we want:

```c
double add(double x, double y) {
    return x + y;
}
```

A dynamically represented operation can instead involve:

```c
Value add(Value x, Value y) {
    if (is_number(x) && is_number(y))
        return box_number(unbox(x) + unbox(y));

    return generic_add(x, y);
}
```

Even when optimized by Clang, repeated dynamic checks, boxing, fallback paths and runtime helpers can prevent efficient register allocation and vectorization.

Our existing optimizer removes some of these costs in recognized regions. We need much broader coverage.

## B. Our progressive typed SSA implementation is incomplete

The AI-authored implementation in the assessed revision supported bounded subsets of the intended architecture.

| Capability | Position at the time of the study |
|---|---|
| Control-flow graphs | Implemented |
| SSA construction | Implemented for supported subsets |
| Interprocedural analysis | Implemented conservatively |
| Escape analysis | Partial |
| Unboxed numeric specialization | Partial |
| Scalar replacement | Partial |
| Direct-call specialization | Partial |
| Recursive specialization | Partial |
| General representation-specific SSA | Incomplete |
| Universal typed SSA lowering | Incomplete |
| Whole-program representation selection | Incomplete |
| General allocation elimination | Incomplete |

This matters because a compiler can correctly infer that a value is numeric while still storing and passing it using a dynamic representation.

**Type inference needs to translate into physical representation changes throughout the hot execution path.**

## C. Some benchmark implementations perform different amounts of work

I inspected several benchmark sources directly.

### LRU cache — 13.31× slower

The Bender implementation uses:

- A dynamic hash table.
- Array-based linked-list nodes.
- Split arithmetic to preserve exact integer calculations using doubles.

The C implementation uses:

- Native integer arithmetic.
- Explicit hash buckets.
- Fixed-layout structures.
- Direct pointers between nodes.

This is a significant representation mismatch.

Sources: [Bender LRU](../bench/micro/extended/lru/bender/lru.ben) · [C LRU](../bench/micro/extended/lru/c/lru.c)

### Coroutine sieve — 10.00× slower

Bender uses actual fibers with `resume` and `yield`.

C implements the same dataflow using explicit stackless state objects, without coroutine stack switching.

This explains a structural difference between the implementations. Profiling is still needed to quantify its contribution.

Sources: [Bender sieve](../bench/micro/extended/coro-prime-sieve/bender/coro-prime-sieve.ben) · [C sieve](../bench/micro/extended/coro-prime-sieve/c/sieve.c)

### Matrix multiplication — 2.19× slower

The C implementation calls `cblas_dgemm` directly. Bender uses its `linalg` abstraction.

We need to measure matrix generation, allocation, library dispatch, data conversion and multiplication separately before attributing this difference to compiler code generation.

## D. Recursive calls remain expensive

The results for Tak and Takr are particularly concerning.

| Workload | Relative to C |
|---|---:|
| Fibonacci | 1.72× |
| Tak | 9.71× |
| Takr | 24.49× |

We need to establish whether these workloads receive:

- Direct native recursive calls.
- Unboxed argument passing.
- Native return values.
- Specialized mutually recursive functions.
- Efficient stack frames.
- Elimination of redundant runtime checks.

At present, we haven't established which of these optimizations actually activate on each benchmark.

## E. We have measured optimization availability more thoroughly than optimization effectiveness

This is probably our biggest methodological mistake.

We verified that the WPO machinery exists, that transformations can activate, and that correctness tests pass.

We haven't yet established, for every benchmark, how much of its execution becomes specialized native code.

For example, our WPO preflight verifies that a fixture goes from zero to six bounds guards. That tells us the transformation is available. It tells us very little about whether LRU, FASTA or Takr benefited.

## 8. Did explicit WPO actually help?

The preliminary results are:

| Suite | WPO OFF → ON elapsed-time change |
|---|---:|
| Microbenchmarks | 🔴 +12.84% |
| Extended | 🟢 −42.07% |
| Benchmarks Game | 🟢 −55.74% |
| Startup and numeric | 🟢 −29.71% |
| Stalin | 🔴 +2.02% |
| **Overall** | **−28.89%** |

However, the disabled measurements encountered substantially higher system load.

| Configuration | Median Game system load |
|---|---:|
| WPO ON | 4.35 |
| WPO OFF | 16.65 |

There is another warning sign: even Hello World apparently improved by 60.85%. That makes environmental interference a serious concern.

**I would not claim a 28.89% compiler improvement from this experiment.**

[WPO enabled report](../bench/results/wpo-screen-5d46eba68/on.csv) · [WPO disabled report](../bench/results/wpo-screen-5d46eba68/off.csv) · [Comparison CSV](../bench/results/wpo-screen-5d46eba68/comparison.csv)

## 9. What I recommend we do next

I would prioritize the following work before adding another broad collection of compiler features.

| Priority | Optimization | Target workloads |
|---|---|---|
| P0 | Per-function native optimization diagnostics | All |
| P0 | Generated C and assembly comparison | All |
| P0 | Isolated, interleaved WPO/C measurements | All |
| P1 | Native recursive calling conventions | Tak, Takr, Fibonacci |
| P1 | Representation-specific typed SSA | Numerical workloads |
| P1 | Unboxed integer and bitwise operations | SHA-256, FASTA |
| P1 | Typed records and specialized hash tables | LRU, K-nucleotide |
| P2 | Escape analysis and allocation elimination | Binary trees, JSON |
| P2 | Stackless coroutine specialization | Coroutine sieve |
| P2 | Loop vectorization and data-layout optimization | Mandelbrot, N-body |
| P2 | Optimized numerical library integration | Matrix multiplication |
| P3 | Runtime initialization reduction | Startup workloads |

For every workload, the compiler should produce an opt-in diagnostic report containing actual measurements of:

```text
Functions analyzed
Functions specialized
Native execution coverage
Direct calls generated
Indirect calls remaining
Boxing operations remaining
Allocations eliminated
Allocations remaining
Bounds checks eliminated
Runtime helper calls
VM fallback executions
GC time
Generated native code size
```

That would give us an actionable explanation for every performance gap.

## 10. Revised performance targets

These are proposed engineering targets, not measured predictions.

| Suite | December 28 baseline | First target | Long-term target |
|---|---:|---:|---:|
| Numerical microbenchmarks | 1.29× C | 1.10× | 1.00× |
| Extended algorithms | 3.62× C | 1.75× | 1.15× |
| Benchmarks Game | 2.49× C | 1.50× | 1.10× |
| Startup and parallel workloads | 2.42× C | 1.50× | 1.15× |
| Matched Stalin workloads | 15.42× C | 3.00× | 1.25× |
| **Overall matched C workloads** | **2.66× C** | **1.50×** | **1.10×** |

---

**My conclusion:** We have demonstrated that Bender can reach C-class performance on selected workloads. We have not yet demonstrated that it can do so consistently across general-purpose programs.

The next major milestone should be **proving that the optimizer removes dynamic-language overhead from real benchmark hot paths**, while preserving Bender's semantics, memory safety, fibers and dynamic capabilities.

That is where I would concentrate the next round of compiler engineering.
