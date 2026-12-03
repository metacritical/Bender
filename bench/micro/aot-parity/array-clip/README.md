# Guarded array clipping in native AOT

The AI-authored [fixture](fixture.ben) uses ordinary mutable Bender arrays. One
loop caps values above a bound; another floors values below it. The
[compiler rule](../../../../tools/native-array-clip.ben) matches a bounded
unit-increment loop containing a callable indexed read, an ordered comparison
and a conditional PUT. It checks operand slots and jump destinations, including
the temporary index copy emitted by `for`. It works inside an eligible stock
`nx_N` executor; neither the function name nor the fixture is part of the rule.

On arm64 macOS with Apple Clang and 64-bit NaN boxing, the strip guards the
array, in-bounds integral index and length bound, and numeric threshold. An
archive helper checks observer/stack state and FP mode and supplies an
invocation-local view for exact polls. The strip checks each element after
the original read poll and returns to the comparison on nonfinite operands.
The frame always contains
the values of all completed instructions. A mixed element resumes at the
comparison; an interrupted read or backedge resumes at that poll. For an
in-range write the archive PUT helper commits the write and barrier with the
original PC visible; the post-PUT GC check collects when due and exits to the
VM at the next instruction. Generic entries at the store execute PUT in the
VM. The strip retains no backing pointer across a park or collection.

## Check and measure

From an executor-enabled Make build:

```sh
build/bender bench/micro/aot-parity/array-clip/test-plan.ben
python3 -B bench/micro/aot-parity/array-clip/run.py build/clip-proof
```

The independent oracle runs the same bytecode image on the same static runtime
with **no native descriptors registered**. The test compares every active slot,
frame PC and flags, remaining poll credits, full array contents, errors, and
results at each stop. It also checks complete program stdout against the source
interpreter. Cases include a one-credit initial park, mutated frame slots,
array resizing and collection while parked, mixed values, signed zero, NaN,
infinities, out-of-bounds reads, a refused write requiring growth, and forced
post-PUT collection. The instrumented run must actually enter the strip, write,
and take the post-GC exit.

Add `--timing` and use a fresh build directory for eight alternating paired
process blocks per pair. The baseline is the stock native executor explicitly enabled,
with `BENDER_NATIVE_ARRAY_CLIP=0` at emission. Both timing arms use the same
bytecode image, runtime and flags. The `app` pair has telemetry disabled; the
`default` pair has ordinary AOT telemetry enabled. Both run with
`BENDER_NO_PROFILE=1` (no active PGO observer) and without audit hooks.
Each timed call processes 40,000 elements, of which 3/16 need writing; reset
is outside the timed interval. `report.json` contains the raw nanoseconds,
warm medians (first two calls discarded), and the number of paired wins.

In the [AI-authored timing run](diagnostic.json), ordinary telemetry gave
388.25 → 291.25 µs (8/8 paired wins). With telemetry compiled out in both
arms it was 367.5 → 267 µs (8/8). These are warm kernel times, excluding reset.
