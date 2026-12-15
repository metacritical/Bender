# S5 escape evidence from original bytecode

This AI-authored diagnostic implements a slice of [S5](../recovery/analysis.md#s5)
and the site inventory and final-use observations in [Goose #11](../recovery/goose.md#11).
`tools/sa-escape-evidence.ben` exports `analyze`, which accepts an actual Bender
function and reports on one modeled root allocation. The report always has
`:live-authority :none`. The module reads the supplied function's original
bytecode without invoking it, replaying macros, emitting code, installing
an executor, or depending on the source-level call-set analysis.
`compile/escape-report` remains a separate inventory.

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
number. The root reports `:local-only` and `:allocation-sites (4)`; the
callees each report zero allocation sites. Their last modeled use PCs are
7 in `local-array`, 2 in `read-length`, and 0 in `relay` (`ret`). Each PC
belongs to that frame's own bytecode. The ordinary VM result is `3`.
Substituting a same-name function constant that returns its argument changes
the verdict to `:returned-allocation` even though the root bytecode words
are identical.

## What the report means

- Each analyzed frame identifies its source, name, original words, exit PC and
  opcode when available. Analyzed calls include the original call PC, local
  constant-pool index, candidate argument positions, and the child report.
  Only a local `ldc` of a Bender function (possibly copied by moves) proves a
  target; name, source, or matching words do not prove identity.
- `:allocation-sites` is the tuple of original `mkarr` PCs in that frame's
  function, in PC order. `:allocation-site-count` is its length. The inventory
  includes unreachable instructions, sites after a refusal, and breakpoint-
  marked `mkarr` instructions. Repeated calls to the same function can repeat
  its inventory in separate child reports. `:allocation-pc` is the first
  `mkarr` selected by the root walk, if any, even if its elements fail the
  proof. A `:local-only` verdict classifies that one site; the inventory does
  not count eligible sites or runtime allocations. Non-function inputs have
  no bytecode inventory.
- The straight-line slot and pending-argument walk follows the one fresh
  root array through moves and calls. `mkarr` may consume only proven
  scalars. `len` may read only the candidate array. A numeric `:result-alias`
  identifies the formal parameter directly forwarded by a modeled frame,
  even if another parameter happened to hold the same object. `:none` means
  no direct forwarding of a parameter; it does not assert that unrelated,
  pre-existing opaque values are distinct. Returning the candidate at the
  root refuses it even when argument retention is `:none`.
- `:last-modeled-use`, when present, gives `{:pc ... :op ...}` for the last
  instruction in a completed frame that reads, snapshots, or forwards the
  candidate. Copies read the source; a destination clobber alone is not a
  use. `push`, `push2` and `push3` snapshot values, so clobbering their source
  slots cannot erase a later `call`, `call1` or `tcall` use. `call1` appends
  its inline argument after any pending values. The call consumes the
  snapshots even if its callee ignores them. A direct result alias can be
  used again by caller bytecode, including by `ret`; `tcall` has only its
  forwarding PC in the caller.
- A nil `:last-modeled-use` with `:effects :modeled` means that frame did
  not use the candidate. A refused frame gives no last-use observation,
  even when it has already seen a use or has a pending candidate when it
  tries to return. A completed child retains its own observation if its
  caller later refuses. A fully modeled root that returns the candidate
  can report a use and still refuse the allocation as escaping. There is
  no single last-use PC across frames or on unsupported paths.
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
execution. The reported use gives no authority for GC death, root removal,
placement, or code generation. Aliases may remain in slots beyond the last
modeled read. Allocation failure, runtime stack checks or interrupt polls,
debugging/profiling, frame materialization, and GC still matter. In
particular, a stack-limit error can expose the
pending candidate to `debug/arg-stack` even in a chain that normally
returns only its length. An active breakpoint refuses the walk. Inspect
bit 7 of the low opcode byte; a negative immediate can set bit 31 without
setting a breakpoint. The AI-authored suite exercises VM copies and pending
values across clobbers, unused and unreachable sites, heap retention,
identity and mutation, error payloads, and a suspended frame across explicit
`gccollect`.

## Reproduce

Both suites are discovered by `make test`. To run them against an already
built Bender, from the checkout root (set `BENDER` to the binary):

```sh
for suite in test/suite-sa-escape-evidence.ben test/suite-compile-escape-report.ben; do
  env NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 \
    timeout 120s "$BENDER" --no-jit "$suite" </dev/null || exit
  for arena in 0 1; do
    env NATIVE_EXECUTORS=1 BENDER_TOOLS="$PWD/tools" BENDER_NO_PROFILE=1 \
      BENDER_GC_ARENA="$arena" BENDER_GC_VERIFY=1 BENDER_HEAP_VERIFY=1 \
      BENDER_GC_VERIFY_OLD_HOLDERS=1 \
      timeout 120s "$BENDER" --no-jit "$suite" </dev/null || exit
  done
done
```

For the site inventory and last-use extension, the `baa58271b` runtime
(`/private/tmp/bender-resume-base/build/bender`) passed 127/127 escape-evidence
assertions and 65/65 compile-escape-report assertions in each configuration,
with no skips.
