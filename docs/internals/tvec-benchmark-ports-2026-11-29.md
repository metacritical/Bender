# Typed-vector benchmark ports — 2026-11-29

AI-authored benchmark variants and measurement report, at base `3b703c9e5`.
The original programs are unchanged. N-body uses f64 structure-of-arrays;
spectralnorm uses f64 working vectors; fannkuch uses s32 permutation, count,
scratch and result vectors. The variants drop incompatible `:array` hints, so
these are whole-program comparisons, not isolated storage-only experiments.
Mandelbrot is excluded: its working numeric state is scalar, and forcing it into
a vector would introduce artificial memory traffic rather than port an existing
array algorithm.

## Method and exact-output gate

Apple M2 Pro, macOS arm64. Built the runtime with `make NATIVE_EXECUTORS=1`;
all images were compiled with `BENDER_NATIVE_EXECUTORS=1`, native images using
`--native --no-auto-pgo`. The typed-vector lowering flag is a **build-time**
`BENDER_NATIVE_TVEC=0` or `1`. Runs set `BENDER_NATIVE_EXECUTORS=1` and
`BENDER_NO_PROFILE=1`. Inputs are the runner's perf sizes: nbody 5,000,000,
spectralnorm 5,500, fannkuch 10. Each individual timing and telemetry run
required exit status zero and stdout byte-for-byte identical to the respective
`expected/perf/*.out`; all passed. Small variant outputs also matched.

Each pair runs original then variant on even-numbered pairs and variant then
original on odd-numbered pairs; the one-minute load average is sampled at the
start of each pair. Times are medians of five pairs for nbody and fannkuch,
three for spectralnorm. Timings include process startup and are **load-caveated**:
this was a shared machine, with load varying throughout. They are not controlled
speedup claims. Native telemetry runs are separate, at the same perf sizes.

## Wall time (seconds; load-caveated)

| Program | Flag | AOT | Original median | Tvec median | 1-minute load for each pair |
|---|---:|---|---:|---:|---|
| nbody | 0 | plain | 12.619 | 16.787 | 9.34, 8.91, 7.55, 7.04, 7.13 |
| nbody | 0 | native | 11.549 | 25.998 | 7.12, 7.09, 9.98, 9.24, 10.81 |
| nbody | 1 | plain | 13.355 | 17.187 | 7.32, 7.25, 8.89, 9.60, 8.53 |
| nbody | 1 | native | 12.444 | 14.871 | 13.23, 11.39, 10.70, 8.92, 8.84 |
| spectralnorm | 0 | plain | 74.273 | 78.727 | 8.33, 7.21, 9.00 |
| spectralnorm | 0 | native | 25.471 | 53.473 | 6.80, 7.35, 8.93 |
| spectralnorm | 1 | plain | 74.775 | 82.351 | 8.19, 9.28, 7.95 |
| spectralnorm | 1 | native | 25.167 | 28.986 | 8.03, 7.70, 8.49 |
| fannkuch | 0 | plain | 4.100 | 5.069 | 8.16, 7.99, 7.91, 7.71, 7.52 |
| fannkuch | 0 | native | 3.412 | 11.998 | 7.38, 7.97, 8.48, 8.70, 9.37 |
| fannkuch | 1 | plain | 4.440 | 5.336 | 9.49, 9.41, 9.12, 8.96, 8.81 |
| fannkuch | 1 | native | 4.011 | 4.770 | 8.96, 9.29, 9.34, 10.03, 10.13 |

## Native telemetry counts

One separate instrumented run per native image; entries are `native_entries`,
exits are `native_boundary_exits` from `--work-profile`. Plain AOT has no
native image or corresponding executor counts; it is not represented as zero.

| Program | Flag | Original entries | Original boundary exits | Tvec entries | Tvec boundary exits |
|---|---:|---:|---:|---:|---:|
| nbody | 0 | 65,276,427 | 54,723,649 | 485,402,126 | 424,748,810 |
| nbody | 1 | 65,276,427 | 54,723,649 | 65,276,427 | 54,723,649 |
| spectralnorm | 0 | 18,242,516 | 41 | 1,216,305,971 | 220,041 |
| spectralnorm | 1 | 18,242,516 | 41 | 18,242,516 | 41 |
| fannkuch | 0 | 18,857,227 | 3,628,801 | 328,554,927 | 178,244,429 |
| fannkuch | 1 | 18,857,227 | 3,628,801 | 18,857,227 | 3,628,801 |

Entries and boundary exits are different counters: resumptions and other paths
mean they need not match. The large spectralnorm entry count with comparatively
few boundary exits when flag 0 is not a count of access exits and should not be
interpreted as one. Flag 1 removes the tvec-specific count expansion here,
not all exits: nbody still performs many interactions and square roots;
fannkuch has irregular swaps and permutation control; spectralnorm performs
quadratic arithmetic and repeated function work. Tvec accesses still use guarded
runtime helpers, and integer stores additionally check conversion/range. The
remaining timing gap versus the original cannot be attributed to any one cost
from these counts alone, particularly with changed hints and machine load.

## Next native step

Prioritize direct inline f64 loads/stores with correctness-preserving guards,
then loop-invariant kind, length and bounds-check hoisting where provable,
as outlined in §5.3 of `flat-typed-vectors-design.md`. Preserve fallback and
error behavior and evaluate s32 separately, including exact integer conversion.
Re-run count gates and paired, lower-load timings before drawing speed conclusions.
