# Cross-language benchmark catalog

For source-attributed VM instruction counts and SBCL checksum comparisons, see
the [benchmark bytecode coverage gate](bytecode-coverage/README.md).

See the [application benchmarks](../docs/benchmarks.md) for the current
production comparison with C and Rust and the earlier multilingual session.
`python3 bench/application_report.py --check` verifies the published
Game medians, the README wave times and the million-hop trials. The
[application CSV](results/application-trials-2027-01.csv) preserves
3,548 timed launches in eight independent sessions. Each row contains
one round, with exact process durations in nanoseconds, launch order,
worker count and the shared output digest. `bender` is the default
build for that session. `control` disables twelve production passes;
`aligned` is the alternate Rust program. `clang2` and `clang3` are
Clang at `-O2` and `-O3`. The opt-in columns and diagnostic controls
are described in the [measurement notes](../docs/internals/application-measurements-15a83767d.md).
See [the wave runner](cross-runtime/README.md#use-the-game-production-flags)
for the production WPO command. `make test-stage1-report` also checks
the [historical Stage 1 measurements](results/stage1-688345da3/README.md).
The catalog below has its own workload selection and WPO policy.

The AI-authored catalog contains **80 case rows**. The original 33 comprise
8 warm micros, 11 extended workloads, 9 Benchmarks Game workloads, and 5
Ruby compiler blog workloads. The [Stalin adapter](stalin/README.md) adds 47
distinct entries from the upstream old and FDLCC lists. Workloads that occur in
different suites retain their own inputs and output checks.

```sh
make bench                                      # daily, three blocks
make bench ARGS="--wpo --arms bender-aot-native" # repeat just Bender with experimental passes
make bench ARGS="--deep --list --out build/inventory"
make bench ARGS="--deep --jobs 1 --out build/full-comparison"
```

The AI-authored daily preset runs eight warm microbenchmarks with Bender
Native, C, Rust, Julia, Go, SBCL, Chez Scheme, Zig and LuaJIT. `--deep` selects all 80
workloads, 25 modes, five blocks and the Apple matrix companion. Explicit
arms, suites and block counts override either preset. Use `--blocks 1` for
a quick check. Use five blocks for `wpo_compare.py`.
See the [Chez warm port](micro/upstream/chez/README.md) for its toolchain,
output checks and `make test-chez-warm` smoke test.

`--wpo` is a runner option. It requests bounds hoisting, nested-loop
scalarization, direct calls, captured state, unboxed helpers, recursion and
scalar replacement. It checks generated bounds guards on a fixture before
timing; individual workloads can still be ineligible. `configuration.json`
records the request. These seven switches omit `SPEC`, `GUARDED_CALLS`
and `CALL_ABI` from the [application profile](../docs/architecture.md#what-each-wpo-pass-needs).
Both presets strip inherited `BENDER_WPO_*` settings.
These comparisons exclude profile training and incremental reuse. Run
`make test-full-bench` to check preset selection without benchmarking.

The runner processes suites in sequence and defaults to up to four workers
within a suite. Use `--jobs N` (1–32) to set the limit. Warm measurements
batch languages within each block. Extended workloads, Benchmarks Game and
Stalin cases can run in parallel, with independent Bender compiler processes
for distinct programs. Each compiler sees its whole program. The startup
companion and Apple matrix measurements retain their original scheduling.
Each Game case has its own manifest, input and logs under `game/<case>/`
in concurrent mode. Third-party tools may create extra threads.

Use `--jobs 1` for publication and merge qualification. Concurrent runs
measure performance under contention; `wpo_compare.py` flags all such pairs
for review even when the median improves. The runner records the worker
limit in `configuration.json` and `results.csv`.

It writes the port matrix to `coverage.csv`, per-case medians and
samples to `results.csv`, a detailed `README.md` table, and each suite's own
receipt and build logs in the output directory. Missing ports, absent tools,
failed output checks, and timeouts have separate statuses. `—` means no
accepted timing. Game records load flags for the original attempts; this
command doesn't require a quiet host. Warm micros time within each process.
The other suites include process startup and exclude offline compilation.

Use `--arms` or `--suites` to select a subset, `--blocks` for the number of
blocks, and `--timeout` to cap Game, Stalin, and native peer trials.
`--require-complete` fails if any requested cell lacks an accepted timing.
With `--list`, it fails on missing ports without building or running anything.
The standalone concurrency suite is still available as `make bench-concurrency`;
Apple matrix results remain in the micro panel's own report.

## Optimized Bender-only reruns

Use a clean checkout, Python 3.11+, Clang and the original source fixtures.
The warm matrix test needs the same Julia OpenBLAS library as the original.
`previous` is the absolute path of a completed deep catalog directory.
Use fresh output paths; keep the original samples for comparison.

```sh
export CC=clang NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1
make clean
make -j6 all build/bender.h
build/bender -v
make test-full-bench
for backend in c direct; do
  make bench ARGS="--optimized $backend --deep --no-build-bender --oracle $previous/stalin/results.json --out build/optimized-$backend"
  python3 -B bench/cross-runtime/refresh-wave.py --runtime "$PWD" \
    --revision "$(git rev-parse HEAD)" --optimized "$backend" --out "build/wave-$backend"
done
python3 -B bench/optimized_report.py "$previous" --c build/optimized-c \
  --direct build/optimized-direct --out build/optimized-comparison
```

`--optimized` forces one worker and selects only native Bender. Use `c`
on portable hosts; `direct` requires supported ARM64 Clang targets.
The Scheme suite reuses saved Chez checks after matching the input hashes.
The catalog and wave runner keep their original output checks. Each
backend gets a separate column or report. Retain failures and regressions;
do not choose the fastest individual sample or silently replace a missing
optimized result with baseline data. If a suite needs a retry, pass
`--retry DIR` to `optimized_report.py` with the retry catalogs in `DIR/c`
and `DIR/direct`. Only missing series can be filled. Use identical sources,
block counts, inputs and optimization settings for any repeated workloads.

The AI-authored [builder](optimized_build.py) trains a bytecode image
in a fresh cache before timing. Production must accept the shared WPO
profile except when the compiler rejects a non-replayable stdin workload
or reports zero native kernels. These cases retain static production WPO
and record the reason in `build.json`. This is Bender profile ranking,
distinct from Clang instrumentation.
Training uses benchmark inputs (the warm panel uses `--pgo-replay`, the
combined Ruby-workload executable uses one-thread primes and the Apple
matrix companion trains on a 32×32 CPU example while measuring the original
1000×1000 inputs). This measures in-sample performance for most workloads.
The production command disables JIT and incremental reuse. It requests
guarded type and representation propagation, scalar replacement, numerical
ranges, induction, exact doubling, branch simplification, guarded
[temporary string keys](../docs/internals/slice-hit.md) and recovery-aware
ARM64 copies. Eligibility depends on each function. The compiler retains
checks it cannot prove redundant. Inspect the adjacent `.optimization`
directories for commands, settings, profile acceptance and build logs.
An emitted object alone does not demonstrate native entry. Run
`make test-full-bench` to check preset isolation and profile rejection.

## Comparison modes

| Language | Modes |
|---|---|
| Bender | Native AOT and source loop JIT |
| C, Rust, Julia, Go, Zig, Swift, Java, Fortran | One column each; C uses the configured compiler, Clang by default on macOS |
| Common Lisp | SBCL, using the existing SBCL-best arm for Game |
| JavaScript | Node.js, Bun, Deno, sharing sources where compatible |
| Python | CPython |
| Lua | Lua and LuaJIT |
| Haxe | HashLink/C and HashLink JIT |
| Ruby | CRuby, CRuby + YJIT, Natalie AOT |
| Clojure | ClojureNative (formerly jank) |
| Scheme | Chez Scheme and Stalin Scheme |

These are **25 execution modes**. A listed mode is a comparison target, not
a claim that its toolchain is installed or every benchmark is ported. The
catalog reuses existing sources rather than adding duplicate ports for
execution modes. `make bench ARGS="--deep --list"` is the authoritative per-case
list; it says which ports exist before any runtime is contacted.

## When to add a port

The inventory is a coverage map, not a target to fill every cell. Add a port
when it gives a distinct, comparable measurement with a checkable result.
Keep using the original Scheme workloads for the Stalin/Chez comparison, and
use Bender and other runtimes where the case isolates something useful to the
compiler (such as direct call graphs, higher-order calls, or allocation).
Reuse one source across execution modes where possible. Leave pairs that
would primarily measure an emulation layer, have no scored output, or simply
repeat an existing comparison without a new port.
