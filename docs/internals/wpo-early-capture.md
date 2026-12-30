# Early semantic SSA capture

AI-authored Phase 11 and Phase 12A shadow compiler work under user direction.

## Can another frontend target this IR?

The graph is a candidate for the Phase 18 builder API. Phase 17 first
specifies the executable bytecode that current admission and fallback rely
on. The graph format below is internal and unversioned. A frontend can use
`tools/wpo/early-verify.ben` to check graph structure today. Passing that
check does not establish language semantics or authorize native execution.

For example, represent two parameters and a subtraction as two `:param`
definitions, `:sub` with those IDs in operand order, and a `:return` using
the result. Unknown operands start at `:any`. Bender's subtraction may
dispatch a method, throw or suspend. A frontend whose subtraction has
different rules must specify the conversions and dispatch it needs.
A numeric representation alone cannot establish equivalence.

Before exposing a stable target, define a versioned operation and type
contract, binding and import identities, exceptional and suspension edges,
source locations and recovery state. Provide a builder and conformance
tests comparing each frontend's reference execution with lowered code.
The existing native leaf path still checks a Bender graph against its own
compilation's bytecode and can resume only at entry. See the deferred
[frontend roadmap](wpo-future-expansions.md).

## Capturing a graph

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
- A `:call` has type `:any`. Its first operand is the callee value ID; the
  remaining IDs are the positional arguments in evaluation order. A call
  with no arguments still has the callee operand. A tail-position call
  produces a value for the semantic result, even if the ordinary compiler
  emits a tailcall with no separate bytecode return.

The initial subset covers fixed plain positional parameters, immutable
lexical bindings and captures, scalar/function/quoted-tuple constants,
closure literals, `do`/`upscope`, and `if`. It records binary `+`, `-`, `*`,
`/`, `<`, and `=` selected by the ordinary compiler's resolved intrinsic
path. Generic arithmetic stays `:any` unless both operands have type
`:number`. Known constant conditions select only the compiled live arm.
Unfolded value-context branches include a join; direct nil-test conditions
normalize to an equality and a truthiness branch. Ordinary positional calls
can use dynamic values or lexical closures. For example,
`(do (def f (fn [x] (+ x x))) (f 3))` captures a `:call` with a lexical
`:read` of `f` and a numeric `:const` of `3` in the root graph. The read
points through a `:bind` to a `:closure` for child `[0]`.

### Unary arithmetic and indexed operations

The capture code and tests in this section were AI-authored by OpenAI
GPT-6.3 Astra. A unary arithmetic call records the two operands that the
VM uses, including the implicit constant:

| Source | SSA operation | Method on a nonnumeric `x` |
|---|---|---|
| `(+ x)` | `0 + x` | `:r+` |
| `(- x)` | `x * -1` | `:*` |
| `(* x)` | `1 * x` | `:r*` |
| `(/ x)` | `1 / x` | `:r/` |

Operand order determines which method runs. It also matters for signed
zero: negating `+0.0` produces `-0.0`. A `:mul` row marked `:unary-minus`
must have a literal right operand of `-1`. Direct boxed lowering emits
`mulim`; guarded admission matches the original instruction and operands.
The standalone boxed replacement gate still falls back on immediates.
A generic multiply would change the error reported when the receiver
lacks a multiplication method.

Two-argument `get` and `in` and three-argument `put` can appear as
opaque calls when the resolved definitions match the boot instructions.
The graph retains a discarded store and the original order of all its
operands. The solver assumes unknown aliases and possible exceptions,
suspension and other effects. A proven immutable pair with a literal
field index still uses `:pair-get`. The optional default argument of
`get` or `in` remains outside this capture path.

### Length observations

The AI-authored capture path records a specialized `LEN` as a `:call`
with the resolved callee and receiver. Its PC is the emission cursor.
Ordinary bytecode retains `LEN` even when nobody reads the result: an
abstract receiver may invoke a callback or raise an error.

The solver checks the boot environment, both image dictionaries and the
unary `LEN; RET` definition before recognizing the intrinsic. Compiler
modules and the boot runtime are trusted inputs. Missing or denied
disassembly disables the proof. The verifier counts indexed operands
using VM keys, so a local `length` binding cannot hide the last phi arm.
The solver's fallback uses at most 31 key probes for an indexed count.

On normal return, immutable text and known tuple shapes can give exact
counts. Mutable containers give a nonnegative range. Unknown receivers
retain generic dispatch. Escape analysis checks every incoming origin
before treating a direct length observation as local. For a single local
pair origin, lifetime analysis records the receiver ID in `:pair-lengths`
under `[path call-id]`. When several local pairs reach that site, the
pass records `:pair-length-joins` only if the independently verified
origins match the complete alias set. A joined observation retains
the phi and mixed-alias restrictions on scalar replacement. The original
allocation and throw effects remain. This analysis alone removes no
constructor or call.

