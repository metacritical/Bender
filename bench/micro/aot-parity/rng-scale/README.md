# Eight-row optimization screen

AI-authored, on the Apple M2 Pro. Each experiment used twelve alternating
process pairs on the cumulative native AOT image. These are warm times; the
receipts include the other seven rows and process times. Each comparison has
its own control: the gains cannot be added.

| Change | Target row | Control → change | Paired wins |
|---|---|---:|---:|
| Carry the cell/row/column indices through each granted matrix slice | Matrix statistics | 41.656 → 40.037 ms | 12/12 |
| Emit two decimal digits per division in bare integer formatting | Print to file | 5.938 → 5.880 ms | 9/12 |
| Scale the 52 random bits directly by 2⁻⁵² | Parse integers | 0.098 → 0.0965 ms | 9/12 |

The **matrix cursor** change is in the opt-in amortized matrix library; it
does not specialize for any one matrix dimension. The oracle still matched
23,017 records, and the proof charged 21,000,052 products exactly. It retained
the 20-product maximum between interrupt checks and passed the queued-peer
and partial-grant checks. [Module transfer receipt](cursor-screen.json).

The **RNG** change removes the tail call to `ldexp` in the runtime's
uniform-double generator on arm64. The new instructions end in a scaled
integer-to-double conversion. For binary floating point the conversion and
scale are exact throughout the domain, including zero. Comparing 2,097,152
draws with the old conversion across four rounding modes also checked the
following RNG word. There was **no resolved gain on matrix multiply** (6/12).
Both arms matched every suite answer, the complete print file and the 24 MB
DGEMM witness. [Runtime receipt](receipt.json).

The [formatting screen](decimal-screen.json) retained the full 1,177,795-byte
print oracle. Its difference is small; it is not evidence of Julia parity.
None of these results measures JIT execution. For actual runtime compilation
see the [auto-tier screen](../../desktop-jit/auto-screen.json).

Reproduce the RNG comparison from a cumulative `panel.py --array-regions`
results directory with the binaries and modules still present:

```sh
python3 -IB bench/micro/aot-parity/rng-scale/screen.py build/ordinary-eight build/rng-screen
python3 -B bench/micro/aot-parity/matrix_calls.py build/cursor-proof
```
