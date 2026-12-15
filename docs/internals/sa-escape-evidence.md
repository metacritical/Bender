# S5 escape evidence from original bytecode

This AI-authored diagnostic implements a first slice of [S5](../recovery/analysis.md#s5)
and the local inventory in [Goose #11](../recovery/goose.md#11).
`tools/sa-escape-evidence.ben` exports `analyze`, which accepts an actual Bender
function and returns one report for its root allocation. The report always has
`:live-authority :none`. The module does not invoke the subject, emit code,
install an executor, or depend on the source-level call-set analysis.

## Proven case

`test/suite-sa-escape-evidence.ben` compiles three separate top-level definitions:

```janet
(defn relay [x] x)
(defn read-length [x] (length (relay x)))
(defn local-array [] (read-length @[1 2 3]))
```

In the qualified binary, `local-array` creates the array at original PC 4
(`mkarr`) and tail-calls `read-length` at PC 7 via constant 0. `read-length`
calls `relay` at PC 1 (`call1`), also via its own constant 0. Both edges pass the
candidate as argument 0. `relay` returns an alias of argument 0 with no
retention. `read-length` consumes that alias with `len` at PC 2 and returns a
number. The root reports `:local-only`, and the ordinary VM result is `3`.
Substituting a same-name function constant that returns its argument changes
the verdict to `:returned-allocation` even though the root bytecode words
are identical.

## What the report means

- Each analyzed frame identifies its source, name, original words, exit PC and
  opcode when available. Analyzed calls include the original call PC, local
  constant-pool index, candidate argument positions, and the child report.
  Only a local `ldc` of a Bender function (possibly copied by moves) proves a
  target; name, source, or matching words do not prove identity.
- The straight-line slot and pending-argument walk follows the one fresh
  root array through moves and calls. `mkarr` may consume only proven
  scalars. `len` may read only the candidate array. A numeric `:result-alias`
  identifies the formal parameter directly forwarded by a modeled frame,
  even if another parameter happened to hold the same object. `:none` means
  no direct forwarding of a parameter; it does not assert that unrelated,
  pre-existing opaque values are distinct. Returning the candidate at the
  root refuses it even when argument retention is `:none`.
- `:argument-retention :none` means no retaining operation was modeled
  in the frame or any analyzed child. A `put`/`puti` that may store an
  argument or the candidate identifies those operands in `:possible-stores`
  and reports `:may-retain`. The write is still refused, since it can mutate,
  dispatch, or raise. Any refused child makes its caller's result and
  retention unknown; the specific evidence is retained in the child report.
  Unknown effects conservatively allow escape. Stopping at the first refusal
  does not establish anything about later instructions.
- The supported call forms are `call`, `call1`, and `tcall` with fixed arity.
  Other calls (including native functions and indirect callbacks), unknown
  slot values at uses, captured environments or closure creation, writes
  through aliases, comparisons, explicit errors or signals, and control
  flow outside this envelope refuse. A recursion check and a 64-frame-visit
  budget bound traversal. The diagnostic does not join call sets or iterate
  recursive components.

The positive verdict is about references in the modeled bytecode on normal
execution. It is not evidence that allocation failure, runtime stack
checks or interrupt polls, debugging/profiling, frame materialization, or GC
behavior can be elided. In particular, a stack-limit error can expose the
pending candidate to `debug/arg-stack` even in a chain that normally
returns only its length. An active breakpoint refuses the walk. Inspect
bit 7 of the low opcode byte; a negative immediate can set bit 31 without
setting a breakpoint. The suite exercises actual VM identity and mutation,
heap retention, error payloads, and a suspended frame across explicit
`gccollect`. There are no placement, allocation-count, or peak-RSS claims.

## Reproduce

The suite is discovered by `make test`. To run just this suite against an
already built Bender, from the checkout root (set `BENDER` to the binary):

```sh
env NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 \
  timeout 120s "$BENDER" --no-jit test/suite-sa-escape-evidence.ben </dev/null

for arena in 0 1; do
  env NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 \
    BENDER_GC_ARENA="$arena" BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 \
    BENDER_GC_VERIFY_OLD_HOLDERS=1 \
    timeout 120s "$BENDER" --no-jit test/suite-sa-escape-evidence.ben </dev/null
done
```

The first run used `/private/tmp/bender-compiler-guard-check/build/bender`.
All three configurations passed 66/66 assertions with no skips. After the
unsigned-word fix, all three passed 74/74 on the `baa58271b` runtime, whose
`src/` matches the `b817a4b88` integration base.
