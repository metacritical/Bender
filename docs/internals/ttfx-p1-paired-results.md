# TTFX P1: fresh paired benchmark

This experiment and report were AI-agent-generated at the user's direction. This is a single-machine, single-session microbenchmark, not a general language ranking. The recorded initial HEAD was `2a0344c704560b1864a5b1684c159abef5ae966e`. The build used a `git archive HEAD` copy, not mutable repository build products, in `/private/tmp/ttfx-p1-paired.zZu2n9`. The measurement record reported a clean initial working tree; that pre-archive status is not independently recoverable. Unrelated concurrent untracked work appeared later. No repository runtime files were edited.

## Provenance and build

macOS Darwin 25.6.0 arm64, Apple M2 Pro; Apple clang 21.0.0; SBCL 2.6.10. The archive has no `.git`, so its make build embeds `local`, not the commit ID. `make -j4` used default `cc`, `-O2 -g`, C99 and project flags; bootstrap uses `-O0`. Build log and generated C are retained in the temporary root while it exists. AOT invocations were `BENDER_NO_PROFILE=1 build/bender --aot bench/ttfx-kernels/p1.ben -o <root>/p1-aot` and the same with `--native --no-auto-pgo` for p1-native. Plain AOT uses `-O3 -fwrapv -fno-math-errno -fno-trapping-math`; native additionally uses `-ffp-contract=off -w -DBENDER_AOT_NATIVE_INIT`. Both link the archive's `build/libbender.a`. SBCL compiled the exact Lisp fixture with `compile-file` into a FASL, then the runner's isolated fixture path contained only `(load "<root>/p1.fasl")`; `--script` loads that file on every process. This measures compiled-file loading, not a saved core.

No compiler executable hash was retained at measurement time. The recorded build and FASL causal chain is consistent with the described procedure, but is not cryptographically proven. The hashes below identify recorded artifacts, not proof of their provenance.

SHA-256:

| Artifact | SHA-256 |
|---|---|
| p1.ben | `f2cc7bbd4a128fb32a622da9f55fdbbb57f9e89e7b1141b5f1b8162b88f38a0a` |
| p1.lisp, before loader substitution | `c297c15f870c41b7461fa0ffc3668c32d10bd035527269ffba63c73434d722c2` |
| runner | `11adf6b84443b552093a211605552a772408eb9a4d3ad67a31e5fe0b60a90779` |
| oracle | `2dad99457cd160b1c63cdcc3dc18a600526e9d9bbaaf98f5c7da2752b28ced58` |
| Bender executable | `15a873db34dc6d7ef74306b1cf1ea47e752dd3117d60edf281b63377d1301b85` |
| plain AOT | `055c914093fd7b26618c72eda00b3cdd61856aeccdc2389ba42d0458fb64dca5` |
| native AOT | `719f4706d42e066e3e27249163ad9c94d5d6809650ce9f0c80577b6731159cc9` |
| native generated C | `b4aee1cbe911770adce15687c98f5ee5834a02a5a1b595a648c84f68517999ae` |
| SBCL executable | `637973b207995b0e191b0cb6d3a02692642c1370a4f143805d1cdfd10ccc4e5e` |
| compiled FASL | `bc8a0f6f1e3b499a4b488eabc5e536f6b26493c8e9c6cc58141a8e0d6bca746e` |

Native build diagnostics identify one `out-quad` kernel and a VM top-level loop. An additional untimed execution of the exact measured native binary reported `native_init: registered 1 wrappers` and `out_quad calls=90000 arity-guard-failures=0 type-guard-failures=0` for 10,000 iterations. This proves activation for that probe, not that the entire workload runs natively. Telemetry is compiled into the measured binary and may add overhead.

## Method and data

Two complete warmup rounds and 16 timed rounds, each with all four arms, 100,000 iterations per process. Round ordering rotates and reverses in four-round blocks; the 16 measured rounds place each arm equally often in every position. Each process is launched through the committed runner, which checks return code, rounding probes and every one of nine binary64 results against the exact oracle, including warmups. All 72 processes passed. No profile or auto-PGO environment variables were enabled. The retained adjacent JSON contains each round, ordering, validation-qualified wall and kernel measurements, including warmups. Raw per-child stdout and stderr were not retained, so the individual validation output cannot be independently inspected from the archive. The adjacent AI-authored driver records the exact scheduling and commands; it assumes the same temporary layout. Timing excludes the runner's Python startup but wall includes child startup, loading, fixture output and exit. Kernel measures loop within each child; SBCL and Bender use different clocks. Both include loop and dispatch overhead.

Geometric mean of within-round ratios; 95% percentile bootstrap intervals resample the 16 paired log ratios 10,000 times using Python `random.Random(20261124)` sequentially in table order. Each resample draws 16 paired log ratios with replacement; endpoints are sorted bootstrap estimates at zero-based indices 250 and 9750 (no interpolation). Run `python3 docs/internals/ttfx-p1-paired-analyze.py --check` to reproduce the rounded table and medians and check them against the AI-authored analyzer’s expected output. Ratio >1 means numerator took longer. This quantifies sampling variation only, not machine drift, systematic bias, or multiple comparisons.

| Metric | Ratio | Geometric mean | 95% bootstrap CI |
|---|---|---:|---:|
| wall | source / plain AOT | 1.1341 | [1.1199, 1.1546] |
| wall | plain AOT / native AOT | 1.3867 | [1.3785, 1.3950] |
| wall | native AOT / SBCL | 0.7873 | [0.7557, 0.8163] |
| kernel | source / plain AOT | 1.1531 | [1.1415, 1.1688] |
| kernel | plain AOT / native AOT | 1.5229 | [1.5140, 1.5315] |
| kernel | native AOT / SBCL | 1.9374 | [1.9018, 1.9725] |

Median seconds per process, respectively source / plain / native / SBCL: wall `0.042991417 / 0.038264167 / 0.0276953545 / 0.0342409585`; kernel `0.035739 / 0.031320 / 0.020550 / 0.0105805`. In this setup native has a lower process wall but higher kernel time than SBCL; startup/loading differences matter. The CIs do not establish a portable ranking, and no isolation from background load, power/thermal drift, autocorrelation or execution-order residuals is claimed. Validation covers the nine-point fixture, not arbitrary inputs or all floating-point environments.
