# Phase 8.5: bounded native C compilation

AI-authored prototype and smoke comparison under user direction.

This Phase 8.5 experiment used one launcher and one native translation unit.
For the Phase 9 emitter, shared header, independent object tasks and cache
rules, see [independent native C translation units](wpo-parallelization.md#phase-9-independent-native-c-translation-units).

The default `--aot --native` path generates the launcher and `native.c` in
order, then passes both files to one C compiler-driver invocation. The probe
runs the stock build once with a forwarding `CC` shim that records the real
argv. It then reuses the same generated C files in two modes:

- **One job:** compile `launcher.o`, compile `native.o`, then link.
- **Two jobs:** start both object compiles, wait for both, then link.

Both modes use the captured compile flags, including the AOT source/path
defines and floating-point options. The link call replaces the two source
operands with the two objects in the same order and keeps the runtime archive,
frameworks and libraries in their original positions. A compile failure
prevents linking; one-job mode stops on the first failure, while two-job mode
waits for both children and prints their failures in launcher/native order.
Each link writes to a fresh staging directory on the destination filesystem.
A successful link replaces the output; a failed compile or link preserves it.

## Reproduce

An AI-run follow-up at `b08ad3fa8` on macOS arm64 (Apple Clang 21)
used three alternating pairs on a shared host. Median split compile/link
times were 1.776 s serial and 1.672 s with two jobs; median sampled peak
RSS was 200,336 and 201,056 KiB respectively. Both object hashes were
stable. These measurements exclude Bender analysis and C generation.
They do not justify changing the production default.

```sh
python3 -B bench/wpo_scale.py --out build/scale512 --definitions 512 --density 8
CC=clang python3 -B bench/wpo_native_jobs.py build/scale512/main.ben --pairs 3
```

From the checkout root on macOS or Linux with Python 3.9+, the normal Bender
build dependencies and a native C toolchain (`clang` below):

```sh
make -j2 all
CC=clang python3 -B -m unittest discover -v -s bench -p 'test_wpo_native_jobs.py'
CC=clang python3 -B bench/wpo_native_jobs.py --pairs 2 > build/wpo-native-jobs-smoke.json
```

The tests cover command ordering, concurrent launch, compile failure in both
modes, a partially written failed link, and real AOT parity against both the
stock image and VM stdout. The probe runs the existing
`test/fixtures/wpo-vector.ben` fixture by default. For an isolated comparison,
use a fixed checkout, compiler and environment on an idle host and raise
`--pairs` to collect more alternating pairs. Pass another fixture as a
positional argument, with `--include FILE` for each extra AOT input and
`--arg VALUE` for each program argument. The probe uses
`--native --no-auto-pgo --no-jit` and `BENDER_NO_PROFILE=1`. WPO and toolchain
environment overrides are inherited; record any used in the experiment.

Each pair reverses the previous pair's order. Every run compares both object
files byte-for-byte against the first run and checks for a successful program
exit and exact stdout/stderr parity with the stock image. The JSON records the
compiler, stock command, hashes, and per-run phase measurements. The temporary
paths in the stock command refer to files generated during that invocation.
Compare object bytes within the invocation: a new invocation can embed
different generated paths. Executable file bytes are not compared.

Wall time sums the compiler and linker batch times (process launch through
last exit in each batch). Generation, the stock build, inter-batch bookkeeping,
parity checks, and application execution are outside those times. During each
batch, `/bin/ps` samples RSS for all members of each active compiler process
group. The maximum sum across snapshots estimates the simultaneous RSS peak
in KiB. Samples are separated by at least 10 ms, so short peaks can be missed;
shared resident pages may be counted more than once, and sampling adds
overhead. Report compile and link peaks separately: the larger link phase can
hide extra compile memory in the whole-build peak. Snapshot and active-group
counts help interpret whether overlap was observed.

## Local smoke comparison

Base `cf2b86f8f`, Mac14,10 (arm64, 12 cores, 16 GiB), macOS 26.6.2,
Apple Clang 21.0.0 (`clang-2100.5.3.3`). The shared host's one-minute load was
3.68 before and 3.62 after. This was a fixture check, without host isolation.

| Pair | Jobs | Compile wall (ms) | Link wall (ms) | Total (ms) | Compile peak (MiB) | Link peak (MiB) | Build peak (MiB) |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1 | 552.1 | 103.4 | 655.6 | 101.5 | 123.8 | 123.8 |
| 1 | 2 | 477.5 | 99.5 | 577.0 | 125.2 | 126.0 | 126.0 |
| 2 | 2 | 473.6 | 101.2 | 574.8 | 125.0 | 122.5 | 125.0 |
| 2 | 1 | 549.2 | 100.8 | 650.0 | 99.3 | 124.1 | 124.1 |

Both two-job runs sampled two active compiler groups. Both objects matched
across all four runs, and both program streams matched the stock image. In
these samples the launcher took about 71 ms alone; overlapping it reduced the
split build time by roughly 12% while raising sampled compile peak by about
24–26 MiB. The stock build is an output oracle and input generator. These
numbers do not establish a speedup over the production CLI or for larger
workloads. The experiment covers the optimized native build with automatic
PGO disabled, no external C files and no custom linker flags. Linux was not
tested locally. A production decision needs isolated measurements on a
larger fixture and end-to-end stage evidence.
