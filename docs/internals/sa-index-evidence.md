# S4 tuple index evidence

The AI-authored `tools/sa-index-evidence.ben` implements the first diagnostic
in [S4](../recovery/analysis.md#s4): check the strict `IN` in a counted loop
over an immutable literal tuple. `report` takes a Bender function and
inspects its original `disasm` bytecode. It runs independently of native
inference and does not affect bytecode, check emission, or execution.

```clojure
(import ./tools/sa-index-evidence :as index-evidence)

(defn last-item []
  (def items '(:a :b :c))
  (var i 0)
  (var item nil)
  (while (< i (length items))
    (set item (in items i))
    (++ i))
  item)

(pp (index-evidence/report last-item))
```

The `IN` site reports `:tuple-bounds-proven`, tuple length `3`, and index
interval `[0, 2]` inclusive. The report carries the original zero-based PC,
encoded word, source position when available, receiver and index slots, and
one decision per dynamic `in`. The `:live-authority` field is `:none`.

The same row has `:induction` evidence. The counter starts at `0`, takes
step `1`, and reaches `3` at the exit. The exact inclusive `:read-range`
is `[0, 2]` and `:updated-range` is `[1, 3]`: the final increment reaches
the exclusive limit even though the read never uses that value. The
evidence includes the original header, update, backedge, and exit PCs.

## Evidence

- **Extent:** `ldc` can identify an immutable tuple with an exact length.
  Copies preserve this fact; a join keeps it only when every incoming path has
  the same known extent. Tuple identity and element values are irrelevant.
- **Index:** `ldi` and `ldc` can establish exact signed-32-bit integer
  endpoints. Numbers outside that width, fractions, NaN, infinities, and
  negative zero are unknown. A valid signed integer may still be negative or
  out of bounds. `addim` by `1` carries a nonnegative integer interval only
  when its maximum is strictly below `INT32_MAX`, so the update is exact
  without overflow or wraparound.
- **Control flow:** Slots join at original PCs. Known integer intervals
  form a hull; an unknown incoming slot discards its fact. At a backedge an
  expanding endpoint widens to the corresponding signed-32-bit limit. A
  proven integer `lt` consumed immediately by `jmpif`/`jmpno` can refine its
  left operand on each edge. A path that skips the comparison contributes no
  predicate. In this loop, `len` establishes the right operand and the true
  edge bounds the read and the subsequent increment on every iteration.

## Overflow-free induction

The optional AI-authored `:induction` proof recognizes a contiguous
`len`, `lt`, `jmpno`, strict `in`, in-place `addim` by `1`, and a `jmp`
back to `len` or `lt`. The latter form is emitted when the example binds
`(def limit (length items))` immediately before the loop and tests
`(< i limit)`. In that form `len` runs once, the read destination must
preserve the limit slot, and `:header-pc` identifies `lt`. In both forms
`len` uses the same immutable receiver slot as `in`, and the comparison
and read use the same counter. The branch goes directly to the instruction
after the backedge. The temporary slots and read destination cannot
overwrite the receiver or counter.

The proof checks the original control-flow edges, including unreachable
ones. Outside the loop it permits returns, simple local loads and copies,
and forward control flow. All initial entries must go through `len`, and
the suffix cannot reenter. An initial edge directly to `lt` with a hoisted
bound withholds `:induction`, even if that path supplies the same numeric
limit. Unknown instructions, any other backedge, and breakpoint markers
also withhold `:induction`. The prefix fact walk stops at `len` to establish
one exact initial counter and tuple extent on all incoming paths, before
incorporating the latch.

For initial value `s` and tuple length `n`, the proof requires
`0 <= s < n <= INT32_MAX`. Every read has its index in `[s, n - 1]`
and cannot call or fail on the modeled tuple path. The sole writer
increments the counter exactly in `[s + 1, n]`. The latch repeats the
guard, which first becomes false at `n`; therefore even the final
increment fits signed 32 bits without rounding or wrapping. Zero-trip
loops and different steps withhold this evidence.

## Limits

The strict tuple path in `src/core/value.c` checks for a signed-32-bit integer
key in `[0, length)`. The report records that condition separately from the
integer fact. An empty loop can report `:unreachable`; an unreachable site is
not a bounds proof. `:induction` can be absent (`nil`) even when the ordinary
range walk proves `:tuple-bounds-proven`. The diagnostic ignores profile
observations, parameter types, mutable receivers, conversions, other index opcodes, and most
arithmetic. It declines functions with nested definitions or upvalue
environments. Calls, writes, signals, and other unsupported instructions
clear facts, so the walk may miss valid reads. It makes no claims about
debugger intervention or native backing storage.

## Reproduce

With a native-executor-enabled Bender binary, run from the repository root:

```sh
NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1 BENDER_TOOLS="$PWD/tools" \
  timeout 120s ./build/bender --no-jit test/suite-sa-index-evidence.ben </dev/null
```

For a verifier run, add `BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1
BENDER_HEAP_VERIFY=1` to the environment. Set `BENDER_GC_ARENA=0` or `1` to
select the allocator. The suite checks the loop, joins,
strict-read endpoints and VM results, signed and unsigned width boundaries,
floating-point edge cases, rejected overflow, and invalidation across
slot writes, callbacks, aliased mutation, captures, and suspension. The
induction cases also check the VM's final counter, a one-trip loop, mixed
starts, an extra writer, guard bypass, suffix backedges and reentry, an
unmodeled instruction, and a marked update. Hoisted-bound cases cover
equal-length tuple joins, zero and one trip, mixed starts, a path that
skips `len`, a length taken from a different slot, limit-slot reuse, and
extra edges into both `lt` and `in`.

The suite's two-arm tuple loop reports PC `9`, word `33620794`, receiver
slot `1`, index slot `2`, exact extent `3`, and interval `[0, 2]`. At
implementation time the suite passed 96/96 normally and with all three
verifiers in both arena modes on the compiler candidate `820cc570e`.
The isolated diagnostic also passed all three modes on the `baa58271b`
binary, whose `src/` matches `26ea16f0e`. The compiler candidate includes
separate changes to declaration metadata and bytecode optimization.
With the induction extension, the suite passed 157/157 on the `baa58271b`
runtime normally and with all three verifiers in each arena mode.
With hoisted bounds, it passed 195/195 on the same runtime in all three modes.
