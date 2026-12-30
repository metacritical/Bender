# Benchmarks Game ports: Python, Ruby, Lua

These historical port checks used spectral norm at 2,000. The
[integrated compiler comparison](../../../docs/benchmarks.md) uses 5,500
and records its own runtime versions, optimized ports and output checks.

AI-authored (agent-generated) single-threaded ports of five Benchmarks Game
programs, translated from `bench/benchmarksgame/<name>.ben`. Same algorithm,
loop structure, and floating-point operation order as the Bender reference.
Each port takes N as its first argument and writes stdout byte-identically to
the Bender program.

## Interpreters used for verification

| Runtime | Path | Version |
|---|---|---|
| Python (newest) | `/opt/homebrew/bin/python3.14` | 3.14.10 |
| Python (system) | `/usr/bin/python3` | 3.9.6 (not used for final checks) |
| Ruby (newest) | `/opt/homebrew/opt/ruby/bin/ruby` | 4.0.9 (2026-10-23), +PRISM, YJIT available (`--yjit`, `RubyVM::YJIT.enabled?` true) |
| Ruby (system) | `/usr/bin/ruby` | 2.6.10 (not used for final checks) |
| Lua | `/opt/homebrew/bin/lua` | Lua 5.5.1 |
| LuaJIT | `/opt/homebrew/bin/luajit` | LuaJIT 2.1.1792588164 |

Ruby was run with YJIT **off** by default in the commands below; the measurer
may pass `--yjit` if it wants the JIT variant. Lua sources are portable across
Lua 5.x and LuaJIT (no `bit` library, no `//`, no `goto`).

## Commands (one invocation per port)

    /opt/homebrew/bin/python3.14 bench/benchmarksgame/ports/python/<name>.py N
    /opt/homebrew/opt/ruby/bin/ruby bench/benchmarksgame/ports/ruby/<name>.rb N
    /opt/homebrew/bin/lua bench/benchmarksgame/ports/lua/<name>.lua N
    /opt/homebrew/bin/luajit bench/benchmarksgame/ports/lua/<name>.lua N

Program names: `mandelbrot`, `nbody`, `spectralnorm`, `fannkuch`, `binary-trees`
(Python/Ruby/Lua files use the same base name; `binary-trees.py`, `.rb`, `.lua`).

Perf sizes: mandelbrot 1600, nbody 5000000, spectralnorm 2000, fannkuch 10,
binary-trees 16. Small sizes: mandelbrot 200, nbody 1000, spectralnorm 100,
fannkuch 7, binary-trees 10.

## Verification

Small-size outputs were compared with `cmp` against
`bench/benchmarksgame/expected/`. Perf-size outputs were compared with `cmp`
against the Bender oracle produced by `build/bender bench/benchmarksgame/<name>.ben <perfN>`.

| Program | Python 3.14.10 small | Python perf | Ruby 4.0.9 small | Ruby perf | Lua 5.5.1 small | Lua perf | LuaJIT 2.1 small | LuaJIT perf |
|---|---|---|---|---|---|---|---|---|
| mandelbrot | PASS | PASS | PASS | PASS | PASS | PASS | PASS | PASS |
| nbody | PASS | PASS | PASS | PASS | PASS | PASS | PASS | PASS |
| spectralnorm | PASS | PASS | PASS | PASS | PASS | PASS | PASS | PASS |
| fannkuch | PASS | PASS | PASS | PASS | PASS | PASS | PASS | PASS |
| binary-trees | PASS | PASS | PASS | PASS | PASS | PASS | PASS | PASS |

All 40 comparisons (20 small + 20 perf) are byte-identical. No port failed.
Timings were intentionally not collected (the measurer times these later).
