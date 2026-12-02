# Shared executor emitter: eight-microbenchmark offline diagnostic

AI-authored verification under user direction. This checks the unmodified
[vendored Bender port](../upstream/bender/perf.ben) on arm64 macOS. It is not
a live JIT benchmark, a throughput comparison, or evidence of native
coverage for every workload.

## Reproduce

Use Python 3.9+, Apple Clang and a matching `make NATIVE_EXECUTORS=1` runtime
with `bender`, `libbender.a` and `bender.h`. The runtime can be in a separate
checkout; the driver always uses the emitter from this checkout:

```sh
python3 bench/micro/jit-offline/run.py --build /path/to/runtime/build
```

Each subprocess is bounded by a 600-second timeout. The driver prints the
scratch directory (under `$TMPDIR/opencode` unless given an explicit new
directory). It keeps the AOT output, compiler logs, extracted words and
disassembly, and work profiles there. It discards the suite's timer CSV rows.
The [checked-in receipt](receipt.json) records the selected runtime hashes,
input hashes, commands, refusals, checks, and work comparisons.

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
- Substitute only byte-identical bodies into a copy of the normal AOT TU;
  require the whole result to be byte-identical before adding the same
  uncapped work-report instrumentation to both images. Run the normal AOT
  launcher and both instrumented images with all official workload sizes.
  Require the eight exact returned values and print-file byte count and
  SHA-256 from the [VM oracle](../vm-pgo/results-2026-12-01.json), no
  registration refusals, and nonzero entries and native operations for
  each substituted executor. Require exact equality of the full work totals
  and uncapped per-executor work rows, not just the substituted rows.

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

## Observed result and failed gate

The normal AOT image, both instrumented images, and two reruns of the very
same instrumented AOT binary passed all eight answer oracles and matched
the 1,177,795-byte print-file oracle. Both substituted executors did the
same positive native work in both arms: `mandel` had 3,736 entries and
1,627,596 native operations; `pisum` had 150,775 entries and 240,183,811
native operations.

**Full work parity failed; the driver exited 1 after writing the receipt.**
The only difference in the required work rows was `timeit` (ID 2, never
substituted), at 594 native operations in the observed AOT arm and 593 in
the adapter arm. Their instrumented C was byte-identical. The two repeats
of the exact same AOT binary reported 586 and 587 operations for `timeit`,
with no other differences in the required work rows. An initial run also
failed only at `timeit` (585 versus 594). The suite's timing harness
branches on `(< dt best)`, so discarding timing output does not remove
timer-dependent work. The control documents that variation without
excluding `timeit` from the gate.

## Contrast with the live command

The live `BENDER_JIT=clang build/bender-jit` command on the same host targets
one closed arithmetic function (for example
[`polynomial.ben`](../../../examples/desktop-jit/polynomial.ben)). It does not
take the suite or install these loop executors in a running VM. Offline
coverage here means two active shared-emitter bodies across eight checked
workloads; it does not extend the live command's leaf-only coverage.
