# Packed feature batches on the Bender VM

**At 32,000 records and 12 update passes, packing cut numeric computation from
28.63 to 16.81 ms, but end-to-end time fell only 7.9%, from 53.60 to 49.37 ms.**
Copying the records into columns cost 3.03 ms; producing complete results
cost an additional 4.63 ms relative to ordinary records. The packed pipeline
also had the higher peak process RSS in a separate measurement.

AI-authored benchmark, correctness oracle, experiment and report, following the
user's requested layout comparison. Both arms run as source on the existing
bytecode VM (`1.43.0-dev-31b8e34f0`); this is not a native AOT result. The
worktree base was `a69ee92b7`. [The path-free receipt](receipt.json) identifies
the measured binary by SHA-256 and contains all samples.

## Original two-arm run

The following numbers and protocol describe the preserved `receipt.json`, not
the later direct-construction run below.

## What was timed

Both arms generate the same array of mutable tables, each containing a numeric
value, an integer gain and a variable-length label. Empty labels, UTF-8 bytes
and embedded NULs are part of the input. The records arm uses the array as-is.
The packed arm copies it into an `:f64` value vector, a `:u8` gain vector, two
`:u32` vectors of byte offsets and lengths, and one owned label buffer that is
read-only after packing. The source rows and destination coexist during the copy.

Each pass reads the **current** value and gain, adds `gain - 8` and a bias that
alternates between `+9.5` and `-9.5`, compares against `[-16, 16]`, and writes
the clipped result back. Each arm then emits the final value (little-endian
binary64), gain (one byte), label length (little-endian u32) and all label bytes
for every row. This consumer needs individual strings: records supply existing
strings, while packed labels are materialized from their spans. A consumer
that operates directly on spans has a different cost.

| Median elapsed time (ms) | Records | Packed |
|---|---:|---:|
| Generate identical records | 20.76 | 20.70 |
| Prepare representation | <0.01 | 3.03 |
| Compute 12 passes | 28.63 | 16.81 |
| Consume all results into wire buffer | 4.20 | 8.83 |
| Starting with records: prepare through consume | 32.83 | 28.69 |
| End to end: generate through consume | **53.60** | **49.37** |

Six sequential fresh-process pairs on an Apple M2 Pro; first arm alternates.
Each process exercises its own pipeline on 256 rows and two passes, collects
garbage, then times one full batch with the monotonic clock and normal GC.
Each subtotal is measured directly in the same run. Ranges for end-to-end
were 52.42–53.97 ms (records) and 49.00–49.90 ms (packed). Startup, warm-up,
writing the completed wire buffer to disk and checking it externally are
outside the timed interval. This short run did not control system load or CPU
frequency and does not establish a break-even pass count.

## Footprint

* **Packed live payload:** `32,000 × (8 + 1 + 4 + 4) + 267,224 = 811,224`
  logical bytes. This excludes vector and buffer headers, spare buffer capacity,
  the owner tuple, source records and output. Both arms produce the same
  683,224-byte output.
* **Ordinary layout:** one array with 32,000 row references, 32,000 tables with
  96,000 populated key/value entries in total, and 267,224 logical label bytes.
  The last number sums label lengths, not distinct string allocations. No byte
  estimate for the retained heap or claim of a compression ratio is made from
  these counts.
* **Peak process RSS:** 14.19 MiB records, 18.72 MiB packed (`/usr/bin/time -l`,
  one separate fresh execution per arm). This includes the VM, warm-up, input,
  output and temporaries. A process high-water mark does not isolate the live
  batch. The built binary returned no optional allocation-count diagnostic;
  the receipt leaves counts null.

## Reproduce

From the repository root:

```sh
python3 -B -m unittest discover -s bench/micro/aot-parity/feature-batches -v
python3 -B bench/micro/aot-parity/feature-batches/run.py --bender build/bender
```

The runner prints JSON by default; `--output`, `--pairs`, `--rows` and
`--passes` are available. Every measured and diagnostic invocation must match
the Python oracle byte for byte. The oracle computes the updates independently
in integer quarter-units, then encodes the expected fields in row order. Tests
cover empty and singleton batches, zero, one and multiple passes, and
string offsets beyond 65,535 bytes.


## Follow-up: construct columns directly

The third arm fills the same columns from the same generators without ever
allocating record tables. It shares the packed compute and consumer with the
conversion arm. This is an AI-authored library-layout experiment using
existing Bender primitives, not a new allocator, public column API, or
change to any of the adoption panels.

On the Apple M2 Pro at `be50b005a` (32,000 rows, 12 passes):

| Representation | Build median | End-to-end median (range) | Peak process RSS |
|---|---:|---:|---:|
| Ordinary records | 21.51 ms | 52.13 ms (50.90–53.26) | 19.50 MiB |
| Pack from records | 25.58 ms | 43.21 ms (42.39–46.34) | 22.06 MiB |
| Build columns directly | 18.51 ms | 36.05 ms (35.70–37.16) | 15.84 MiB |

Build time is generation plus preparation per trial, then the median.
Direct construction was approximately 31% faster end to end than records,
with 19% lower peak process RSS in the separate diagnostic sample. All arms
wrote the same 683,224-byte result. The [follow-up receipt](direct-receipt.json)
contains 12 sequential fresh-process blocks cycling through all six orders,
with `BENDER_JIT=off` and an independent byte oracle on each invocation.
RSS is a one-process high-water sample per arm, not a live-heap estimate;
allocation counters were unavailable. These are VM-only results, not
comparisons with the historical binary or evidence of a default-on win.

**AOT executable output now matches the VM.** The original file defined
`clipped` locally. Source loading installs that macro before compiling its
callers; the whole-file AOT path treated it as a runtime function, returning
an expression tuple instead of a number. Moving the unchanged expression to
[`clip.ben`](clip.ben) gives both paths an imported macro at compile time.
The [image parity receipt](image-parity-receipt.json) covers all three arms
and eight inputs in source, plain AOT, and `--native` image builds. Every
output matched the independent byte oracle. The native build emitted **zero
native kernels** for this workload, so this qualifies image semantics only,
not native lowering or native speed. It does not change general AOT behavior
for same-file macros.

For a minimal AOT reproduction without the import, use a file containing
`(defmacro twice [x] ~(+ ,x ,x))` and `(printf "%j" (twice 3))`: the source
prints `6`, while the plain AOT image prints the unevaluated tuple.
That reproduction now prints `6` from source, plain AOT and `--native`
images: AOT builds evaluate same-file macro definitions at build time
(agent-implemented `tools/aot-same-file-macros.ben`, gated by
`make test-aot-same-file-macros`). The receipts above predate that change
and still use the imported macro.
