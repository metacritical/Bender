# S4 register u32 shift evidence

The AI-authored `tools/sa-u32-evidence.ben` extends the
[S4 diagnostic work](../recovery/analysis.md#s4) to one integer operation:
register `sru`, emitted by `brushift` with a variable count. The
[tuple index report](sa-index-evidence.md) retains its existing contract.
The shift report reads `disasm` on a Bender function. It does not run
the function, replay macros, install an executor, or remove a check.

```clojure
(import ./tools/sa-u32-evidence :as u32-evidence)

(defn shift-max []
  (var shift-count -1)
  (brushift 4294967295 shift-count))

(pp (u32-evidence/report shift-max))
```

On the qualification binary, `shift-max` reports original zero-based PC `2`,
word `66072`, destination slot `2`, lhs slot `1`, and rhs slot `0`. Its lhs
and rhs intervals are `[4294967295, 4294967295]` (u32) and `[-1, -1]` (i32).
The masked count is `31` and the result is exactly `1`, matching the VM.
Each `sru` row includes its original word and source position when available.
The report carries `:live-authority :none`.

## Evidence and refusals

The `JOP_SHIFT_RIGHT_UNSIGNED` numeric path in `src/core/vm.c` requires a
number in `[0, 2³²−1]` on the left and one in `[−2³¹, 2³¹−1]` on the
right. Both must be integral before conversion. `bender_ushr32` in
`src/core/util.h` masks the converted count to its low five bits, so `-1`
acts as `31`, `32` as `0`; an out-of-i32 count is rejected before masking.
The shift cannot overflow u32 and every result is exactly representable
as a Bender number. The report also rejects negative zero on either input.
The VM accepts it, so this restriction only denies evidence.

- `:u32-shift-proven` requires exact in-domain operands from a straight-line
  entry prefix of literal loads, slot copies and no-ops. The result is
  `floor(lhs / 2^masked-count)`. Copies snapshot the source slot, and
  the shift uses both pre-write operands even when slots coincide.
- `:requires-live-operands` identifies an otherwise supported site whose
  operands include an entry parameter. Parameter indices describe
  provenance; they carry no type, value or range evidence. There is no
  predicted result.
- `:unproven-operands` carries reasons such as non-number, nonfinite,
  fractional, negative zero, or out of range. It does not predict what the
  VM will do: non-numbers can dispatch to methods and even reenter the same
  definition.
- A control-flow edge, arithmetic update, mutation, call, suspension,
  earlier shift, or any other unmodeled instruction ends the supported
  prefix. Later rows carry the blocking original PC and opcode. Captures,
  nested definitions and non-fixed arity are unsupported. A breakpoint
  marker anywhere in the function blocks evidence; the original unsigned
  word's low byte distinguishes the marker from a negative immediate.
  `sruim` and other opcodes have no rows.

## Live requirements

A future fast path would need to verify the live definition, frame,
original PC and unmarked word, and honor debugger stepping. It would read
both current boxed operands before writing the destination; validate their
types, widths, integral ranges and zero signs; and recompute the shift
from those operands. Calls, polls, suspensions and reentry require
revalidation. It would box the unsigned result and advance one original
PC only on success. Any miss must run the original instruction at that PC
with the frame and operands intact, preserving error order, overload
dispatch and debugger behavior. The report's `:live-requirements` records
these conditions, but does not check them in a running frame.

## Reproduce

From the repository root, use the existing native-executor-enabled
`baa58271b7b4913d5a6a3ed4ff1856ff05a7e54a` binary. Its `src/` matches
the diagnostic's base `9bccadc65e63f573da48fd3b1f46d53d48e4f924`.
The two suites below run under the interpreter without a build:

```sh
for suite in test/suite-sa-u32-evidence.ben test/suite-sa-index-evidence.ben; do
  env NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 BENDER_TOOLS="$PWD/tools" \
    timeout 120s /private/tmp/bender-resume-base/build/bender --no-jit "$suite" </dev/null || exit
  for arena in 0 1; do
    env NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 BENDER_TOOLS="$PWD/tools" \
      BENDER_GC_ARENA="$arena" BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 \
      BENDER_GC_VERIFY_OLD_HOLDERS=1 \
      timeout 120s /private/tmp/bender-resume-base/build/bender --no-jit "$suite" </dev/null || exit
  done
done
```

The u32 suite passed 174/174 and the tuple index suite passed 96/96 in
each mode. Tests compare exact results, signed and unsigned endpoints,
negative zero, fractional and nonfinite inputs, 2³¹/2³²/2⁵³, overflow and
masking, original-PC errors, slot and mutable aliases, overload reentry,
callbacks, suspension, macro expansion count and active breakpoints.
This qualifies only diagnostic evidence and VM witnesses. Native range
and shift parity gates, analysis of joins and arithmetic, live guarding,
and check removal remain outside this change.
