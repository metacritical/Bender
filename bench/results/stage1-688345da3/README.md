# Reproducing the Stage 1 measurements

The [benchmark tables](../../../docs/benchmarks.md) and
[compiler diagnostics](../../../docs/benchmark-performance.md) use Bender
`688345da3d96a766d8da785e6621cdeee978c6bb`. These AI-run comparisons
were made on macOS 26.6.2, Apple M2 Pro (12 logical CPUs), with Apple
Clang 21.0.0 and Python 3.14.2. The host was shared. Retain all samples,
report the load and run panels serially. Use a quiet host for comparisons
intended to resolve small differences.

## Check the published numbers

From the repository root, with Python 3.10 or newer, run the script directly
or use its Make target:

```sh
python3 -B bench/stage1_report.py --check
make test-stage1-report
```

Both commands check the retained measurements against the guide. Omit
`--check` from the Python command to print the recomputed rows. A fresh
Git checkout preserves the bytes of the reference outputs, Ruby and Go
ports and JSON downloads even with `core.autocrlf=true`. A line-ending
change to a hashed file counts as a different input.

These checks require no compiler or network access. JSON times use nanoseconds for process
comparisons, milliseconds for Lisp batches and runtime tasks, seconds
for Spec operations and requests per second for loopback traffic.

## Build the measured revision

Start in the checkout containing this report. Keep the reporting scripts
there and build the compiler in a separate clean checkout. The Go runner
and ports arrived in `7b67cfa90` after the compiler was measured.

```sh
report=$PWD
out=$(mktemp -d)
git -c core.autocrlf=false worktree add --detach "$out/compiler" 688345da3d96a766d8da785e6621cdeee978c6bb
cd "$out/compiler"
export CC=clang BENDER_NO_PROFILE=1 PYTHONDONTWRITEBYTECODE=1
make clean
make -j6 NATIVE_EXECUTORS=1 all build/bender.h
build/bender -v
git status --short
```

Expect `1.0.0-688345da3` and a clean working tree. Keep this shell and
working directory for the remaining commands. Use a fresh output path
for each run. Avoid inherited `BENDER_*`, `BENCH_*` and `CFLAGS` overrides.

## Production WPO, C, Spinel and Go

Use Spinel built at `c8adb1c62cf702d16df37a083071464df8c105fa`
and Go 1.27.5. For an existing Spinel build, put the directory containing
its executable first on `PATH` and verify `spinel -v`. To build a copy:

```sh
git clone https://github.com/matz/spinel.git "$out/spinel"
git -C "$out/spinel" checkout --detach c8adb1c62cf702d16df37a083071464df8c105fa
make -C "$out/spinel" deps
make -C "$out/spinel" -j6
export PATH="$out/spinel:$PATH"
spinel -v
go version
```

The first runner generates and checks the FASTA input, compiles all nine
programs, validates outputs, then measures their execution. It also
builds the separate permutation experiment. The second uses the exact
production executables from that run. Only use a trusted build directory.

```sh
python3 -B bench/wpo_spinel_paired.py --out "$out/paired" \
  --full-parity --permutation-control
python3 -B "$report/bench/wpo_go_paired.py" --panel "$out/paired" --out "$out/go"
```

Each run writes `results.json`. In each `blocks` array, the first block
is the discarded warm-up. The key order of `ns` records execution order.
The first session used Spinel `50efd5577`; `paired-october.json` and
`go-october.json` preserve that session separately. The suffix refers
to the Spinel revision. Both sessions used the same Go version.

## Seven-runtime process comparison

Use SBCL 2.6.11, Rust 1.100.1, Chez Scheme 10.4.1 (`chez`), Bun 1.4.3
and LuaJIT 2.1.1795877850. The Rust build script expects Homebrew's
`/opt/homebrew/bin/rustc` and the SBCL runner defaults to
`/opt/homebrew/bin/sbcl`. The sampler uses macOS process information.
The subshell keeps these ten explicit switches local to this panel.

```sh
(
  set -e
  export BENCH_NATIVE_WPO=1
  for pass in TVEC_BOUNDS NEST DIRECT STATE UNBOXED RECURSIVE SCALAR SPEC GUARDED_CALLS CALL_ABI
  do
    export "BENDER_WPO_$pass=1"
  done
  for phase in build measure report
  do
    python3 -B bench/benchmarksgame/compare-languages.py "$phase" "$out/languages" \
      --programs mandelbrot,spectralnorm,fannkuch,binary-trees,nbody \
      --arms bender-native,c,rust,sbcl-best,chez,bun,luajit \
      --size perf --pairs 5 --skip-quiet-check
  done
)
python3 -B "$report/bench/stage1_report.py" --data "$out" --export-languages "$out/languages"
```

`--skip-quiet-check` bypasses the initial idle-host requirement. Sampling
and one retry per flagged group still run. The export checks every output
and exit status, keeping tool hashes, times, load averages and flags while
omitting local paths and process lists. Pair −1 is warm-up; only attempt 0
of pairs 0–4 contributes to the published ratios.

## Lisp kernels and Spec

```sh
python3 -B bench/spec_lisp_loops.py > "$out/spec-lisp-loops.json"
python3 -B bench/spec-lisp-panel/run.py > "$out/spec-lisp-panel.json"
python3 -B bench/spec-tester/run.py > "$out/spec-tester.json"
```

These runners validate results before producing the reports. See the
[numeric loops](../../aot-loops/README.md), [application kernels](../../spec-lisp-panel/README.md)
and [Spec workloads](../../spec-tester/README.md) for the exact timed work.

## Runtime tasks

This panel relies on macOS system SQLite, Bun 1.4.3, Deno 2.9.9,
Node 26.15.1 and npm 11.21.3. Leave the loopback ports in the
26500–26526 range available. Run the driver from a copy of the workload
directory so it writes its samples outside the checkout:

```sh
src=$PWD
cp -R bench/runtime-m2 "$out/runtime-m2"
(
  cd "$out/runtime-m2" || exit 1
  export BENDER_TOOLS="$src/tools" BENDER_PATH="$src/lib"
  python3 -B "$src/bench/runtime-m2/run.py"
)
```

Use `samples.json` only after a successful exit: the harness saves a
partial file after each task. The published copy is named `runtime.json`.
For the two untimed compiler diagnostics, follow the
[separate instructions](../../../docs/benchmark-performance.md#reproduce-the-diagnostics).
