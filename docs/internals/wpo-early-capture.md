# Early semantic SSA capture

AI-authored Phase 11 shadow compiler work under user direction.

Give `compile` an environment with its own `:wpo-ssa` array to append a
batch of records. Inherited and non-array settings are ignored. The compiler
captures the sink at entry; changing the environment during expansion cannot
redirect that invocation. Failed compilation appends nothing. The executable
thunk still comes from the ordinary bytecode compiler.

```bender
(def env (make-env))
(def graphs @[])
(put env :wpo-ssa graphs)
(def thunk (compile '(fn [x] (if (< x 0) (- 0 x) (+ x 1))) env "sample.ben"))
```

Each supported function gets one struct with `:path`, `:blocks`, and
`:values`. An unsupported function gets `:path` and `:refusal` instead. Paths
are tuples of child indices into the finalized function tree; `[]` is the
returned thunk. The compiler matches captured function identities against that
tree, so removed children contribute no records even if surviving children
have been renumbered. Functions from discarded compile-time branches do not
contribute records. A supplied source name is copied to `:source` on each
record. The sequences in a record are immutable tuples.

- A block has `:id` and `:succ`. Block IDs index `:blocks`. Block 0 is the
  entry. A `:branch` lists the truthy successor first; `:jump` has one
  successor and `:return` has none.
- A value has `:id`, `:block`, `:op`, `:type`, `:args`, `:pc`, `:line`, and
  `:column`. Value IDs index `:values`. `:args` contains the operand value
  IDs. Each block's values are ordered by evaluation. A `:phi` includes
  `:preds`, whose predecessor IDs correspond positionally to its operands.
  Terminators have type `:bottom` and are not operands of other values.
- `:pc` is the function-relative emission cursor at capture, which may
  denote a position between instructions or the end of the buffer. The
  bytecode optimizer can change instruction positions and remove operations.
  A semantic tail-position `if`, for example, joins before a single semantic
  `:return` even when bytecode returns directly in each arm. A PC in this
  report is not an instruction identity or a recovery address.
- `:line` and `:column` are the compiler's nearest available form mapping
  (either can be `-1` if unknown); they are not token spans. This can be a
  mapping on the macro expansion or inherited from its invocation.
- A `:param` has its argument `:index`. Immutable lexical `:param`, `:bind`,
  `:read`, and `:capture` sites carry the symbol `:name` and a compile-local
  `:binding` identifier. The identifier distinguishes shadowed bindings and
  aliases even if they share bytecode storage. A capture also records the
  declaration's `:owner-path`. The owner may itself have refused capture.
- A `:const` may have a resolved symbol `:name`. `:literal` gives the
  constant value (omitted for nil); it can be a runtime function object.
  `:closure` has a `:child-path` in the final function tree. It describes
  closure creation; the child graph describes its captured reads.

The initial subset covers fixed plain positional parameters, immutable
lexical bindings and captures, scalar/function/quoted-tuple constants,
closure literals, `do`/`upscope`, and `if`. It records binary `+`, `-`, `*`,
`/`, `<`, and `=` selected by the ordinary compiler's resolved intrinsic
path. Generic arithmetic stays `:any` unless both operands have type
`:number`. Known constant conditions select only the compiled live arm.
Unfolded value-context branches include a join; direct nil-test conditions
normalize to an equality and a truthiness branch.

Examples of refusals include mutation, global stores, general calls, dynamic
bindings, loops, destructuring, argument packing, and `if`/`do` rewritten
directly into compound jump sequences in a condition. A compiled closure
whose recorded child is pruned refuses the enclosing graph. The bounds are
1,024 values per function, 32,768 values per compile, and 1,024 tracked
functions per compile. Exceeding the function bound yields one thunk-level
`:function-budget` refusal. Nothing in the report grants permission to
eliminate checks or change execution.

Run the AI-authored regression with `make all` and
`./build/bender test/suite-wpo-early-capture.ben`; `make test` also discovers
it.

## Checking a capture against bytecode

From the repository root after `make all`, run:

```sh
./build/bender -e '
  (import ./tools/wpo/early-shadow :as shadow)
  (def env (make-env))
  (def sink @[])
  (put env :wpo-ssa sink)
  (def thunk (compile (parse "(fn [x y] (- x y))") env "sample.ben"))
  (each row (shadow/inspect thunk sink)
    (print (string/format "%j" row)))'
```

The wrapper creates a closure and is `:unmapped`. Its child at path `[0]`
matches subtraction at PC 0 and return at PC 1 on the ordinary compiler.
The comparator follows immutable reads to their parameter definitions,
checks both operands in order against bytecode SSA, and checks the returned
slot version. A return anchor at the end of the buffer can match only a
reachable final `ret` with the expected operand. The semantic graph retains
its original anchor.

`:unsupported` means the compiler declined capture. `:invalid` means the
independent verifier rejected the graph. `:unmapped` means a structurally
valid graph has no confirmed correspondence under the current comparator;
for example, two bytecode returns can implement one semantic join. `:matched`
reports checked sites only. No report changes execution. Inspecting a thunk
does not run it or expand macros again.
