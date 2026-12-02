# Exact-shape Mandelbrot AOT witness

AI-authored benchmark-only experiment under the user's direction. This targets
the **23-word, 9-slot** `mandel` executor emitted for the Julia microbenchmarks
port (`zr=cr`, `zi=ci`, fixed cap 80), not the older captured-limit 11-slot
experiment. The ordinary emitter, canonical benchmark, runtime, ABI and
defaults are unchanged. This fixture does not justify production promotion.

## What changes

`mandel-register.py` takes the ordinary native AOT output and finds the single
executor with all 23 expected encoded words. It verifies the full executor
and descriptor against the parent's emitted C, normalizing only the generated
ID, and also verifies the emitted numeric boxing/strict-FP prelude. No selection
depends on the function name. The normal AOT registration and exact runtime
descriptor validation still apply. The generated candidate adds a branch at
`L0` only. A word change or a different generic lowering is an error rather than
a reason to try the new loop on an unknown shape.

The branch requires Apple Clang arm64, binary64 nanbox with inline boxing,
explicit opt-in and a non-instrumented build. Auto-PGO, native telemetry,
retirement census, commit probe, site profiling, opcode histogram and disabled
interrupts all exclude it. A live profiler (or breakpoint, overflow or
force-deopt request) fails the existing `bender_native_s4_enter_ok(f, 0)` guard;
the `0` performs **no** poll-budget lookahead. Mid-function starts, including
resume after a park, stay in the unchanged executor.

The coordinate guard tests magnitude bits, so nonnumeric values, infinities and
even signalling NaNs enter original `L0` without a speculative FP operation or a
slot write. Within `[-2,2]`, any continuing iteration has a rounded square-sum
`<=4`, which implies both inputs to the update have magnitude `<3`. With the
constant coordinates bounded by 2, the update's next components have magnitude
less than 32, even with directed binary64 rounding. Their next square-sum is
finite, so the arithmetic cannot create a NaN or a value confused with a type tag.
`n` remains an exact integer up to 80. The template keeps the original operation
dependencies, notably `(2*zr)*zi`, not `2*(zr*zi)`, with contraction off in both arms.

All seven modified slots (`s[2]..s[8]`) are published as in the original before
every taken backedge poll; the two arguments are unchanged. Each original
`bender_native_poll(1)` still runs, including the
poll that expires, returning interrupt at the same unretired PC21 (`4294962716`).
Resume uses original `L21`, including its poll. Escape publishes its own exact
scratch values; reaching 80 changes only the limit comparison from the last
published state. Both return to the VM at PC22 (`1027`), not directly to the
caller. The real poll only samples suspension and debits the quantum: it does not
allocate, grow the frame or call out to Bender code. The experiment nevertheless
publishes **before** nonfiring polls, not just on interruption.

## Reproduce

On Apple arm64 with Apple Clang, Python 3, Julia and `otool`, from the repository root:

```sh
make -j8 NATIVE_EXECUTORS=1
# New scratch directory; this is untimed.
python3 bench/micro/aot-parity/mandel-register.py verify ../mandel-register-proof
# Only in an idle timing lane; no other workload runs concurrently.
python3 bench/micro/aot-parity/mandel-register.py panel ../mandel-register-proof
```

`verify` constructs `mandel.ben` from the shared witness generator, the unchanged
upstream `mandelperf` and the single-row [panel driver](mandel-panel.ben).
It emits once with `--aot --native --no-auto-pgo -c`, then links both arms with
the same image C, static runtime and O3/FP options (`-fno-trapping-math`,
`-ffp-contract=off`). It writes the whole commands, settings, logs, C artifacts,
disassembly, vector bytes and `verify.json` to the scratch directory. See the
[untimed receipt](mandel-register.verify.json) for the recorded run.

The AI-authored [differential](mandel-register-check.c) calls the actual VM poll
at each native backedge, comparing all nine slots bit-for-bit *before* each
poll and on exit, as well as remaining quantum, result, bytecode PC/word, and
sticky FP exceptions. Tests include quantum budgets 0–3, 79–81 and unlimited;
external suspend; all arbitrary PC entries; an 80-park refill/resume chain; a
live profile state; signed zero, subnormal, infinities, quiet/signalling NaNs
and a nonnumber; and all four rounding modes in a strict-FP differential
build. The active build passed 1,265 pairs with 298 fast entries and 450 parks.
All disabled configurations passed with zero fast entries. The full AOT
candidate matched VM bytes and the Julia 546-cell matrix, as well as the rest
of the shared witness. A separate attestation image counted 546 fast entries
both in the vector witness and through the actual timed `mandelperf` caller.
The measured images have no attestation hook.

The linked candidate `_nx_2` uses `d15` for the new real component, `d13` for the
imaginary component and `d8` for the iteration count across
`bl _bender_native_poll` at `0x100001380`. On its nonfiring branch it compares
`d8` and moves `d15` into an FP temporary to loop; no slot loads reload this
state. The compiled original poll at `0x1000013ec` instead reloads the count from
slot 4, and the generic loop reloads the components. The candidate still emits
the stores and has a separate generic poll for arbitrary starts. Apple Clang
also eliminates the repeated squares in the scalar arm and lowers multiplication
by two to addition of a value to itself; this is not a register-residency-only
experiment. Addresses are illustrative for the recorded binaries.

The panel uses six sequential original/candidate pairs with alternating launch
order. Each fresh process performs three untimed 128-grid batches and reports
five timed batches of 128 calls to `mandelperf`. Batch times exclude process
startup; every batch checks the aggregate, and `panel.json` records each
sample, order, process wall time, load and binary hashes. No suite timing or
Julia timing is involved.

The [six paired blocks](mandel-register.panel.json) gave **0.1814 ms →
0.1059 ms** per Bender grid; all six candidate/original ratios were
between 0.580 and 0.598. This is the exact-shape standalone experiment,
not a full-suite score or a claim of Julia parity.
