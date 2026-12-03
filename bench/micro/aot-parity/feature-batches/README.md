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
