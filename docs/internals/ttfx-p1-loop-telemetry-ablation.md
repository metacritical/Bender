# TTFX P1: scratch loop and telemetry ablations

This experiment and report are AI-authored at the user's direction. **Conclusion: wrapper telemetry is not sufficient to explain the P1 native/SBCL kernel gap in this run; a separately attributable VM-loop contribution is NO-GO.** An intentionally non-equivalent C-loop harness demonstrates a large combined difference, not the cost of the loop alone. This is a synthetic, single-machine experiment, not a general language comparison or a production recommendation.

## Provenance and variants

A `git archive` of clean HEAD `64f6c284310ef6c4a3c9d74bbf656a9847939d83` was built in `/private/tmp/ttfx-phase-e.sPru1S/src`; no repository runtime files were edited. Apple M2 Pro, macOS Darwin 25.6.0 arm64, Apple clang 21.0.0, SBCL 2.6.10. `make -j4`, followed by `BENDER_NO_PROFILE=1 build/bender --aot bench/ttfx-kernels/p1.ben --native --no-auto-pgo -o <root>/p1-native`. The generator reports one native kernel and `native-skip 0 thunk loop requires resumable VM quantum polls`.

* **Matched baseline:** manually recompile the generated AOT image and unchanged generated native C using the command below. It is built from the exact same generated sources as the AOT output. The original AOT binary is retained and separately measured as a sensitivity check.
* **A, telemetry off:** same manual command, adding only `-DBENDER_NATIVE_TELEMETRY=0`. The generated wrapper has a compile-time conditional specifically for this switch; the guards and wrapper registration remain. The build may of course optimize and lay out code differently. Since counters are disabled they cannot simultaneously count calls; activation is established separately with the matched enabled binary, not asserted as an off-binary counter observation.
* **B, C-loop harness:** AI-authored scratch C includes the exact unmodified generated `native.c`, calls its actual static `out_quad_wrapper` through a volatile function pointer for every element, wraps each argument and unwraps each result, retains telemetry and writes to a volatile C double array. It uses `clock_gettime(CLOCK_MONOTONIC)` around the loops. It prints the rounding probes and nine values in the runner's normal format, and explicitly reports wrapper telemetry at exit. This changes VM dispatch, generic array operations, loop control, data representation, scheduling/quantum behavior, initialization and call context together; it is **not semantics-equivalent** and cannot isolate loop control, nor is its difference a mathematical upper bound on any one component. Compiler optimization of the C harness is allowed. The thunk cannot simply be forced native without changing its resumable scheduling semantics.

Both manual Bender builds used `cc -O3 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off -w -DBENDER_AOT_NATIVE_INIT -I src/build -I src/src/include p1-native.c p1-native-native/native.c src/build/libbender.a -lm -lpthread -o <output>` from the scratch root. The harness uses the same flags, include paths and library, with `harness.c` in place of the two generated C inputs. SBCL `compile-file` compiled the archived Lisp fixture to a FASL, loaded through an isolated `--script` fixture. The same runner and exact oracle validate all nine binary64 outputs and rounding probes on every process, including warmups. A separate untimed 10,000-iteration probe reports 90,000 calls and zero arity/type failures for both matched baseline and harness; baseline reports one registered wrapper. No count is claimed for the telemetry-disabled variant. Output checks cover final results only, not all intermediate states.

## Results

Two warmup rounds plus 16 recorded rounds of all four arms, 100,000 outer iterations. Each round rotates arm order, reversing in four-round blocks; each arm occupies each position equally often in measured rounds. Runner checks return status, rounding probes and all nine outputs: all 72 processes passed in each study. Timings are child-reported kernel seconds, including loop/control/calls but excluding printing and startup. Bender and the harness use monotonic clocks; SBCL uses its internal real-time clock, whose resolution and implementation differ. Native/SBCL ratios are comparisons of these timed regions, not process-wall ratios.

Matched manually compiled baseline study:

| Comparison, kernel | Geometric mean paired ratio | 95% bootstrap interval | Mean paired difference |
|---|---:|---:|---:|
| baseline / telemetry off | 1.0113 | [0.9861, 1.0289] | 0.208 ms |
| baseline / C harness | 11.0688 | [10.9692, 11.1719] | 18.294 ms |
| baseline / SBCL | 1.8987 | [1.6939, 2.0222] | 9.203 ms |
| telemetry off / SBCL | 1.8774 | [1.6697, 2.0173] | 8.995 ms |
| C harness / SBCL | 0.1715 | [0.1526, 0.1830] | -9.092 ms |

