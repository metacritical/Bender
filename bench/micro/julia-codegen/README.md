# What is unboxed in the Julia microbenchmarks?

AI-authored inspection of the vendored functions on Julia 1.13.4, Apple M2,
one Julia thread and one OpenBLAS thread. These are representation/allocation
observations, not execution-time measurements.

| Workload | Warm Julia heap bytes per call | What the actual listings show |
|---|---:|---|
| Fibonacci | 0 | Self-calls pass and return an `i64`. |
| Parse 1,000 integers | 64,000 | Specialized string and parse calls; parse returns `i32`. The text round trip is present. |
| Mandelbrot | 5,200 | The wrapper collects a result matrix. The complex inner kernel itself uses floating-point arithmetic, returns `i64` and allocates 0 bytes. |
| Quicksort | 49,216 | The wrapper generates a vector; `qsort!` on a supplied vector allocates 0 bytes and calls its specialized recursive entry directly. |
| Pi sum | 0 | Hardware conversion, division and ordered addition, with two loop backedges. See the [outer-store control](../pi-sum/quiet-renewal.md#julia-comparison-detail). |
| Matrix statistics | 16,976,512 | Actual heap-allocated `Float64` matrices, normal fills and matrix operations. The pair of statistics is returned as two doubles. |
| Matrix multiply | 24,035,568 | Dense buffers and bulk random fill; Julia does not issue two million language-level scalar RNG calls. |
| Printing | 11,200,320 | The formatter is still called once per line. A concrete `Nothing` result does not imply zero allocations. |

The measurements were identical in all three warmed samples. Each result is
written into a preallocated concretely typed sink. Inputs for the in-place sort
are prepared outside the measurement. Allocated bytes cover the whole measured
call (including its callees), not allocations per element or time spent in GC.
Likewise, an inferred return type alone does not establish absence of dispatch
inside a called library.

Reproduce with `julia --startup-file=no -t1 bench/micro/julia-codegen/inspect.jl NEW_DIRECTORY`.
[Raw counts](allocations-2026-12-02.tsv) · [typed IR, LLVM, assembly and host metadata](listings-2026-12-02.zip).
