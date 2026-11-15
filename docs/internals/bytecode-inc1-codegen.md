# Bytecode increment 1: compiler-only codegen fixes

**AI-authored.** An agent implemented this increment and wrote this note. The
project owner chose the scope from the earlier agent-generated audit
(`tmp/bytecode-quality-audit.md`, §5) and decided the quantum poll question
below. No opcode was added; every change is in the compiler.

## What changed

| Item | Source shape | Before | After |
|---|---|---|---|
| (a) | `(if (= nil x) …)`, `(= x nil)`, `(not= nil x)` | `ldn; eq/neq; jmpno` | `jmpnn` / `jmpni` |
| (b) | `(if (nil? x) …)` | `push x; ldc nil?; call; jmpno` (+ `ldn; eq; ret` in the callee) | `jmpnn x` |
| (b) | `(if (not x) …)` | `push x; ldc not; call; jmpno` | `jmpif x` |
| (b) | `(not (nil? x))`, `(not (= nil x))`, `(not (not x))` | nested calls | `jmpni` / `jmpni` / `jmpno` |
| (c) | `(def r (f …))`, `(var r (f …))` | `call T; movn r T` | `call r` (the temp is named in place) |

(a) and (b) apply to `if` conditions (therefore `when`, `unless`, `cond`,
`case`, `and`/`or` arms) and `while` conditions. Values in non-branch
position are unchanged: `[(nil? x) (not x)]` still calls.

Implementation: `benderc_branch_cond` in `src/core/specials_cond.c` and
`benderc_bind_pair` in `src/core/specials_def.c` (split from specials.c; see
`docs/internals/compiler-module-map.md`).

### Resolution rules (rebinding disables the lowering)

The head symbol is resolved without compiler side effects and accepted only
when no lexical scope binds it and its global binding is a plain,
non-deprecated `def` (not a macro, `var`, `:redef` ref or missing binding).
Then the value must be:

- `=` / `not=`: the EQ/NEQ-tagged core functions (tags are set only by C);
- `not`: the core `not` cfunction pointer (`bender_not`);
- `nil?`: the very function bound to `nil?` in this VM's core environment,
  untraced, whose definition still has exactly the `ldn; eq; ret` shape.

Splice operands and bracket tuples are never lowered.

Two debugging hooks are judged at compile time only:

- A `trace` placed on `nil?` after a function was compiled does not see
  that function's lowered sites (a traced `nil?` at compile time keeps the
  call).
- A breakpoint set inside `nil?` (`debug/break`, which marks the opcode
  word) does not block the lowering: the shape check masks opcodes with
  `0x7F`, so a breakpoint on the core `nil?` is not hit from lowered sites.
  It is still hit from value-position calls and from code compiled with the
  kill switch.
`test/suite-codegen-inc1.ben` covers local, global, `var`, macro and `:redef`
rebindings, a same-shape copy of `nil?`, and a traced `nil?`.

### Copy coalescing rules

A symbol `def`/`var` names its rhs slot in place only when that slot is an
allocated, unnamed local temp. It must not be a constant, named, mutable,
ref, spliced or returned slot, a capture, a slot reached through a hint, a
reserved temp register (240-255), or a slot an intrinsic already freed.
Destructuring patterns and top-level `var`s keep the copy. The `def`/`var`
form then evaluates to the named slot, so `do` never frees it. A
coalesced binding's symbol-map entry is born at the instruction after its
producer, so a debugger stopped inside the rhs call does not list the
binding with a stale value (on the copy path it is born at the `movn`, as
before).

One cost: a `def`/`var` used as the value of a nested `do` returns the
named slot, which stays allocated until its scope ends, whereas the copy
path returned a temp the caller could free. This can raise slot pressure
slightly; it never changes values.

## Quantum poll points (decision recorded)

The VM polls the quantum on every `JOP_CALL`/`TAILCALL`/`RESUME` and every
backward jump (`vm_poll_condition` in `src/core/vm.c`). Items (a) and (c)
remove no poll point: `ldn`, `eq`, `neq` and `movn` never poll.

Item (b) removes the `JOP_CALL` of each lowered `(nil? x)` / `(not x)`, so
that call is no longer a poll point. Without a new opcode there is no
poll-only instruction to keep it. The project owner accepted this:

- **Liveness is preserved.** Every loop still polls at its back-edge and at
  its remaining calls, so no unbounded region loses its poll. The suite
  checks that a loop whose body contains only lowered predicates is still
  preempted under quanta.
