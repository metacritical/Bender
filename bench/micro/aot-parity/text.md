# Direct-to-buffer formatting: native AOT result

Replacing `(buffer/push-string buf (string/format "%d %d\n" i (+ i 1)))`
with `(buffer/format buf "%d %d\n" i (+ i 1))` removed an intermediate
string per line. This AI-authored port experiment uses the existing Bender
API. The file, batching threshold, number of lines and output are unchanged.

| Native AOT measurement | Original | Direct | Julia |
|---|---:|---:|---:|
| Full-suite warm print row (ms) | 21.735 | **14.968** | 5.737 |
| Full suite process (s) | 4.010 | 3.912 | 2.037 |
| Offline Bender build (s) | 1.826 | 1.628 | — |

All six full-suite blocks favored direct formatting for printing (geometric
mean paired time ratio 0.682); only four of six favored it for whole-process
time. Both images passed all eight VM-answer oracles and wrote the exact
1,177,795 bytes (SHA-256 `4d7473befa4e99ff5943720b5d265f0c7572c26840dbda1a0c683d768408a808`).
The unchanged rows and every timing block are in [text-suite.json](text-suite.json).
These two images used the canonical matrix paths, **not** the later matrix
experiments. The print improvement must not be added to a different panel.

The [isolated same-image comparison](text.json) gave 21.585 vs 14.947 ms.
The hex diagnostic on 1,000 numbers from the existing seed took 0.143 ms for
the original round trip. On precomputed identical numbers/strings,
**format and check** took 0.118 ms and **scan and check** 0.045 ms (median,
three launches). The checks, input accesses and allocations differ across
paths, so these probes are not additive phases. Formatting is the next
target before further reader specialization.

## Bare integer conversion in the runtime

The follow-up emits the **same** two AOT C files once, then links them
against the old and new runtime archives. The AI-authored runtime change
formats only bare `d`, `i`, `u`, `o`, `x`, and `X` directly; flags, widths,
precision and other specifiers keep `snprintf`. It uses the original
argument validation and preserves signed decimal, full unsigned range,
case, partial writes and missing-argument errors. Both images in this
comparison already use the direct `buffer/format` print port.

| Warm row (ms) | Old runtime | New runtime | Julia |
|---|---:|---:|---:|
| Integer parsing | 0.146 | **0.101** | 0.0425 |
| Print to file | 14.984 | **5.613** | 5.561 |

Both changes won in all six paired blocks. Both images passed all eight
result checks and matched every output byte. The new print median is
0.9% slower than Julia here, too close to declare parity from this panel.
The [receipt](format-suite.json) contains all samples, code hashes, link
times and other suite rows. `test/suite-pp-integer.ben` also checks edge
values and compares thousands of conversions with the old width route.

```sh
make -j4 NATIVE_EXECUTORS=1 ROOT_TURN_REUSE=1
python3 -I bench/micro/aot-parity/text-probe.py NEW_TEXT_DIRECTORY
python3 -I bench/micro/aot-parity/text-suite.py NEW_SUITE_DIRECTORY
python3 -I bench/micro/aot-parity/format-suite.py NEW_FORMAT_DIRECTORY OLD_RUNTIME_ARCHIVE
```
