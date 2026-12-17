# Benchmarks across languages

These AI-run results were collected under the project owner's direction.
The tables below link to complete recorded reports, not new measurements
from building the site. Read the matching rules before ranking a row:
some ports have different numeric, library, or scheduling semantics.

## Current comparison panels

| Report | What is included |
|---|---|
| [17 Dec 2026: CPU comparison and Apple matrix hardware](../bench/results/hot-loop-ef017bec6/README.md) · [CSV](../bench/results/hot-loop-ef017bec6/milliseconds.csv) | Warm microbenchmarks, extended workloads, and the Benchmarks Game. Bender source with the loop JIT off/on and verified native AOT versus Julia, C, Rust, and SBCL. Metal/MPS timings have separate resident and transfer-inclusive rows; ANE was not run. |
| [17 Dec: reproduction and comparability](../bench/results/hot-loop-ef017bec6/NOTES.md) | Exact commands, costly misses such as fannkuch, and the host-load caveats. All timed Game blocks were flagged; the measurements don't establish quiet-host rankings. |
| [16 Dec 2026: extended language panel](../bench/results/languages-4863bde4a/README.md) · [all tables](../bench/results/languages-4863bde4a/tables.md) · [CSV](../bench/results/languages-4863bde4a/milliseconds.csv) | All measured languages, per-program timing and gaps, raw five-sample series, representation variants, PGO versus no PGO, and the million-hop wave. |

## Earlier comparisons

| Report | What is included |
|---|---|
| [6 Dec 2026: broad language panel](../bench/micro/results/2026-12-06/table.md) · [scope caveats](../bench/micro/results/2026-12-06/comparability.md) · [JSON](../bench/micro/results/2026-12-06/results.json) | Classic and extended workloads, multiple Bender execution tiers, and language columns including Zig, Go, Swift, Java, JavaScript, Lua, Python, and Haxe where ports were available. Historic matrix rows have a thread-count caveat. |
| [Million-hop cross-runtime wave](../bench/results/cross-runtime-wave-dd1d66e8/README.md) · [mode matrix and rerun commands](../bench/micro/trampoline-wave-screen/README.md) · [JSON](../bench/micro/trampoline-wave-screen/million-hop-matrix-6e798421.json) | Fiber, task, and process dependency chains; read spawn, handoff, and process totals separately. These are serial-latency workloads, not parallel throughput. |
| [28 Nov 2026: ttfx terminal effects](internals/ttfx-results-2026-11-28-b08173f0a.md) | Five effects against Rust, Lua, LuaJIT, and Chez; whole processes, byte-matched output, and a busy-host caveat. |

## How to read the timings

- **Warm kernel** excludes launch. **Whole process** includes startup and
  any runtime compilation the process took on. Neither includes an offline
  build unless a report explicitly says so.
- Build, profiling, transfer, first call, and warm execution costs are not
  interchangeable. An unreported phase is unknown, not zero.
- A Bender win on one kernel is not a universal speedup. The reports include
  regressions, invalid or missing ports, and output-matching checks.
