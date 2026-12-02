# Shared executor emitter: eight-microbenchmark offline diagnostic

AI-authored verification under user direction. This checks the
[vendored Bender port](../upstream/bender/perf.ben) on arm64 macOS, first
unmodified and then in an untimed replay of the same kernels. It is not a
live JIT benchmark, a throughput comparison, or evidence of native coverage
for every workload.

## Reproduce

Use Python 3.9+, Apple Clang and a matching `make NATIVE_EXECUTORS=1` runtime
with `bender`, `libbender.a` and `bender.h`. The runtime can be in a separate
checkout; the driver always uses the emitter from this checkout:

```sh
python3 bench/micro/jit-offline/run.py --build /path/to/runtime/build
```

Each subprocess is bounded by a 600-second timeout. The driver prints the
scratch directory (under `$TMPDIR/opencode` unless given an explicit new
directory). It keeps the generated source, AOT output, compiler logs,
extracted words and disassembly, checks, printed files, and full work
profiles there. It discards the suite's timer CSV rows. The
[untimed receipt](untimed-receipt.json) records the equality gates, inputs,
commands, refusals, oracles and runtime witnesses. The original
[real-clock receipt](receipt.json) is retained unchanged.

## What the diagnostic checks

- Extract the eight named benchmark definitions and their statically known
  named callees from the real AOT call graph (20 definitions total). Compile
  and disassemble the original suite as one thunk without evaluating it in
  the extractor. Try the actual adapter's `emit` for definitions with a
  backedge, or `emit-leaf` otherwise. A shape or generic emitter eligibility
  flag is not adapter admission.
- Compare each emitted body's exact bytes through its descriptor against the
  pristine `--aot --native --no-auto-pgo` translation unit at the corresponding
  definition ID. Check original instruction-word correspondence. Compile
  each complete adapter unit, link it on its own against the selected runtime
  archive, and call its getter without registering or executing it. The
  getter has the same symbol in every unit.
- Run the original, uninstrumented AOT launcher at the official sizes.
  Require the eight exact returned values and print-file byte count and
  SHA-256 from the [VM oracle](../vm-pgo/results-2026-12-01.json).
- In scratch only, replace `(defn clock [] (os/clock :monotonic))` with
  a wrapper that returns consecutive positive integers, advancing once per
  call. The original `timeit` still runs all its work and sees `dt = 1` on
  every pass; `(< dt best)` is true only on the first measured pass of each
  workload. The wrapper reports the 80th call and rejects any extra calls.
  Require raw instruction words to be unchanged for every compiled
  definition except `clock`, including `timeit`, and require the full
  generated native TU and registration manifests to match the original
  AOT output exactly.
- Link the untimed image once with its real AOT native TU and once with
  the adapter's matched bodies substituted in that TU. Require every
  accepted adapter body and the resulting entire TU to be byte-identical
  before adding the same uncapped work-report instrumentation to both
  arms. Both arms must pass the same full answer and print-file oracles
  and the clock-call witness, without registration refusals. Require
  nonzero entries and native operations for each substituted executor.
  Compare all native and interpreted work totals and every per-executor
  row exactly, including `timeit` and zero rows. GC statistics remain
  advisory as in the original work-report schema.

## Coverage

| Workload | Primary | Normal AOT Tier-B native activity | Adapter body matched and active |
| --- | --- | --- | --- |
| Fibonacci | `fib` | none | — |
| Parse integers | `parseintperf` | none | — |
| Mandelbrot | `mandelperf` | primary and `mandel` | `mandel` (helper) |
| Quicksort | `sortperf` | primary | — |
| Pi sum | `pisum` | primary | `pisum` (primary) |
| Matrix statistics | `randmatstat` | primary and seven helpers | — |
| Matrix multiply | `randmatmul` | primary and `buffer-rand!`; BLAS call not substituted | — |
| Print to file | `printfd` | primary | — |

Normal AOT emitted no Tier-A kernel. Of the 20 definitions in the workload
census, 15 had a normal AOT Tier-B executor and positive entries and operations.
The other two AOT executors are outside the census: the active `timeit` driver
and `fill-rand!` (zero entries and operations). The adapter admitted two loop
bodies and refused 18 definitions: 16 `:unsupported-call`, two
`:not-closed-arithmetic-leaf`. No closed arithmetic leaf from this suite was
admitted. Both accepted units passed the separate getter/link smoke checks.
The reused AOT loader, not the standalone adapter packaging, activates their
bodies in the suite images. No continuation or live loop handoff is examined.

## Untimed gate and real-clock observation

The original uninstrumented AOT run and both untimed arms passed all eight
answer oracles and matched the 1,177,795-byte print-file oracle. The untimed
arms matched all work totals and all 17 executor rows exactly: 2,215,533,528
native operations, 43,237,512 interpreted dispatches, and 576 native operations
in `timeit`. `mandel` and `pisum` each did nonzero native work in both arms.
Both arms witnessed 80 calls to the replacement clock; no elapsed times
are reported.

In the retained real-clock experiment, all oracles passed but strict work
parity did not. `timeit` (ID 2, never substituted) did 594 native operations
in the AOT arm and 593 in the adapter arm despite byte-identical
instrumented native C. Two reruns of the exact same AOT binary reported
586 and 587 operations for `timeit`. Those were the only work differences;
an earlier run also differed only at `timeit` (585 versus 594).
Discarding the timer CSV does not remove timer-dependent work in
`(< dt best)`. The gate checks that the retained observation and its
same-binary controls have exactly this pattern, then requires full equality
in the untimed replay. It does not filter out `timeit` or accept a tolerance.

## Contrast with the live command

The live `BENDER_JIT=clang build/bender-jit` command on the same host targets
one closed arithmetic function (for example
[`polynomial.ben`](../../../examples/desktop-jit/polynomial.ben)). It does not
take the suite or install these loop executors in a running VM. Offline
coverage here means two active shared-emitter bodies across eight checked
workloads; it does not extend the live command's leaf-only coverage.
