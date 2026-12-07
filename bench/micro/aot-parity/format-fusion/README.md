# Original-PC fusion of `string/format` + `buffer/push-string`

> **Update (Phase 3e, AI-authored):** the fusion is now on by default and
> `BENDER_NATIVE_FORMAT_FUSION` no longer exists, so the `off` arms below
> cannot be reproduced with the switch any more. The runtime helper had been
> declining every site since the AOT image started setting the FFI-JIT
> sandbox bit (it required `sandbox_flags == 0`); it now ignores that bit,
> pushes `string/format`'s own C frame around the formatter (format errors
> unwind through the same frames as in the VM), bounds bare integer
> conversions at 24 bytes instead of 256, and falls through to the ordinary
> call code on a decline. Gate: `make test-native-leaf-call`.

AI-authored, opt-in AOT lowering under user direction. On the **unchanged**
vendored `bench/micro/upstream/bender/perf.ben`, the print row drops from about
**11.33 ms to 5.29 ms** and lands **below Julia 1.13.4's 5.72 ms** in ten
paired blocks. This is the first of the eight rows where Bender beats Julia.
It is an AOT gain: the live JIT recorded zero entries in every arm.

| Ten-block warm median (ms) | Off | On | Julia |
|---|---:|---:|---:|
| Ordinary native AOT, print | 11.316 | 5.323 | 5.716 |
| Full native executors, print | 11.331 | **5.294** | 5.716 |

Full-tier on/Julia paired median **0.935**, **10/10** wins; off/on paired
median ~0.47, **10/10** wins in both tiers. All eight Bender results and the
exact 1,177,795 print bytes matched the VM. [Full receipt](suite.json).

The other seven rows are unchanged (see `suite.json`), and the geometric mean
is still 5.19× — this retires **one** row, not the parity goal. Matrix
statistics remains a different contract (BLAS and two statistics in Julia,
ordered scalar loops and one statistic in Bender).

## What it does

The emitter (`tools/native-format-fusion.ben`) recognizes only the original
bytecode shape, never a function name, benchmark, profile or source hint:

```text
ldc R <format string>      ; or another pure write to R
push3 R arg1 arg2          ; the string/format argument stack
ldc C  <cfunction string/format>
call R C                   ; original PC k
push2 B R                  ; destination buffer
ldc C2 <cfunction buffer/push-string>
call W C2
```

It proves no branch enters the four-instruction window, that `R` is dead until
a pure write kills it, that no loop back-edge can re-enter before that write,
and that the successor PC exists. `BENDER_NATIVE_FORMAT_FUSION=1` at AOT build
time installs a guarded helper at the original `call` PC. The helper
(`src/core/native_format_fusion.c`) rechecks both live callees, the argument
count, the destination buffer, observer/GC/poll state and a conservative
output bound on every entry. It then formats with the *same*
`bender_buffer_format` used by `string/format`, into the destination's spare
capacity through a non-reallocating view, and commits the new count only after
the formatter returned. A panic mid-format therefore leaves every observable
byte and the count untouched. Anything outside the proof declines, and the VM
executes the original instructions at the first unexecuted PC.

Formats with flags, widths, precision, or `%v`/`%p`/`%j`-style user callbacks
decline. `BENDER_NATIVE_FORMAT_FUSION=0` (or unset) restores byte-identical
emission: the 492-case golden gate passes both ways.

## Verification

- [VM/native differential](verification.json): 15 cases covering bare `%d`,
  `%x`, `%X`, `%o`, `%u`, `%f`, `%e`, `%%`, negative values, missing values,
  wrong argument and format types, invalid/trailing conversions, a 300-byte
  literal, buffer growth, and a 5,000-iteration case that forces quantum
  parks. Release and [ASan/UBSan](verification-san.json) produced the same
  trace SHA-256 `f86566319d9e31639233ed751b5a01fb2f46bd9d6096635af881182fec235f5a`
  with **75 parks, 5,018 fused hits and 12 refusals**.
- `make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_SET=BENDER_NATIVE_FORMAT_FUSION=0`:
  492 cases byte-identical (also with the switch unset).
- `make -j4 NATIVE_EXECUTORS=1 test test-profiled test-install-aot`: passed.
- Ten alternating serial blocks with shared single-threaded ILP64 OpenBLAS,
  one Julia thread, best-of-five warm timings per launch, and separate JIT
  reports; the timed binaries have generated telemetry off.

This is a same-host diagnostic, not quiet-host promotion evidence; host
occupancy was not recorded per block. The switch stays opt-in pending that
replication. Hard `--no-jit` and VM fallback remain available.

## Reproduce

```sh
make -j4 NATIVE_EXECUTORS=1
python3 -IB bench/micro/aot-parity/format-fusion/proof.py build/ff-proof
python3 -IB bench/micro/aot-parity/format-fusion/proof.py build/ff-proof-san --sanitize
python3 -IB bench/micro/aot-parity/array-affine/suite.py build/ff-panel \
  --experiment format-fusion --blocks 10
python3 -IB bench/micro/ratios.py build/ff-panel/receipt.json --arm full-on
```

Use fresh output directories. The suite builds four images; the `on` arms set
`BENDER_NATIVE_FORMAT_FUSION=1` at AOT emission, the `off` arms set `=0`.
