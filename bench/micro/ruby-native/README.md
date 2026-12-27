# Natalie blog benchmark companion

## Full CPU comparison

The AI-authored Natalie and ClojureNative ports cover all **28 standard CPU
rows**: eight warm JuliaLang micros, eleven extended workloads, and nine
Benchmarks Game programs. The five blog workloads below are additional.
Install the tools and set `NATALIE_BIN` and `CLOJURENATIVE_BIN` as described
below, build Bender with `make`, and run:

```sh
bench/micro/bench-all --no-build-bender --blocks 5 \
  --langs bender-loop-jit,bender-aot-native,natalie,clojurenative,cruby-yjit \
  --out build/native-peer-panel

# Generate this ignored input once per checkout, if absent.
python3 -B bench/benchmarksgame/game_fasta_reference.py \
  bench/benchmarksgame/expected/input.400000.fa
arms=bender-loop-jit,bender-native,c,natalie,clojurenative
python3 -B bench/benchmarksgame/compare-languages.py build build/native-peer-game --arms "$arms"
python3 -B bench/benchmarksgame/compare-languages.py measure build/native-peer-game --arms "$arms"
python3 -B bench/micro/desktop-jit/competitive-table.py \
  build/native-peer-panel build/native-peer-report --game build/native-peer-game --require-native-peer
```

For a correctness pass, use `--smoke` on the micro runner and `--size small
--pairs 1` on the Game measurement. `--peer-timeout` caps seconds per native
peer launch in the warm and extended suites; Game uses
`--per-language-timeout`. A failed peer case leaves a diagnostic and no
scored cell. The Game build receipt records Natalie’s offline build times.

The warm rows discard one warmup, then report the fastest of five measured
calls per process; every call is checked. `matrix_multiply` calls single-threaded
LP64 OpenBLAS in both peer ports (set `BENCH_OPENBLAS` to an absolute library
path if it cannot be found via `OPENBLAS_PREFIX` or Homebrew). The other
matrix row uses language-level loops. Random number streams and data
representations can differ from the historical ports. Extended and Game
measure whole processes. Extended `json-serde` digests the peers’ compact
serializations in the harness, as it does for Bender. The ClojureNative
prime-sieve stages use lazy filters; Natalie uses Ruby fibers. The regular
CPU tables include per-program peer results. Existing audited subtotals
retain their established scope.

The separate [million-hop scheduler panel](../../cross-runtime/README.md)
accepts `refresh-wave.py --native-peers`. It compares Natalie running the
Ruby fiber port and ClojureNative running a continuation trampoline. The
Apple Metal, MPS, and ANE panels remain hardware-specific.

## Five blog workloads

These AI-authored ports reproduce the five workloads described in Tim
Morgan's [I Built a Ruby Compiler, part 2](https://mpov.timmorgan.org/i-built-a-ruby-compiler-part-2/).
They do not import the blog's timings.

| Row | Work | Exact stdout apart from the final newline |
|---|---|---|
| `hello` | Print from a fresh process | `hello` |
| `primes-1`, `primes-12` | Count primes below 2,000,000 using odd trial divisors. Workers take every Nth odd candidate; the final count includes 2. | `148933` |
| `fib-1`, `fib-12` | 24 calls to naive recursive `fib(30)` split equally across 1 or 12 workers. | `19968960` |

The numeric programs create the requested workers even for the one-worker
case. Ruby uses `Thread.new`, Bender uses `thread/new`, and
[ClojureNative (formerly jank)](https://github.com/clojurenative/clojurenative)
uses futures. These are matched computations with different threading
runtimes. Natalie and both CRuby arms use the same Ruby sources.
ClojureNative runs via `jank run` with its JIT; the Natalie arm compiles via
`natalie -c` and runs the resulting executable.

## Run on one host

Install [Natalie](https://github.com/natalie-lang/natalie#building) or
[ClojureNative](https://book.jank-lang.org/getting-started/01-installation.html)
on the benchmark host. To use binaries outside `PATH`, set `NATALIE_BIN` and
`CLOJURENATIVE_BIN` to their executable paths. `RUBY_BIN` selects the CRuby
executable; its YJIT arm must pass an enabled-mode check. `jank` and
`clojurenative` are both recognized on `PATH`.

```sh
bench/micro/bench-all --suites ruby-native --blocks 5 \
  --langs bender-interp,bender-aot-native,cruby,cruby-yjit,natalie,clojurenative \
  --out build/ruby-native-panel
```

The default `bench-all` run also includes the companion. This is a
**fresh-process** comparison: reported medians include launch, thread setup,
and runtime JIT if applicable. Offline AOT builds are done once per source
program and reported separately. The runner first checks each arm and case
in an unscored process, then times interleaved fresh processes, reversing
and rotating the order across blocks. Every timed result must exit cleanly
and produce byte-exact stdout. An unavailable tool or failed case is shown
with its status and supplies no timing. `--smoke` checks output in one pass
without publishing time cells.

## Publish with the CPU report

Run the command above on the same host as the other CPU panels, and pass its
output directory to `competitive-table.py`:

```sh
python3 -B bench/micro/desktop-jit/competitive-table.py \
  build/cpu-panel build/cpu-report \
  --ruby-native build/ruby-native-panel
```

The full runner groups these five workloads with the extended workloads.
Natalie and ClojureNative appear alongside other languages. The CPU renderer
requires complete non-smoke results for one Bender mode and one comparison
language. `--require-native-peer` explicitly restricts that check to Natalie
or ClojureNative. If the main CPU receipt already includes `ruby-native`, the renderer
reads it directly. Older receipts without this suite can still be rendered
without the publication flag. Results stay separate from the warm micro
tables and their averages.

`make test-ruby-native-panel` tests receipt validation and the publication
gate without optional runtimes.

## First run: December 26, 2026

AI-run on a 12-core Apple M2 Pro, macOS 26.6.2, Bender checkout
`0646f71b3`, CRuby 4.0.10, Natalie 0.1 built from `639103a13328`, and
ClojureNative 0.1 alpha (`print-binary-version` suffix `ba90f0d948e9`).
Five accepted launches per populated cell. These are local medians in
milliseconds, not a rerun on the blog's Linux/Ryzen machine.

| Workload | Bender VM | Bender native AOT | CRuby | CRuby + YJIT | Natalie AOT | ClojureNative JIT |
|---|---:|---:|---:|---:|---:|---:|
| `hello` | 10.315 | 15.669 | 36.892 | 37.121 | 21.039 | 349.558 |
| `primes-1` | 1059.494 | 158.887 | 3085.460 | 443.096 | 812.284 | 7315.493 |
| `primes-12` | 181.246 | 37.697 | 3054.870 | 416.703 | 162.317 | 2430.229 |
| `fib-1` | 1315.947 | 110.444 | 1471.954 | 309.120 | 2544.553 | — |
| `fib-12` | 208.627 | 27.164 | 1451.692 | 307.245 | 4625.691 | — |

Both ClojureNative Fibonacci preflights terminated with `SIGBUS`; neither
contributes a timing. Offline `hello`/numeric image build times were
395/451 ms for Bender and 413/242 ms for Natalie. Bender's build log records
the native recursive path for `fib`. The receipt and table are retained
locally under `~/Bender-Recovery/2026-12-26/ruby-native-0646f71b3/` with
`SHA256SUMS`.
