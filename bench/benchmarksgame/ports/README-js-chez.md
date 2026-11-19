# JavaScript and Chez Scheme ports (AI-authored)

Agent-generated single-threaded ports of mandelbrot, nbody, spectralnorm, fannkuch, binary-trees.
Same algorithm and FP operation order as `bench/benchmarksgame/<name>.ben`.

## Runtimes
- node /opt/homebrew/bin/node v26.13.0
- bun /opt/homebrew/bin/bun 1.4.4
- deno /opt/homebrew/bin/deno 2.9.8
- chez /opt/homebrew/bin/chez 10.4.1

## Commands (from repo root)
- `node bench/benchmarksgame/ports/js/<name>.js N`
- `bun bench/benchmarksgame/ports/js/<name>.js N`
- `deno run bench/benchmarksgame/ports/js/<name>.js N`
- `chez --script bench/benchmarksgame/ports/chez/<name>.ss N`

Small N: mandelbrot 200, nbody 1000, spectralnorm 100, fannkuch 7, binary-trees 10 (cmp vs `expected/`).
Perf N: mandelbrot 1600, nbody 5000000, spectralnorm 2000, fannkuch 10, binary-trees 16
(cmp vs `build/bender bench/benchmarksgame/<name>.ben N`).

## Results (cmp, byte-identical)
| program | node small/perf | bun small/perf | deno small/perf | chez small/perf |
|---|---|---|---|---|
| mandelbrot | ok/ok | ok/ok | ok/ok | ok/ok |
| nbody | ok/ok | ok/ok | ok/ok | ok/ok |
| spectralnorm | ok/ok | ok/ok | ok/ok | ok/ok |
| fannkuch | ok/ok | ok/ok | ok/ok | ok/ok |
| binary-trees | ok/ok | ok/ok | ok/ok | ok/ok |

## Notes
- JS nbody/spectralnorm use plain arrays (as the .ben); output via `toFixed(9)`.
- Chez uses flonum ops; `%.9f` via exact-rational round-half-even formatter (`fmt9`).
- Chez mandelbrot writes bytes via a binary stdout port.
