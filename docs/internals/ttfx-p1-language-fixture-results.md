# TTFX P1 language fixtures: bounded results

The user requested these fixtures; the fixtures, runner and this report are AI-authored. They implement the committed `bench/ttfx-kernels/p1_oracle.py` staged `a = 1 - p; b = a * a; result = 1 - b` for the nine points k/8, k=0..8, including both endpoints. They do not use the algebraically simplified polynomial. The rational oracle is authoritative, not another language's float calculation.

The runner validates all nine words for every process, including warmups, before reporting it. SBCL emits raw double bits; Bender emits C `%a` exact hexadecimal floats, which Python decodes to binary64 and packs big-endian. Both preserve the grid's finite values exactly; malformed or mismatching output fails closed. The runner checks host rounding mode, two child arithmetic tie probes, and SBCL's own rounding mode. The probes are necessary checks, not a proof of every possible floating-point configuration. The grid consists entirely of exactly representable staged operations, so it alone cannot distinguish all incorrect rounding modes. Bender's probes use runtime-parsed values. No claims are made about other inputs or subnormal behavior. The runner requires `BENDER_NO_PROFILE=1`, refuses any `BENDER_PROFILE`, `BENDER_PROFILE_OUT`, or `BENDER_AUTO_PGO` setting, does not alter the inherited environment, and disables the source profile file with `-R`. AOT mode requires the caller to supply a binary built from this fixture; the runner cannot attest its provenance or compile flags.

## Reproduction

From repository root, with the local Bender build and SBCL available:

```sh
mkdir -p /tmp/ttfx-p1-build
build/bender --aot bench/ttfx-kernels/p1.ben -o /tmp/ttfx-p1-build/p1-aot
build/bender --aot bench/ttfx-kernels/p1.ben --native --no-auto-pgo -o /tmp/ttfx-p1-build/p1-native
BENDER_NO_PROFILE=1 python3 bench/ttfx-kernels/run_p1.py --mode bender-source
BENDER_NO_PROFILE=1 python3 bench/ttfx-kernels/run_p1.py --mode bender-aot --binary /tmp/ttfx-p1-build/p1-aot
BENDER_NO_PROFILE=1 python3 bench/ttfx-kernels/run_p1.py --mode bender-native --binary /tmp/ttfx-p1-build/p1-native
python3 bench/ttfx-kernels/run_p1.py --mode sbcl
python3 -m unittest discover -s bench/ttfx-kernels -v
```

## Observations

One local macOS run, SBCL 2.6.10, 10,000 grid repetitions, one warmup and three timed processes per mode. All 16 process outputs passed oracle comparison. Wall time includes startup, fixture setup, validation-output formatting and process exit; kernel time is measured within each child using Bender monotonic time and SBCL internal real time, and covers the same nine divisions, staged calls and overwrites into preallocated result arrays per repetition; it includes loop, storage and dispatch overhead, not just arithmetic. Both stop their timers before rounding probes or output formatting. The two clocks have different resolutions and implementations. The processes themselves are not persistent between samples. These are exploratory samples, not a controlled cross-language performance ranking.

| Mode | Timed process wall seconds | In-process loop seconds |
|---|---|---|
| Bender source | 0.012426, 0.012664, 0.012530 | 0.005104, 0.005309, 0.005074 |
| Bender plain AOT | 0.010859, 0.011352, 0.011154 | 0.004451, 0.004527, 0.004494 |
| Bender native AOT | 0.009473, 0.009700, 0.009182 | 0.002779, 0.002800, 0.002817 |
| SBCL | 0.029931, 0.029244, 0.028689 | 0.001102, 0.001172, 0.001054 |

The first AOT warmup processes took approximately 0.56 and 0.47 seconds, much longer than subsequent samples; no cause is asserted. Native build diagnostics indicated `out-quad` was selected as one native kernel, while the top-level loop remained VM code. Four committed oracle unit tests and two runner configuration tests passed. No runtime or sibling repository files were intentionally changed.
