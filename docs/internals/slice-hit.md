# Borrowing a temporary string for a table update

AI-authored by OpenAI GPT-6.3 Astra. `BENDER_WPO_SLICE_HIT=1` opts into
this experiment in generated executors with `BENDER_WPO_TABLE_HIT=1`.
The optimized benchmark runner enables both. The normal production build
leaves the slice optimization off.

For example, `bump` can compute `(put t k (+ 1 (get t k 0)))` and a
loop can call `(bump t (string/slice text i (+ i width)))`. The existing
[updater analysis](../../tools/native-table-hit.ben) checks the executed
hit edge from lookup to store and return, including operand order.
The [caller analysis](../../tools/native-slice-hit.ben) checks the raw
instruction words, predecessor sets, and slot SSA. The slice must have
exactly one use, as the key in a two-argument push. Another use, a live
phi edge, or a child capturing the caller cancels the plan.

The [runtime](../../src/core/native_slice_hit.c) checks the actual core
function, the live captured updater and its descriptor, stack headroom,
observer state and the GC budget. It accepts immutable strings and
nonnegative, in-bounds byte ranges of length 1–256. A plain strong table
without a prototype must already contain an equal string key and a
signed 32-bit integer value (excluding negative zero). The probe uses the
same hash and byte comparison as `table/count-windows`. It can cross
tombstones but never grows or mutates the table.

Before commitment both calls must have poll room. Every refusal leaves
the original slice call and arguments in place, including for a miss,
an invalid range or an imminent suspension. On success the executor
consumes both polls and evaluates the checked addition or subtraction
in binary64. Only the numeric value changes. The table retains its
original key, so no new GC reference needs a barrier. The executor
charges the elided string birth to the runtime's collection counters
and clears the dead slot. As with format fusion, this accounts for
pressure without promising identical collection times. No borrowed
pointer survives a collection, callback, suspension or insertion.

On macOS or Linux ARM64 or x86-64 with a native C toolchain, use the
ordinary telemetry-enabled runtime without instrumentation:

```sh
make clean
make NATIVE_EXECUTORS=1 build/bender build/libbender.a build/libbender-vm.a build/bender.h
build/bender -v
BENDER_NO_PROFILE=1 build/bender --no-jit test/suite-wpo-slice-hit.ben
make NATIVE_EXECUTORS=1 test-wpo-table-direct
```

The linked test checks generated sites with the switch off and on,
counts actual commits separately from ordinary table hits, and compares
program output with the interpreter under GC verification, timeslicing
without quantum refill, disabled continuations and forced deoptimization.
