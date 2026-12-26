# Multi-language micro-benchmark panel

AI-authored tooling (agent-implemented, at the user's direction) that builds and runs the eight
JuliaLang micro-benchmarks (`recursion_fibonacci`, `parse_integers`, `userfunc_mandelbrot`,
`recursion_quicksort`, `iteration_pi_sum`, `matrix_statistics`, `matrix_multiply`, `print_to_file`)
across many languages and Bender, and prints the comparison. The benchmark sources live in
`bench/micro/upstream/<lang>/` (official JuliaLang ports, except Bender, Haxe and Zig; see below).

## Run it

    bench/micro/bench-all                 # eight-row, extended, and ruby-native, 5 blocks; builds Bender first
    bench/micro/bench-all --suites extended --smoke --langs c,python,lua   # extended suite only, one check-size pass
    bench/micro/bench-all --smoke         # one run per language, no warm-start spin (a build/run check, NOT a measurement)
    make bench-all ARGS="--langs c,julia,bender --blocks 3"     # same thing through make (bench-all-smoke too)

(`make bench` is the older Bender concurrency/cross-runtime benchmark and is unchanged.)

Options: `--blocks N`, `--langs a,b,c`, `--all-langs` (also run Fortran), `--suites eight-row,extended,ruby-native` (default: all three), `--include-mt`, `--build-hl` (extended: builds HashLink `hl` from source for the HL/JIT arm),
`--out DIR` (scratch/build/results dir, default `$TMPDIR/bender-micro-panel`), `--no-build-bender`.
Output: tables on the terminal, plus `DIR/results.json` (samples, versions, commands, env, host,
build status) and `DIR/table.md`. Re-render the eight-row tables with
`python3 bench/micro/panel/analyze.py DIR/results.json`.
After a run finishes, `make clean-benchmark-builds BENCHMARK_OUT=DIR`
removes generated C sources, C-built executables, and objects from that
panel directory. The receipt, tables, logs and PGO profiles remain.

Default languages: julia, c, rust, zig, go, swift, sbcl, javascript, luajit, python, java, haxe (HL/C),
bender. **Fortran is vendored and builds, but is excluded from the default set** (user decision);
run it with `--langs fortran,...` or `--all-langs`. The eight-row `lua` port is LuaJIT FFI code (the `luajit` arm); plain `lua`
(the installed Lua, 5.5.1) exists only in the extended suite and is skipped by the eight-row suite. Missing toolchains are skipped and reported in
the "Build status" section; they do not fail the run.

The [Natalie and ClojureNative recipe](../ruby-native/README.md) covers the
eight-row and extended suites, the separate Benchmarks Game runner, and five
blog workloads. `cruby` and `cruby-yjit` share Natalie's micro and extended
sources. Use the companion's publication gate for a new comparison report.

## What is measured and fairness rules

- Same workload: each port is the idiomatic upstream program for the same eight rows (sizes and
  checks as upstream). Ports self-time in-process and print `lang,row,ms` (the minimum of their own
  repetitions); a non-zero exit invalidates the run. This is not evidence that
  the ports have equivalent timed boundaries or verify every timed result.
  The AI-authored `make test-panel-scope` audits the stock Fibonacci row:
  all five reviewed sources express `fib(20) = 6765`, but C/Rust amortize each
  clock interval over 1,000 calls while Bender/Julia/SBCL time single calls.
  The latter still need clock, result, and quiet-window qualification. None
  of these stock timings is promoted by the inventory.
  For quicksort, all five source kernels use the lower-center pivot on the
  same finite input, but stock timing includes generation of 5,000 keys with
  different streams or reset policies. Bender and SBCL read the upper-middle
  element **after sorting**; that is not the pivot. The signed-zero regression
  uses common inputs and does not validate the stock timing wrapper.
  The stock parse row times RNG, hexadecimal **formatting and parsing**, and
  round-trip checks. All four comparators use a different input stream or
  reset policy from Bender; C and Rust also time 100,000 round trips and divide
  elapsed by 100. The shared preloaded-input experiment is a separate variant,
  not a matched stock timing or a parse-only benchmark.
  The small Mandelbrot row uses a nominal 21×26 grid and an 80-update cap, but
  Julia, C, and Rust time materialization of the escape counts; Bender and
  SBCL reduce them during traversal. The pi-sum source specifies five million
  terms per invocation, but the final result alone does not prove all 500
  repeats executed. Rust exposes only the last sum, while the other ports
  store each pass using different mechanisms. Neither source review enrolls
  any timing.
  The stock matrix rows generate different inputs and use different numerical
  routes. They are not shared-operand GEMM tests. The print rows all generate
  100,000 lines, but C/Rust start at `0 1` (1,177,785 expected bytes) while
  Bender/Julia/SBCL start at `1 2` (1,177,795 bytes). Matching the intended
  text alone is not proof of matching writes, flushes, or timing boundaries.
- Single thread: `JULIA_NUM_THREADS`, `OPENBLAS_NUM_THREADS`, `OMP_NUM_THREADS`, `VECLIB_MAXIMUM_THREADS`,
  `GOMAXPROCS` and friends are 1; `LC_ALL=C`; Bender additionally runs with its serial settings
  (`BENDER_LANES=0`, `BENDER_NO_PROFILE=1`, `BENDER_ROOT_TURN_REUSE=1`, `BENDER_NUM_THREADS=1`; `BENDER_JIT=off` except in the `-jit` variants, where it is removed from the environment).
  `BENDER_NUM_THREADS` (AI-authored, phase 3f) is Bender's `OMP_NUM_THREADS`: it caps the automatic
  core count of the linalg library (matmul, element-wise, sums), which otherwise uses every performance core.
- Threading audit (AI-authored, phase 3f), what each language could use and how it is pinned (all through
  the env block above, set by `measure.py` for every process, panel and extended suite):
  - C, Fortran, Rust, Go, Swift, Zig, LuaJIT, Bender-BLAS adapter: matrix rows call OpenBLAS (multi-threaded by default) ->
    `OPENBLAS_NUM_THREADS=1` (plus `OMP_NUM_THREADS`, `BLIS_NUM_THREADS`, `MKL_NUM_THREADS`). No ported source uses
    rayon, OpenMP, pthreads or Accelerate for the eight rows; `RAYON_NUM_THREADS=1` is set anyway.
  - Julia: `JULIA_NUM_THREADS=1` and OpenBLAS_jll reads `OPENBLAS_NUM_THREADS=1`.
  - Python/numpy: numpy here is built against Apple Accelerate (`numpy.show_config()`); `VECLIB_MAXIMUM_THREADS=1`
    is honoured (verified: CPU time equals wall time for a 1000x1000 matmul with it, 1.8x CPU/wall without). Accelerate
    may still use the per-core AMX matrix unit, which is not a thread; that is the library's single-core speed, not a leak.
  - Go: `GOMAXPROCS=1` (GC workers are then serialised too). Node and Java: no parallel streams or workers in the ports;
    Java also runs `-XX:+UseSerialGC`; JIT/helper threads of V8 and HotSpot are runtime internals, left alone.
  - SBCL, Haxe/C, Lua, plain Bender VM: single-threaded runtimes. Extended suite: forced single-thread settings per entry in
    `extended/manifest.json`; upstream multi-threaded entries (SBCL spectral-norm/fannkuch) are skipped without `--include-mt`.
- Warm start: a 400 ms busy spin (`spin.c`, compiled by the runner) precedes every process so every
  language starts from the same CPU clock state.
- Alternating blocks: each block runs every language once; the starting language rotates and every
  odd block reverses the order. Reported value = median over blocks.
- BLAS variants: C, Rust, Go, Swift and Zig use the LP64 OpenBLAS configuration
  (`OPENBLAS_PREFIX` overrides); Julia uses its own ILP64 OpenBLAS. The panel
  can build `openblas64-adapter.c` for Bender experiments, but the stock Bender
  matrix source calls its built-in CPU linalg, not that adapter. Configured
  libraries and thread limits still need verification for any measured arm.
- Bender: the repo's own `build/bender` (a plain `make`, no make variables or environment flags: the default build is
  what is measured), with seven execution configurations. Extended PGO is opt-in via
  `--langs bender-aot-native-pgo` or `--langs bender-all`. The old name `bender` means `bender-aot-native`.
  AI-authored definitions: `panel/bender_modes.py`; the exact
  build/run commands and environment of every variant are recorded per suite in `results.json` under `bender_modes`.
  "JIT on" means Bender's automatic arm64 tier (`src/include/bender-auto-jit.h`, docs/internals/auto-jit.md): it is
  compiled into the default build on arm64 macOS and into every `--aot` image unless built with `--no-jit`, and is on
  unless `BENDER_JIT=off`. It only specialises hot fixed-arity straight-line arithmetic leaves (8-32 add/sub/mul,
  256 qualifying entries) still running in the VM: no loops, and it never replaces AOT-native code. Expect small or
  no differences; the columns are still distinct configurations (different launcher/emitter, `--no-jit` also forbids
  executable memory process-wide). Where a JIT variant is not faster the table shows it; nothing is merged.

  | column | build | run env (besides common `BENDER_NO_PROFILE=1 BENDER_LANES=0 BENDER_ROOT_TURN_REUSE=1`) |
  |---|---|---|
  | `bender-interp` | none; `build/bender --no-jit FILE.ben` | `BENDER_JIT=off` |
  | `bender-jit` | none; `build/bender FILE.ben` | `BENDER_JIT` unset |
  | `bender-aot` | `build/bender --aot FILE.ben --no-auto-pgo --no-jit -o EXE` (plain VM image, no `--native`; `-o` without `-c` lets the CLI compile and link it) | `BENDER_JIT=off` |
  | `bender-aot-jit` | `build/bender --aot FILE.ben --no-auto-pgo -o EXE` | `BENDER_JIT` unset |
  | `bender-aot-native` | `build/bender --aot FILE.ben --native --no-auto-pgo --no-jit -o EXE` | `BENDER_JIT=off` |
  | `bender-aot-native-jit` | native with `--no-auto-pgo` and JIT enabled (extended: emit C, then link) | `BENDER_JIT` unset |
  | `bender-aot-native-pgo` | `--native --no-jit`, three builds with two replayable observations | `BENDER_JIT=off` |

  The PGO column pairs with `bender-aot-native`. The AI-authored shared gate uses a
  fresh cache and executable path for each entry in each panel invocation. Both
  native no-JIT arms now use the AOT driver's linker in the extended suite. Observations use an empty stdin file and
  `perf.ben --pgo-replay`, which prints check values without elapsed times and
  sends the print workload's formatted bytes to stdout instead of a file.
  That makes both results and print bytes available to the compiler's exact
  stdout comparison. The third build must merge both observations, publish a manifest, and install the
  verified image before timing can start. Timing uses the ordinary benchmark invocation.
  See [extended PGO](#extended-pgo) for per-entry verification and rerun commands.

  In the default build the interpreter and plain-AOT columns run the executor-free VM (`build/bender`,
  `build/libbender-vm.a`) and the `--native` columns link `build/libbender.a`, which has the native executor tier
  (see `NATIVE_EXECUTORS` in the Makefile). Panels recorded before 2026-12-06 built everything with
  `NATIVE_EXECUTORS=1` and `BENDER_NATIVE_EXECUTORS=1`: their interpreter and plain-AOT columns ran the
  executor-enabled VM (about 10-18% slower on scalar rows, but with linalg's precompiled kernels attached).

  Eight-row runs also set `BENDER_BLAS_LIB` (ILP64 adapter, see above). The analysis adds a compact "Bender modes"
  table per suite (rows x variants, plus ratios to `bender-interp` and to Julia). Smoke check, one variant combination
  confirmed distinct by `BENDER_JIT_REPORT=1`: the JIT variants report `auto-jit: ... backend=arm64`, the `-jit`-off ones
  print nothing.
- Versions of every toolchain are recorded in `results.json`; memory is the child's peak RSS
  (`wait4` rusage `ru_maxrss`, the counter `/usr/bin/time -l` / `-v` print; a wrapper is avoided because
  macOS `/usr/bin/time` strips `DYLD_*`). It is whole-process, including runtime start-up.
- Honest flags: a row whose median is below 0.001 ms is treated as constant-folded or optimised away
  and shown as `INVALID`, listed under "Flagged invalid measurements", and excluded from ratios and
  geomeans (known cases: Swift `recursion_fibonacci`, Fortran `iteration_pi_sum`). Ratios to C and
  Julia and the geomean over valid rows are shown; worst per-row spread is shown to expose noisy runs.
- Rows are not always the same algorithm across languages (RNG streams, BLAS vs scalar loops);
  read ratios with the per-port READMEs in mind.

## Layout

    bench-all            entry point (sh -> python3 panel/run.py)
    panel/run.py         CLI, orchestration, suites, results output
    panel/langs.py       per-language build/run recipes, patch staging, versions
  panel/measure.py     spin, single-thread env, run with peak RSS
  panel/pgo.py         isolated builds, observation provenance, trained-image enrollment
    panel/analyze.py     tables, ratios, geomeans, invalid flags
    panel/fetch-deps.sh  dSFMT v2.2.4 (sha256-checked); lua-sci and lua-xsys at pinned commits
    panel/spin.c, openblas64-adapter.c
    panel/patches/<lang>/*.patch

Sources are copied from `upstream/<lang>` into `<out>/build/<lang>` and patched there; upstream is
never modified. Third-party dependencies are fetched, not vendored: lua-sci
`3fff59405ce1ea6bdee615669b275ce4ccbd02e8`, lua-xsys `aec247aa3a18cdc62338b8eaaec6652fb5127e98`.

## Patches (AI-authored; applied with `patch -p1`)

| language | patch | why |
|---|---|---|
| go | `0001-add-go-module`, `0002-add-go-sum` | upstream ships no module files (its Makefile runs `go mod tidy`); pins gonum |
| rust | `0001-add-Cargo.lock` | reproducible dependency versions |
| swift | `0001-macos-mrand48` | new macOS SDKs mark `mrand48` unavailable in Swift; bind the same libc symbol via `@_silgen_name` |
| lua | `0001-macos-clock-monotonic` | `CLOCK_MONOTONIC` is 6 on macOS (1 on Linux) |

Java needs no patch: the runner compiles with Maven and runs `PerfPure` (pure-Java EJML linear
algebra) because jblas ships no arm64 native library. The Java arm therefore does not use native BLAS.

## AI-authored translations

`upstream/haxe` (HashLink HL/C) and `upstream/zig` are AI-authored translations of the official C
port, not official JuliaLang ports; `upstream/bender/perf.ben` is the Bender port. Their deviations
(for example xorshift RNG instead of dSFMT, scalar matrix loops) are documented in their own READMEs.
All other `upstream/<lang>` directories are the official JuliaLang ports.

## Adding a language

1. Put the port in `bench/micro/upstream/<lang>/`; it must print `<name>,<row>,<ms>` for the eight rows
   and exit non-zero on a failed check.
2. Add a builder `b_<lang>(ctx)` in `panel/langs.py` returning `(argv, env)` (stage + patch with
   `ctx.stage`, build with `ctx.sh`, raise `Skip` if the toolchain is missing), register it in
   `BUILDERS`, `VERSION_CMDS`, and `DEFAULT_LANGS`/`ALL_LANGS`.
3. Put any needed patches in `panel/patches/<lang>/`.

## Suites and the extended-suite plug-in point

`--suites` selects suites; `eight-row` is built in. The extended suite (`bench/micro/extended/`, see its README) (time and peak memory,
`bench/micro/extended/<benchmark>/<lang>/`) is implemented by `bench/micro/extended/suite.py`: if
`bench/micro/extended/suite.py` exists, `--suites extended` loads it and calls `run(ctx)`, which must
return `(results_dict, markdown_tables)`. `ctx` provides `repo`, `out`, `build`, `deps`, `blocks`,
`smoke`, `langs` (requested), `ready` (`{lang: (argv, env)}` for languages already built, including
Bender), `stage/sh/tool` helpers, `measure.run_once(cmd, env, spin_bin)` (returns rc, stdout, wall,
`rss_bytes`) and `analyze`. The results dict is stored under `results.json["suites"]["extended"]`
and the markdown is printed and written to `table.md` after the eight-row tables.

### Extended PGO

Run from the repository root. The Python regression uses generated fixtures and
requires no compiler, benchmark executable, or prior panel data.

```sh
make test-panel-pgo
```

For actual qualification, build `build/bender` and its native library with `make`
and have `cc` on `PATH`. Run the cold and trained arms together:

```sh
make NATIVE_EXECUTORS=1 bench-panel-pgo-smoke ARGS="--out build/p8-smoke"
```

Smoke trains with the manifest's check-size arguments and sets the minimum call
count to zero only during those two observations. A normal run uses the bench
arguments and the compiler's default collection thresholds. On a confirmed
quiet machine, add Julia on `PATH` for the wall-time panel:

```sh
bench/micro/bench-all --suites extended --blocks 5 --no-build-bender \
  --langs julia,bender-aot-native,bender-aot-native-pgo --out "${TMPDIR:-/tmp}/p8-panel"
```

The entry's working directory and arguments carry through collection and compiler
replay, including the data directories for JSON and SHA. Each of the first two
builds must produce one new observation whose output matches the manifest and whose
record identifies the current source content, source path, executable, and replayable
workload. Build three must report that it consumed both observations and installed
an executable, publish a fresh manifest with local profile and oracle files, and
produce an oracle that matches both observations byte for byte. The installed
image then goes through the usual check-size preflight and timed output checks.
A requested extended PGO entry that fails any of these gates has no summary
timing and makes the panel exit nonzero.

`results.json` records per-entry `pgo_training` under `suites.extended`: the
separate build/collection commands, logs, evidence paths, output digests,
published manifest, installed image digest, and the measurement command.
Look under `status` and `failed_pgo` for refusals. On a busy host, use retired
instructions and peak RSS from `/usr/bin/time -l` on macOS with the recorded
command and environment; reserve wall-time claims for a quiet host. The
extended panel's table retains its median convention; raw valid Julia samples
are under `suites.extended.results["<benchmark>/julia"].samples` if a comparison
calls for Julia's fastest pass.

## TODO

- Windows is not supported (no recipes, `wait4`/`patch`/`sh` assumed).
- Linux is supported in spirit (`.so` adapter, KiB RSS) but only macOS/arm64 has been exercised.

## Apple matrix companion

Eight-row runs selecting Julia or Bender also emit an **Apple matrix
multiplication companion** in `table.md` and `results.json`. The stock Julia
Float64 generate-and-multiply score stays separate. The companion compares
Julia Float32 CPU BLAS and Bender native CPU, custom Metal and MPS using the
same binary Float32 operands. It labels device-resident and transfer-inclusive
rows separately. All outputs are checked outside timing. Smoke uses 16×16;
normal runs use 1000×1000 and seven warm calls in each backend process,
independent of `--blocks`. Ratios are descriptive, not equivalent precision
or equivalent timing boundaries across all rows.

`--matrix-threads N` changes only the companion's CPU arms; the stock CPU
comparison still uses its single-thread configuration. If Julia's threaded BLAS
route is unavailable, `--matrix-julia-threads N` explicitly overrides its
worker count and labels the result. GPU rows report both
resident timing and upload–multiply–download timing.

For the source loop-JIT comparison, build with
`make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1` on Apple ARM64 and select
`--no-build-bender --langs bender-loop-jit,bender-jit,bender-aot-native,julia,c,rust`.
`bender-jit` keeps the same automatic leaf tier with loop compilation off.
Benchmarks Game supports the same two source arms as explicit `--arms`.

Private ANE is always reported but requires explicit opt-in with an
ANE-enabled Bender executable. Build that executable in a separate checkout
with `make BENDER_ANE=1 NATIVE_EXECUTORS=1 all`, then run, for example:

```sh
bench/micro/bench-all --suites eight-row --langs julia,bender \
  --ane-bender /absolute/path/to/ane-checkout/build/bender
```

The child is time-limited. Private evaluation does not establish physical
ANE use. Julia MPS and ANE remain explicitly unmeasured; there is no CPU
substitution for those rows. No Julia packages are installed by the runner.
