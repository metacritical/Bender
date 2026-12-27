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
`make test-wpo-parity` compares the two Phase 0 programs across VM, native and
forced fallback. `make test-install-aot` exercises the installed tools in a
temporary prefix and compares an installed report with the checkout driver.
`python3 test/meson-aot-manifest.py` checks Make and Meson tool lists.
