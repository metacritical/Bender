# Subset compiler harness

This is the first rung of the self-hosting ladder: a Bender program that
turns Bender forms into the assembler's tuple format, which `(asm ...)`
then turns into a callable function.

```
form ──► cg ──► @[(ldt 0) (jmpno 0 :L0) …] ──► (asm …) ──► function
         ▲
         └── all Bender
```

Nothing below `asm` is new. The existing C assembler and VM do the rest.

## Run it

```sh
BENDER_NO_PROFILE=1 ./build/bender experiments/selfhost/run-tests.ben
```

Expected tail:

```
19/19 cases agree
```

## What the subset covers

- literals: `nil`, `true`, `false`, integers, doubles, strings
- `if` (Bender truthiness: only `nil`/`false` are falsey)
- `do`
- `let` with sequential bindings
- binary `+`, `-`, `*`

It does **not** yet cover calls, `defn`/`fn`, closures, varargs,
destructuring, `try`, or non-binary arithmetic. Those are the next rungs.

## The gate

Every case is compiled twice:

1. by `compiler.ben`, which emits asm tuples;
2. by the C compiler via `(compile form)`.

Both functions are executed and the results compared. A change is only
good if it keeps the two in agreement.

`(compile …)` is the oracle for behavior. `(disasm …)` is the oracle for
structure, once the subset is large enough that behavioral agreement
alone is too weak.

## Extending it

Add a case to `cases` in `run-tests.ben`, then implement the missing
head in `cg`:

- a new literal type → `cg-literal`
- a new special form → a `cg-*` helper that calls `cg` on subforms
- a new operator → `cg-arith` (or a similar emitter)

Use `jmpno` for the else branch: `jmpif` jumps when its operand is
truthy. The evaluator treats `0` as true. Bender resolves globals at
compile time, so forward-declare mutually recursive emitters before
referencing them. See [the bootstrap guide](../../bootstrap/README.md)
for the pinned seed and build identity.

Keep `cg` returning a slot number. Every emitter appends to
`(st :code)` and allocates slots with `slot!`; labels come from
`label!` and are pushed into the instruction stream as keywords.

## Known limits

- Slots are assumed `< 256`, so `movn` is always legal. A later rung
  needs `movf`/far-slot handling.
- No constant deduplication yet: each literal gets its own entry.
- No source maps: the assembler produces none for these forms.
- No tail calls, no closures, no calls at all.