The AI-authored Stage 1 passes use these observations in different ways:

* **Final bytecode.** Slot SSA and escape analysis share the incoming
  argument counts in `tools/wpo/stack-heights.ben`. A constructor with
  differing incoming counts or a spliced argument list has unknown
  arity. A subsequent stack consumer resets the count. Only immutable
  tuples preserve their constructor arity. `BENDER_WPO_NOTES=1` reports
  `kind=length-receiver` at a `len` whose receiver might dispatch. For
  example, `count-flips` in Fannkuch receives `q` as an unguarded
  parameter at PC 0, even though the source has an array hint.
* **Shadow folding.** For `(+ (length (if flag "é" "ab")) 5)`, a
  graph-local proof of both byte counts allows the addition to become
  `7`. The call, evaluation of the receiver, aliases and recovery anchors
  survive. Every incoming syntactic edge must agree, including an arm
  that inference considers dead. Cycles and caller-only facts supply no
  width here. The rewrite leaves executable bytecode unchanged.
* **Escape.** A direct call to the boot `length` function on local pairs,
  immutable text or tuple literals cannot invoke an abstract method.
  Escape analysis checks every incoming origin, including arms marked
  unreachable by type inference. It keeps the call's throw effect and
  any effects of building or hashing the receiver. Aliases that pass
  through an unresolved call, a parameter or a cycle remain opaque.
* **Storage.** The unguarded whole-batch solver proves a numeric result
  independently for an exact boot `length` call on local pairs or
  immutable text and tuple literals. A pair and a three-byte string
  can establish a numeric result without establishing a common count.
  The storage basis distinguishes `:pair-lengths` from `:immutable-lengths`
  when any origin is a literal. The call still returns a box.
  A cut can put an unbox after normal completion,
  or keep the result boxed until a later use. The solver checks the
  original graph and all receiver origins again before reusing the plan.
  Open interfaces and opaque frames retain their existing protections.
  This plan does not admit a call into a native machine region.
* **Profile costs.** The bridge checks the build ID, graph, storage
  basis and intrinsic identity. A cloned function with identical
  bytecode cannot stand in for the boot function. In the synthetic
  regression, ten attempts and three normal returns give a result
  conversion weight of three. Missing returns retain the default
  weight unless control flow establishes the count. Observations
  cannot establish that a result is numeric.

For division of small integer ranges, the solver removes each signed
remainder before dividing to get an integral endpoint. It then rounds
outward using the remainder's sign. This avoids raising `FE_INEXACT`
for a quotient such as `1 / 3` in the host compiler. A proven signed
zero denominator and nonzero small integer numerator determine the
sign of infinity without host division. The original program still
performs its own division. Run `make NATIVE_EXECUTORS=1 test-wpo-early-native`
after a clean native build to check floating-point status and all four
rounding modes on a host with C99 floating-point environment support.

Run `make NATIVE_EXECUTORS=1 test-native-length` on a POSIX host with
Python 3 and a C compiler for the counting callback differential. The
ordinary suite includes the bytecode, facts, escape and lifetime cases.

### Refusals

Examples of refusals include writes through mutable captures, global
stores, dynamic bindings, destructuring, `break` and assignments inside
a loop test. A supported `while` records the preheader, header, body,
latch and exit; header phis merge the initial and backedge versions of
locals that change in the loop. Calls with splices, known multi-arity or
argument-packing targets, and special call lowerings outside the supported
intrinsic subset are refused. A call through an unknown value records only
the operand list and does not assert anything about the runtime target.
A compiled closure whose recorded child is pruned refuses the enclosing
graph. The bounds are 1,024 values per function, 32,768 values and
1,024 tracked functions per compile, and 64 positional arguments per call.
Exceeding the function bound yields one thunk-level `:function-budget`
refusal. Exceeding the call argument bound yields `:call-operand-budget` for
that function; the VM call still executes. Nothing in the report grants
permission to eliminate checks or change execution.

Run the AI-authored regressions with `make all` and:

```sh
./build/bender test/suite-wpo-early-capture.ben
BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/bender test/suite-wpo-early-calls.ben
./build/bender --no-jit test/suite-wpo-unary-capture.ben
./build/bender --no-jit test/suite-wpo-indexed-capture.ben
./build/bender --no-jit test/suite-indexed-operands.ben
```

`make test` discovers these suites. The first two include compilation at a GC
interval of 1 with an assertion that its macro expanded only once.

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
