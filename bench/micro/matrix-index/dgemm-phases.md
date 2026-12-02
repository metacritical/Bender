# Where the matrix-multiply time goes

AI-authored phase diagnostic on the Apple M2 Pro. The timed suite row means
**generate two 1,000 × 1,000 random Float64 matrices and return their product**,
not just multiply two existing matrices. To separate the costs, the Bender
driver calls the unchanged `randmatmul` from the selective AOT image. A
forwarding dylib clocks the actual Accelerate `cblas_dgemm` and reports its
samples at exit. A separate Julia driver times the two random fills and `a*b`
using its normal OpenBLAS backend.

| Warm median per call | Bender (ms) | Julia (ms) |
|---|---:|---:|
| Generate and multiply, ordinary port | 111.72 | 43.55 |
| Multiply portion | 7.25 (inside Accelerate) | 42.16 (`a*b`, including result allocation) |
| Other work | 104.93 | 1.00 |
| Identical, preallocated matrices; explicit call to the same Accelerate DGEMM | **6.57** | **6.68** |

The ordinary ports' multiply boundaries and BLAS libraries differ. “Other”
is calculated **within each call**: for Bender it includes allocations, the
two million RNG draws/appends, one million zero appends, dispatch, FFI setup
and reading the returned element. It is not a measurement of boxing alone.
For Julia it is the interval to generate the two dense inputs. Component
medians are independent and need not sum to the total. About **94%** of
Bender's ordinary warm time was outside DGEMM. Julia's internal bulk RNG
and dense element storage are visible in the [codegen listings](../julia-codegen/README.md).

**Same-library control:** both languages loaded the same two archived
8 MB input matrices, preallocated a writable result, then called the same
LP64 CBLAS entry, with the same layout, leading dimensions, alpha and beta.
Both one-million-element output matrices matched the previously retained
product byte-for-byte after every launch. Six paired launches, alternating
order, discarded one warm-up per path and used the median of five calls per
launch. Shared-call paired Bender/Julia ratio 1.03 (exploratory 95% interval
0.85–1.26): no resolved language gap there, **not** a formal equivalence
test. No result from this control replaces a suite score. The Bender emit,
link and probe dylib build took 1.68 s; complete diagnostic processes
(including both paths and file I/O) took 0.843 s Bender and 0.856 s Julia.

**Engineering implication:** target input preparation before changing the
BLAS call. First split scalar random filling from zero initialization; then
test a bulk Float64 fill into contiguous storage, maintaining the existing RNG
stream and its state. For a compiler lowering of an existing loop, commit
progress and charge the original poll budget at the correct boundaries.
For a new bulk library operation, specify and test interruption latency
rather than silently replacing a preemptible loop with an unbounded call.
Use the identical-input, entire-product and peer/interrupt checks. Both
offline AOT and a later JIT can use the same lowering. The 5×5 / 10×10 / 20×20
matrix-statistics workload needs separate small-kernel measurements.

Reproduce from the repo root after the [suite and full-product witnesses](suite-results.md#reproduce):
`python3 -I bench/micro/matrix-index/dgemm-phases.py NEW_DIRECTORY "$I" "$VM" "$A"`.
[Raw warm and warm-up samples, commands, settings and hashes](dgemm-phases.json).