Median kernel times baseline / off / harness / SBCL were **20.096 / 19.5625 / 1.823 / 10.013 ms**. A point estimate of the telemetry reduction relative to the mean paired baseline–SBCL difference is about 2.3%; this is a noisy ratio of estimates, not a confidence interval or a stable causal fraction. The interval for the matched telemetry ratio includes no change. The harness is faster than both despite retaining telemetry; it changes too many other things to attribute that difference to one mechanism or infer a realistic native-loop speedup.

For sensitivity, an earlier otherwise identically scheduled run used the AOT-produced executable instead of the manually recompiled baseline: baseline/off 1.0203 [1.0079, 1.0391], mean paired difference 0.4285 ms; baseline/SBCL 1.9413 [1.8859, 1.9912], mean difference 9.9824 ms. The executable hashes differ despite the same generated inputs and nominal flags; no byte-identical build claim is made. Differences between runs and a wide SBCL interval in the matched run reinforce that small effects are noisy. The matched comparison is preferable because both binaries were built with the same explicit command except the macro.

Intervals are percentile bootstrap of 16 within-round log ratios, 10,000 resamples with Python `random.Random(20261124)` reset per comparison, sorted indices 250 and 9750. They characterize this run's paired sampling variation, not thermal drift, scheduling, serial correlation, multiple comparisons, instrumentation bias or clock differences. No isolation from background activity is claimed.

## Retained scratch evidence and hashes

Scratch evidence may be deleted by the OS. `<root>` is `/private/tmp/ttfx-phase-e.sPru1S`; `measure-matched.py` and `results-matched.json` contain the matched schedule and samples, while `measure.py` and `results.json` contain the earlier AOT-baseline run. The generated C, harness, binaries, logs and FASL are in the same root.

| Artifact | SHA-256 |
|---|---|
| archived `p1.ben` | `f2cc7bbd4a128fb32a622da9f55fdbbb57f9e89e7b1141b5f1b8162b88f38a0a` |
| archived `p1.lisp` | `c297c15f870c41b7461fa0ffc3668c32d10bd035527269ffba63c73434d722c2` |
| runner | `11adf6b84443b552093a211605552a772408eb9a4d3ad67a31e5fe0b60a90779` |
| oracle | `2dad99457cd160b1c63cdcc3dc18a600526e9d9bbaaf98f5c7da2752b28ced58` |
| generated native C | `b4aee1cbe911770adce15687c98f5ee5834a02a5a1b595a648c84f68517999ae` |
| generated AOT image C | `ea6c2eb50299e68805d70326f75fd7e2e29862d6c04ceee94b1f5bddd983a70f` |
| matched baseline | `d361909b0ab96f78962bb9419f891677e13605bc1475d443943ca0ddb7309c6f` |
| telemetry off | `2178efa373078c9caba48ccb234d361892412de8f2e6110444fd00a759b32f0e` |
| original AOT baseline | `82055628b8fd4a53f4bed5f8cac5cec34f71dcc8d569b630eb157179f27f2f34` |
| harness source | `a7b6a890eeed688efc57943265c98dca9432835db163e99d9eb054efb2248b51` |
| harness binary | `f7dc83761dbe9edd361251e936fb82fcea4a5c4b79ac2d7a3cad378a52f4d064` |
| SBCL executable / FASL | `637973b207995b0e191b0cb6d3a02692642c1370a4f143805d1cdfd10ccc4e5e` / `122bd83ff3be8a1c5ec1793a7d800d257e158e5815f271f50870be8770abfc82` |
| matched measurement driver / JSON | `c7c0222bcb36e2fceeec34fbb21ba810b1745c4811df1da2f794c009f2ace590` / `c82ec1d84ee0afe49274da6e8d48a6e66091444b8d3c1bc8f78ce71ec6e79480` |
| earlier measurement driver / JSON | `3087c7ae0b29b059ea64c90ad6744acf4d45d3660f2112a5a4ce2792b38a8a3e` / `8a80f1e4ed3c62628e8ae0046075020c9181cef60b99eeb7bd8734fa2a1d3b2b` |

The exact reproducible isolation of resumable VM loop overhead requires a matched implementation retaining language semantics, guards, representation and stores while varying loop execution alone. This scratch harness does not provide that control; no production change or commit was made.
