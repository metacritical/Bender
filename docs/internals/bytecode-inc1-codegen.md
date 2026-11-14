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

Implementation: `benderc_branch_cond` and `benderc_bind_pair` in
`src/core/specials.c`.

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
`test/suite-codegen-inc1.ben` covers local, global, `var`, macro and `:redef`
rebindings, a same-shape copy of `nil?`, and a traced `nil?`.

### Copy coalescing rules

A symbol `def`/`var` names its rhs slot in place only when that slot is an
allocated, unnamed local temp. It must not be a constant, named, mutable,
ref, spliced or returned slot, a capture, a slot reached through a hint, a
reserved temp register (240-255), or a slot an intrinsic already freed.
Destructuring patterns and top-level `var`s keep the copy. The `def`/`var`
form then evaluates to the named slot, so `do` never frees it. Symbol-map
entries are born at the producing instruction, as they were born at the
`movn` before.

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

## Codegen generation and PGO

Compiler-produced FuncDefs carry a two-bit codegen generation in flag bits
29-30 (`BENDER_FUNCDEF_FLAG_CODEGEN_MASK`): 1 for this codegen, 0 for the
legacy codegen. Profile rows are keyed by `[source line name]`, but their
`:edges`, `:receivers` and `:calledges` are per-PC. So:

- the VM dumps `:codegen N` per row for generation ≥ 1 (generation-0 rows
  are unchanged) and never reuses a profile entry across generations;
- `tools/profile-merge.ben --accumulate` never merges rows of different
  generations;
- `tools/callgraph-profile.ben` ignores the per-PC evidence of rows whose
  generation differs from the registered FuncDef's and prints how many it
  ignored. Per-function evidence (signatures, types, ranges) is kept.

A pre-increment cached profile is therefore treated as generation 0. Its
per-PC data is ignored by a generation-1 build and trusted by a kill-switched
build, whose bytecode it does describe (`test/suite-codegen-pgo-stale.ben`).

Native pure-leaf certificates (`tools/native-pure-leaf.ben`, the C check
emitted by `tools/callgraph-wrappers.ben`) mask the generation field: it has
no semantics, and the exact bytecode words still pin the shape.
