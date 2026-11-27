# Native division timing (AI-authored investigation)

**This feature remains default-off, unsafe for deployment, and unqualified.** These are exploratory observations, not an enablement or correctness qualification. Contamination was pervasive: almost every measured pair was flagged, even after the one allowed retry. Do not treat these as clean-machine estimates.

HEAD `fa2f315daaf343a57a9b3d5229325eec5579c4d6`; archive/build/measurement root `/private/tmp/bender-divtime.Rm6xNn`. Run window 2026-11-27T10:56:01.752503+05:30 to 2026-11-27T11:17:19.727031+05:30. Host macOS 26.6.2 arm64, Apple clang 21.0.0. Details and all runs, flags, sampled offenders, load, hashes and exact oracle hashes are in [native-division-timing.json](native-division-timing.json).

## Build and validity

Two separate `git archive HEAD` trees used `make -j4 NATIVE_EXECUTORS=1` (A) and `make -j4 NATIVE_EXECUTORS=1 CFLAGS="-O2 -g -DBENDER_NATIVE_DIVIDE_SHARED=1"` (B). Make appends the native flag to `BUILD_CFLAGS`. All images use `--aot --native --no-auto-pgo`, `BENDER_NATIVE_EXECUTORS=1`, and the corresponding tree’s tools and library. B-off was generated with `BENDER_NATIVE_DIVIDE` unset; B-on with `BENDER_NATIVE_DIVIDE=1`. The AOT frontend compiles generated C separately and does not inherit Make CFLAGS: both B image builds additionally used `--ldflags "-DBENDER_NATIVE_DIVIDE_SHARED=1"`, which the frontend passes in the same clang compilation/link invocation. Without this, the generated on-path compiles out. Runtime execution had `BENDER_NATIVE_DIVIDE` unset, and `BENDER_NO_PROFILE=1` and `BENDER_NATIVE_EXECUTORS=1` set. B-on native activation was verified by its exit counts, not assumed.

Every one of the 15 final images produced output matching the checked-in `expected/perf` .out or SHA-256 at the perf size; every timed run was also hash checked. Work profiles used the same images and sizes with `--work-profile` and `BENDER_NO_PROFILE=1`. SHA-256s for binaries and native C appear in the JSON, together with runtime/library hashes.

## Results

Time ratios below are **median of five within-pair elapsed-time ratios**, lower is faster. Intervals are percentile bootstrap 95% intervals over five paired ratios, 10,000 resamples, fixed seed 20261130 per program. They do not address systematic contamination and are inherently coarse at n=5. The five first attempts are the prespecified analysis set; retries are preserved, never substituted or silently excluded. Timing includes process startup and output writing.

| Program (perf size) | B-on/A (95% CI) | B-off/A (95% CI) | B-on/B-off (95% CI) | Median seconds A / B-off / B-on | Flagged first / retries flagged |
|---|---:|---:|---:|---:|---:|
| nbody (5000000) | 0.910 [0.897, 0.928] | 1.000 [0.995, 1.014] | 0.908 [0.899, 0.927] | 10.484 / 10.492 / 9.516 | 5/5 / 5/5 |
| spectralnorm (5500) | 0.999 [0.994, 1.004] | 1.000 [0.998, 1.002] | 0.999 [0.994, 1.002] | 22.975 / 22.997 / 22.933 | 5/5 / 5/5 |
| mandelbrot (1600) | 1.001 [0.980, 1.029] | 1.005 [0.979, 1.030] | 1.001 [0.968, 1.008] | 0.891 / 0.899 / 0.895 | 4/5 / 4/4 |
| fannkuch (10) | 1.000 [0.991, 1.011] | 0.997 [0.990, 1.015] | 1.001 [0.996, 1.015] | 3.082 / 3.088 / 3.083 | 5/5 / 5/5 |
| fasta (700000) | 0.997 [0.982, 1.031] | 0.986 [0.982, 1.029] | 1.002 [0.995, 1.020] | 1.648 / 1.639 / 1.657 | 5/5 / 3/5 |

| Program | A boundary exits | B-off | B-on |
|---|---:|---:|---:|
| nbody | 54,723,649 | 54,723,649 | 4,974,884 |
| spectralnorm | 41 | 41 | 40 |
| mandelbrot | 2,560,000 | 2,560,000 | 2,560,000 |
| fannkuch | 3,628,801 | 3,628,801 | 3,628,801 |
| fasta | 5,617,245 | 5,617,245 | 5,617,245 |

Across all non-warmup attempts, start-of-pair 1/5/15-minute `vm.loadavg` ranged 1.84–5.65 / 2.29–4.97 / 2.96–4.77. Absolute times are machine- and load-dependent. Nbody's observed ~9% median ratio reduction is suggestive only under this contamination; the other workloads show no robust conclusion here.

## Guard and limitations

One warm-up triplet per program, then five paired triplets; orders rotated A/B-off/B-on, B-off/B-on/A, B-on/A/B-off, repeating. During each triplet, `ps -axo pid,pcpu,comm` was sampled approximately once per second. A sample exceeding 15% for any nonexempt process flagged the attempt; each flagged measured pair was retried once in the same order and both attempts retained. The benchmark PID, harness process, Anton/Blueant/c0ntext and WindowServer were exempted. Because process names alone cannot establish WebKit ownership, all WebKit processes were conservatively treated as nonexempt. This can overflag Anton WebKit, but cannot hide contamination. Brave renderers and other unrelated processes also exceeded the threshold. Warmups were flagged for all but mandelbrot; warmups were not retried or analyzed. A pair can be missed if a short CPU spike falls between 1 Hz samples. No claim of quiet-machine validation is made.

The `BENDER_NATIVE_DIVIDE_SHARED` experiment changes the B VM as well as optionally emitting a native path. B-off versus A therefore isolates the macro-on runtime/build effect only imperfectly; B-on versus B-off isolates generation path effects within B, subject to binary layout and noise. Work profile counts are whole-process boundary exits, not direct per-division success counters. Passing output oracles for five benchmarks is not an FP, fenv, ABI or linked-artifact qualification. No source change, default enablement, or commit was made.