- **Precedent.** The macro-generated `jmpni`/`jmpnn` lowering that already
  existed (`each`'s `(,not= nil ,k)`) has exactly this property, and the
  native core-predicate fast path already computes these without a frame.
- Quantum preemption points are not a per-PC guarantee of the language.
  Native descriptors are generated from the new bytecode, so native and VM
  code stay consistent with each other.

A rebinding of `nil?` or `not` keeps the call and therefore its poll.

## Kill switch

`BENDER_CODEGEN_LEGACY=1` in the environment (any value except empty or
`0`), or a truthy `:legacy-codegen` key in the compile environment (also
settable as a dynamic binding), restores the pre-increment code generator
byte-for-byte. This includes poll points. It affects compilation only: a
runtime built with it set at build time also has a legacy boot image.

### Known limitation: stale debugger locals under the legacy codegen

AI-authored note. The legacy codegen (generation 0) copies every `def`
result into its named slot. The dead-store pass then often drops that
copy, because value numbering redirected the binding's uses to the
source. Neither pass touches the symbol map, so the binding's entry still
names the slot the copy would have written. In this example `debug/stack`
lists `y` and `z` with `true`, the `and` temporaries left in those slots,
from the instruction after each binding is born until the function
returns:

```janet
(fn [a b]
  (def x (+ a 1))
  (when (and (> x 1) (< b 5))
    (def y (* x b))
    (def z (+ y 1))
    z))
```

Generations 1 and 2 coalesce such copies (item c above), so this shape
shows correct values there. The pass can still drop other stores to named
slots without updating the symbol map in those generations. The
increment 3 branch's generation 3 maintains the symbol map whenever it
removes a store (`docs/internals/bytecode-inc3-coalesce.md` on that
branch).

This is deliberately left unfixed for generation 0. The kill switch
promises the pre-increment bytecode byte for byte, and that includes
symbol maps: the canonical corpus dump compares them. So the legacy
codegen is for reproducing old bytecode, not for debugging.
`test/suite-codegen-inc3.ben` (increment 3) exempts generation 0 from its
locals check for this reason.

## Codegen generation and PGO

Compiler-produced FuncDefs carry a two-bit codegen generation in flag bits
29-30 (`BENDER_FUNCDEF_FLAG_CODEGEN_MASK`): 1 for this codegen, 0 for the
legacy codegen. Profile rows are keyed by `[source line name]`, but their
`:edges`, `:receivers` and `:calledges` are per-PC. So:

- the VM dumps `:codegen N` per row for generation ≥ 1 (generation-0 rows
  are unchanged) and never reuses a profile entry across generations;
- `tools/profile-merge.ben --accumulate` never merges rows of different
  generations;
- `tools/callgraph-profile.ben` tags rows whose generation differs from
  the registered FuncDef's `:stale-codegen` and prints how many there are.
  Every per-PC fold (`callgraph-executors` `fold-calledges` and
  `fold-receivers`, `native-inline` `fold-calledges`) skips tagged rows.
  Per-function evidence (signatures, types, ranges, `:vals`) is kept. The
  rows are skipped rather than nil-ed: a nil per-PC vector opens the whole
  definition, which would discard the fresh rows of a mixed bucket.

A pre-increment cached profile is therefore treated as generation 0. Its
per-PC data is ignored by a generation-1 build and trusted by a kill-switched
build, whose bytecode it does describe (`test/suite-codegen-pgo-stale.ben`).

`asm` does not read `:flags`, so `(asm (disasm f))` produces a
generation-0 definition: profiles collected from such a function are
generation 0, like any hand-assembled code.

Native pure-leaf certificates (`tools/native-pure-leaf.ben`, the C check
emitted by `tools/callgraph-wrappers.ben`) mask the generation field: it has
no semantics, and the exact bytecode words still pin the shape.

## Analysis tools

- `tools/callgraph-walk.ben` resolves a call through a captured binding by
  environment index and slot. It used to match the slot only, which could
  take the name of another environment's binding with the same slot
  number; coalescing made such collisions more frequent (on ttfx it
  resolved a closure's call to `floor-div` and cost that kernel).
- `tools/callgraph-tier-a-flow.ben` counts `jmpnn`/`jmpni` in the
  counted-loop upper-guard elision. Tier-A kernels currently refuse
  `jmpnn`/`jmpni` outright (`native-skip ... unhandled op jmpni`), so a
  hinted kernel whose body uses `(nil? x)`, `(= nil x)` or `(not= nil x)` as
  a condition is refused under the new codegen where the legacy codegen's
  `ldn; eq; jmpno` was accepted. ttfx loses no kernel to this; teaching
  Tier-A the two branches is a follow-up.
