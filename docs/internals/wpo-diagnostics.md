# Reading a WPO diagnostic

AI-authored WPO tooling. From a host build (`make -j4 all`):

```sh
./build/bender tools/wpo/driver.ben bench/benchmarksgame/nbody-tvec.ben bench/benchmarksgame/fasta.ben
```

Use trusted, self-contained Bender files. The driver compiles the forms as one
`do` in a fresh environment at optimization level 1. It never calls the resulting
thunk. Compile-time macros can execute. This is a diagnostic entry point, separate
from the AOT loader's handling of imports and same-file macros. It neither writes
a profile nor changes the interpreter, JIT or native emission.

## Missed optimization notes

The AI-authored Stage 1 application build report is opt-in:

```sh
BENDER_WPO_NOTES=1 ./build/bender build app.ben --wpo
```

The native AOT callgraph prints notes to stderr after native selection and
emission. It analyzes the registered definitions from that build, including
statically analyzed imports, without recompiling the input. To run the same
analysis without building an application:

```sh
BENDER_WPO_NOTES=1 ./build/bender tools/callgraph.ben app.ben
```

Each `wpo-note` names the source, function, and definition ID within this
callgraph run. `pc` is the zero-based word offset in that definition's
original VM bytecode. `line` and `column`, when present, come from its
compiler source map; expanded code or a control-flow join can share a
location with other instructions. Definition IDs and PCs are local to this
build. The first 200 notes and refusals are shown, followed by an omitted
count if the report exceeds that limit.

* `kind=numeric-operands`: For `(defn increase [x] (+ x 5))`, the note shows
  `op=addim` and `slot 0=any (unguarded argument 1), immediate 5=number`.
  The original instruction retains numeric checks and can use generic operator
  dispatch for non-numbers. Ordered comparisons instead retain generic value
  comparison. Register operands and the result use boxed VM slots. Follow an
  unknown operand to the reported argument, join, or producer PC. If it is
  supposed to be numeric, look for the caller or branch supplying generic
  values. If the argument is numeric by convention, the note may still
  appear; a guarded executor can establish that type at runtime.
* `kind=mixed-scalar-join`: If an `if` supplies `9` on one branch and `false`
  on another, the result slot joins `boolean|number`. The note lists the
  incoming predecessor PCs and their facts. The original VM carries a boxed
  value; if the caller can handle the cases separately, keep the numeric and
  Boolean paths separate until a generic result is needed.

`proof=unguarded-slot-ssa` means the analysis checks the original words and
their symbolic instructions and follows reaching slot definitions over
structurally reachable control flow. `any` means this pass has no narrower
proof. It does not assume parameter types from declarations, caller
observations, or profiles. A numeric alias such as `addd` still checks its
operands in the VM. These notes describe original bytecode behavior: a native
executor may still specialize a guarded path, and a boxed VM value does not
imply a heap allocation. A known Number does not prove finite values, range,
or native eligibility. If a frame is unsupported, for example because a
nested function captures its slots, `wpo-note-unavailable` gives the reason
without claiming a missed site. The report covers arithmetic, ordering, and
number/Boolean joins; missing notes do not establish that code was optimized.

## Standalone function summaries

`path=root/0` identifies the first surviving child definition of the thunk.
Child indices refer to the compiled tree; a source edit can change their meaning.
`words` counts bytecode words, `reachable` counts reachable original PCs,
`edges` counts outgoing CFG edges from those PCs, and `slots` is the frame size.
`values` and `phis` count SSA values and joins. `reads` counts explicit slot uses
at reachable instructions. These counts describe static code, not execution
frequency or speed. No value identity proves object contents are unchanged.

`refused=captured-frame` means a closure can access the parent's slots. The
parent receives no SSA result. Its children are analyzed independently.
Resource budget refusals are also reported; malformed bytecode raises an error.

## Interprocedural effects

`calls` counts reachable explicit call sites. `unresolved` counts those whose
callee cannot be assigned a single lexical function path. `effects` includes
local effects and those of transitively reachable callees. An `unknown` entry
means arbitrary behavior remains possible, even when the report also lists
specific effects. A function can have zero unresolved calls and still inherit
`unknown` from a callee or a hidden callback. A refused frame reports `unknown`.

For example, in `(defn invoke [f] (f 1)) (invoke print)` the thunk can identify
`invoke` from its closure instruction. Inside `invoke` the callee comes from
a parameter. Both functions therefore have unknown effects. The report does
not infer a target by matching a symbol's spelling.

Each callback passed to `report/walk-unit` receives `:local`, `:calls` and
`:effects`. A call links an original `:pc` to a lexical `:target` path or nil.
Reports are delivered in tree order after propagation. The driver limits a
unit to 262,144 combined bytecode words and function records. Exceeding this
limit aborts the unit before any function reports are published.

`report/walk-unit` accepts disassembly and a unit identity from the caller, so tools
that already compiled a program can avoid repeating expansion. The standalone
driver supplies no dependency manifest. Its site keys must not authorize
cross-build reuse. Persistent profile matching must also validate dependencies,
compiler options, bytecode and profile compatibility before accepting evidence.

## Captured storage

`captures/index-unit` requires a complete disassembled tree whose root has
no external environments. It checks both bytecode views, then follows each
`ldu` through forwarded environments to a lexical owner path and slot.
The `:mutable` field records a `setu` anywhere in the tree targeting that
storage, including siblings and unreachable code. An absent `setu` does not
exclude a write by the owner. Two closures with identical owner paths can
still refer to distinct live frames.

## Constructor and binding evidence

`vector-sites` counts local accesses that trace back to a known typed-vector
constructor. A matching C-function constant and agreeing SSA inputs can suggest
a kind. Parameters, conflicting joins and opaque return values have no local
kind. These candidates cannot remove checks for index range, aliasing, storage
lifetime or store conversion.

`parameter-sites` counts separate candidates inferred from known calls to
fixed-arity functions with up to 32 parameters. A straight-line root can
connect a factory return to a closure reading an earlier root binding.
Indirect writes, conflicting known calls and unsupported units suppress
inference. External callers may still pass different values. These counts
never change effect summaries or authorize unguarded accesses.

`unit-bindings` reports the number of `:bind` declarations from the original
compile. Set `:wpo-bindings` to an array in the compile environment to collect
declarations, resolved reads and writes on success. Each record's `:id` indexes
the declaration in that array. `:function-path` and `:emission-pc` precede
optimization and may drift when code is eliminated or moved.
`capture-reads` counts original `ldu` sites, including unreachable ones.
`name-slot-agreements` counts those with a matching owner path, debug upvalue
name and slot in a single early declaration. Repeated keys and contradictory mutability
are excluded. This cross-check cannot establish binding identity across
different scopes. Missing or ambiguous early evidence leaves the independent
capture analysis intact and never changes generated code.

## Aggregate escapes

`:allocations` maps original tuple and array construction PCs to `:local`,
`:escapes` or `:unknown`. The driver reports each count separately. An
identity observation counts as escape even without retention. A local result
still requires independent checks for hashing, GC, polls and frame recovery
before removing an allocation.

## Checks

Run `make test` for ordinary suites. On a native-executor host with a C compiler,
`make test-wpo-notes` checks the opt-in report on a Stage 1 application build
with an import, including identical native artifacts with and without notes.
`make test-wpo-parity` compares the two Phase 0 programs across VM, native and
forced fallback. `make test-install-aot` exercises the installed tools in a
temporary prefix, checks the installed notes, and compares an installed
standalone report with the checkout driver.
`python3 test/meson-aot-manifest.py` checks Make and Meson tool lists.
