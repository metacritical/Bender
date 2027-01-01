# Borrowing a temporary string for a table update

AI-authored by OpenAI GPT-6.3 Astra. `--production` requests this
optimization in generated executors. Set `BENDER_WPO_SLICE_HIT=0` at
build time to disable borrowing while retaining ordinary table hits.
`BENDER_WPO_TABLE_HIT=0` disables both. A release build requires `--wpo`
and explicit `1` settings for both switches.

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
nonnegative, in-bounds byte ranges of length 1–256. The index guard
inspects binary64 bits, accepts either sign of zero and leaves floating-point
status untouched on refusal. For example, an invalid start can cause the VM
to raise an error before it ever converts a fractional end. A plain strong table
without a prototype must already contain an equal string key and a
signed 32-bit integer value (excluding negative zero). The probe uses the
same hash and byte comparison as `table/count-windows`. It can cross
tombstones but never grows or mutates the table.

Before commitment both calls must have poll room. Every refusal leaves
the original slice call and arguments in place, including for a miss,
an invalid range or an imminent suspension. On success the executor
consumes both polls and evaluates the checked addition or subtraction
in binary64. Only the numeric value changes. The table retains its
original key, so no new GC reference needs a barrier.

`debug/stack` can read a frame slot even when the program has no more
uses of its value. Before leaving the region the executor creates a fresh
string for the last successful slice and writes the original result,
updater and return slots in order. Reusing the table's string would
expose an alias. A single hit therefore still allocates a string.

For consecutive windows with an invariant source, table, width and
limit, production WPO can keep up to 64 updates together. It verifies
the original forward test (`<` or `<=`), index increment by one,
backedge, slot definitions and predecessors. At run time the pushed
arguments must agree with the live slots, and the next end must fit the
string. Each extra hit needs three available polls: the backedge and
both calls. A miss or failed check ends the batch *before* that backedge;
execution continues at the increment following the last successful
update, with the original scratch slots restored. Equal adjacent keys
see the preceding update. No borrowed bucket survives a collection,
callback, suspension or insertion.

Only slices overwritten within the batch can be elided. The executor
charges each elided birth to the collection counters. When the string
header, payload and terminator fit in a 64-byte slab slot, 63 charges
use at most 4032 bytes. Larger supported strings still use at most
seven charges of up to 512 bytes (3584 bytes). Both fit in the extra
4096-byte page reserved by `bender_native_branch_room`, in addition to
a cursor sync and one actual allocation. As with format fusion,
collection timing can differ.

The executor checks room for 189 or 21 additional polls before the
batch and consumes three per successful additional hit. Insufficient
room leaves just the first hit committed. `BENDER_WPO_SLICE_BATCH=0`
at build time restores the eight-hit limit with individual poll checks.
This extension and its tests are AI-authored by OpenAI GPT-6.3 Astra.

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
It also checks the caller's slots from a subsequent call, a full batch,
repeat keys crossing the signed limit and a miss between successful hits.
