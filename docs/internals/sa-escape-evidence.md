# S5 escape evidence from original bytecode

This AI-authored diagnostic implements a slice of [S5](../recovery/analysis.md#s5)
and the site inventory and final-use observations in [Goose #11](../recovery/goose.md#11).
`tools/sa-escape-evidence.ben` exports `analyze`, which accepts an actual Bender
function and reports on one modeled root allocation. The report always has
`:live-authority :none`. The module reads the supplied function's original
bytecode without invoking it, replaying macros, emitting code, installing
an executor, or depending on the source-level call-set analysis.
`compile/escape-report` remains a separate inventory.

## Proven array case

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

## Proven table case

The AI-authored table fixture assembles a fresh table with one entry
(`:answer` maps to `42`) at original PC 3 (`mktab`). It copies the table
to slot 2 (`movf`) and clears the original slot. An `in` reads the entry
through the copy at PC 7. The last use is a `get` for `:missing` at PC 9,
which overwrites the copy with the lookup result. The ordinary VM returns
`nil`. The report gives `:local-only`, `:table-allocation-sites (3)` and
`:last-modeled-use {:pc 9 :op get}`. The suite also checks hits with
`in`, `inim`, and `geti`, plus `len` and an allocation with no uses.

## Forward joins

The AI-authored `choose-copy` witness in `test/suite-sa-escape-joins.ben`
allocates at PC 2. `jmpno` at PC 3 targets PC 6; the other arm jumps
from PC 5 to PC 7. Both arms copy the array, and `len` at PC 7 consumes
the joined alias. Both VM calls return 1. `:branches` records the original
PC, opcode and target of each reached jump, including unconditional jumps.
Calls on different arms are inventoried by PC, not as a runtime sequence.

The diagnostic explores both outcomes of `jmpif`, `jmpno`, `jmpni` and
`jmpnn`. An unconditional `jmp` discards fallthrough. All targets must be
strictly forward and in the frame; the one root constructor must precede
any reached branch in that frame. A return with outstanding targets refuses
(`:control-flow`), so a completed frame has one common exit. A callee uses
its own edge inventory, snapshots and exit. No loop is unrolled.

At a join only slot facts identical on every incoming edge survive,
including parameter origins and function constant indices. Differing dead
slots are harmless; a later use without a new definition refuses. Pending
arguments must agree in length, order and modeled values (`:pending-join`).
Different last uses must be superseded by a common use or the frame refuses
with `:divergent-last-use`. Reading a candidate as a condition is a use.
Each frame allows at most 64 reached branches and 16,384 units of snapshot
storage, charged cumulatively as one plus the number of slot facts and
pending arguments per jump, then refuses with `:branch-budget`.
Joins rebuild the common facts in a fresh table. Thus snapshots cannot
inherit storage for deleted facts from a wider predecessor. The budget
counts abstract entries, not bytes or hash-table slack.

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
  proof. A frame with `mktab` sites also reports `:table-allocation-sites`,
  `:table-allocation-site-count`, and `:table-allocation-pc` with the same
  meanings for tables. A `:local-only` verdict classifies the one selected
  site. The counts describe original bytecode, including sites after a
  refusal or return; they do not measure eligible sites or runtime
  allocations. A second reached constructor of either kind, or a reached
  constructor in a callee, refuses. Non-function inputs have no bytecode
  inventory.
- The slot and pending-argument walk follows a fresh root
  array through moves and calls, and follows a fresh table through moves
  within its root frame. `mkarr` may consume only proven scalars.
  `mktab` may consume only paired scalar keys and values. `len` may read
  either kind of candidate; `get`, `in`, `geti` and `inim` may read only
  a candidate table and must use scalar keys. The fresh table has no
  prototype and the walk refuses writes, so each lookup yields a scalar
  constructor value or `nil`. The model tracks neither individual entries
  nor lookup values. Passing the table itself to any call refuses, even
  with an exact function constant. A numeric `:result-alias`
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
values across clobbers, unused and unreachable sites, table misses, heap
retention as keys and values, captured tables, identity and mutation, error
payloads, and suspended frames across explicit `gccollect`.

## Reproduce

All three suites are discovered by `make test`. To run them against an already
built Bender, from the checkout root (set `BENDER` to the binary):

```sh
for suite in test/suite-sa-escape-evidence.ben test/suite-sa-escape-joins.ben \
             test/suite-compile-escape-report.ben; do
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

The forward-join extension passed 112/112 join assertions, 268/268
escape-evidence assertions and 65/65 separate inventory assertions in each configuration,
with no skips, using the `baa58271b` runtime
(`/private/tmp/bender-resume-base/build/bender`).
