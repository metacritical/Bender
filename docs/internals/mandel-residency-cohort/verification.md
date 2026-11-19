# Frozen guarded-residency implementation evidence

AI-authored work under user direction; no timings, commits or pushes by the implementation agent. Terra owns independent audit and measurement. Final cohort `/tmp/mandel-residency-a9rmewnv`, machine-readable `manifest.json` sibling; reproducible builder `../build_mandel_residency.py`.

## Green gates

- `/tmp/mandel-region-tests-9.log`: five builds (ordinary, no-NaN-box, interrupt-disabled, retirement-census, ASan/UBSan) each **716 exact differential comparisons**, **516 optimized visits**. Tests compare all 11 semantic slot payload bits, PCs, return kinds, six telemetry deltas, and all snapshots **inside poll before mutation/return**. Retirement census arrays and overflow arrays are equal. Portable struct padding is not a semantic bit and is not compared.
- `/tmp/mandel-region-tests-1N6KkC7x/native-mandel-region-7LtyKF3a`: emitted controls, build/run logs, test executables. Witness tests refuse each encoded-word mutation and invalid arity/flags/constants/environment metadata.
- Cases include every arbitrary-PC 1..22, first/second/third poll interruption, zero/negative-zero/boundary/out-of-domain/infinite/NaN/nil cr/ci, negative/fractional/zero/INT32MAX/too-large/infinite/NaN/nil captures, capture mutations during the first poll, invalid environment, captured aliases to each slot0..10 and on-stack alias, normal50-iteration return and escape exits.
- `/tmp/mandel-region-golden.log`: **492 byte-identical callgraph cases against HEAD**.
- `/tmp/mandel-region-native.log`: **full existing native executor matrix passed** with region emission opt-in. Evidence `/tmp/mandel-region-native-M6V3TysQ/native-executor-orF1rIoj`.
- `/tmp/pc0-corrected.log`: corrected previous PC0 four-mode matrix **127 checks per mode**, evidence `/tmp/pc0-corrected-sgcImU6I/native-pc0-e3vI5cOU`. Explicit synthetic header-layout correction appended to `../mandel-entry/verification.md`; original logs retained, no production runtime claim inferred from that old flawed portable harness.
- `git diff --check`: passed after implementation.

## Frozen real workload activation

All three arms use the same final workload image C, same runtime archive and same strict-FP flags within each workload. The new experimental region is selected only for PC0 and its exact23-word contract; arbitrary resumes remain generic. Byte-identical outputs: full PBM N200/1600 (N200 checked-in oracle); isolated recurrence N200/400/1600. Recurrence expected checksum N1600 is `60935816` followed by newline.

Separate instrumented activation probes at **the measured N1600**, never timed:

| Workload | PC0 entries each arm | Generic resumes each arm | Guard/resident optimized loop-head visits |
| --- | ---: | ---: | ---: |
| Full Mandelbrot PBM | 2,560,000 | 306,388 | 56,594,233 |
| Isolated recurrence | 2,560,000 | 306,323 | 56,597,238 |

The guard/resident visits match exactly, and polls/resumes remain, so coverage is partial after real interruption. Extra capture-domain guards are common to both experimental arms but are added work relative to split. Two static poll call sites in guard/resident PC0 listings represent region and cold generic fallback, **not two dynamic polls per backedge**.

## Linked data-flow inspection, not declarations

Full workload uninstrumented resident `pc0.asm`, `/tmp/mandel-residency-a9rmewnv/mandelbrot/resident/pc0.asm`:

- `0x100001d68..0x100001d8c`: original-ordered multiply/add/subtract sequence, no FMA. Loop state is carried in FP registers, with register permutations after each iteration; original `zi/zr/i` slots are not reloaded from the VM frame in this arithmetic region.
- `0x100001dac..0x100001dc4`: all computed semantic slots and parameters materialized to VM frame before poll.
- `0x100001dd0`: real `bender_native_poll(1)` call.
- `0x100001dd4..0x100001de8`: FP register permutation preserves loop-carried state in ABI callee-saved registers across call.
- `0x100001df4`: continuing backedge to `0x100001cb4`; `0x100001cb4..0x100001ccc` republishes before live closure/environment validation; `0x100001d0c` calls `bender_env_valid`, capture value is read anew at `0x100001d38`.
- `ci` reload from C stack at `0x100001d10` remains. Prologue spills callee-saved FP registers, and all-slot VM publication remains mandatory. This is **loop-carried FP register residency with explicit observation-seam stores**, not a claim of zero memory traffic, all-temporaries-in-registers, or elimination of poll/capture costs.

Manifest-linked full listings contain cold fallback and telemetry code. Whole listing length and whole binary bytes are not hot-loop instruction counts, and none of these static facts constitutes a timing result. Independent audit should examine the guard-only linked shape too before assigning measured deltas purely to memory traffic.
