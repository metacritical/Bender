# Static analysis S1+S2: whole-program control-flow and type/shape inference

AI-authored design under user direction (priorities and order from
`todos.md` §2 and `docs/internals/static-analysis-handoff.md`).
Revision 3: rev-1 review (10 blockers) addressed in rev 2;
rev-2 re-review conditions C1–C6 and minors applied here; pending
reviewer confirmation. No
implementation is claimed by this document. S1 = control-flow
analysis (0-CFA, then selective k-CFA); S2 = interprocedural
type/shape inference. §7 sketches how S3 consumes them.

## 1. Goals and per-consumer contracts

Goal: idiomatic, unhinted Bender code compiles to native code as good
as hinted code, by proving whole-program facts at AOT emission:

- **S1** answers, for every call site, *which definitions can run
  here* — a finite target set (possibly TOP).
- **S2** answers, for every slot/parameter/return/container element,
  *which Bender value types (and shapes) can occur* — finite type
  sets with nil-unions, element types, closed table key sets, and
  record identities.

S1/S2 facts are **may-facts and candidates** (§3). Every consumer
retains its current runtime guards; S1/S2 widen what consumers may
*select*, never what they may *assume* without a guard or proof:

| Consumer | Facts used | Retained runtime guards | Fallback / refusal |
|---|---|---|---|
| Inliner, native known-call | S1 singleton targets | live callee identity + arity (`native-known-call`), `bender_native_inline_ok` epoch/descriptor/poll gates | VM call at original PC; PGO/shape selection unchanged |
| Loop executors (`vm-call-targets`) | S1 certain-Bender-call predicate (§4.9) | existing call-entry guards, FFI-alias exclusions | VM boundary |
| Tier-A kernels | S2 param/return ABI types | wrapper guards **unchanged until T2-fix precondition (§8)** | boxed original where fallback/deopt retained; else refuse installation |
| Typed arrays / loop strips | S2 tvec element kinds (`:f64`/`:f32`) | strip-entry receiver+kind recheck | boxed path |
| Records step 9 | S2 record-identity assignments | runtime tag/id guard + deopt (records-design §10) | generic field read |
| B1 native ABI, B6 unboxing | S2 guarded numeric/object reps | entry/return guards (§5.5) | boxed original |
| S3 polyvariant copies | S1 contexts × S2 arg signatures | per-copy entry guards (§7) | generic copy always emitted |
| P4 speculation | candidates + guard obligations | live epoch/guard contract | VM deopt (Goose #9 mechanism) |

Binding owner decisions: redefinition correctness (`def` identity
check at attach; `var`/`:redef` per-call guard); native functions
stay ordinary functions; VM-bit-exact; no benchmark-specific code;
automatic default-on with at most a kill switch; no second deopt
mechanism (Goose #9 owns it; P4 reuses it).

## 2. Relationship to T2: landed, remaining, dispositions

T2 (`aot-typed-inference-design.md`, CLEAR-WITH-CONDITIONS) proposed
fact-kind separation, a powerset fixpoint, a type-facts sidecar,
unified hint→guard planning, typed opcodes, and wrapper panic fixes.
Status at `c989f5561` (verified):

- `tools/infer.ben` (888 lines) still caps at 8 rounds
  (`infer.ben:876`) and conflates unseen with any in `type-join`
  (`infer.ben:47-72`); `narrow` distinguishes `:any` from
  `:unknown` (`infer.ben:112-123`). `pfixed`/`rfixed` freeze hinted
  params/returns; `pconflict` stickiness (`infer.ben:336-364,456-471`)
  is today's candidate-conflict handling. Closed table shapes
  (`tshapes`/`taccs`/`topened`) and PGO-unanimous seeds exist.
- Tier-A abort→deopt landed (`b33ec116f`) **conditionally**: only
  where a rooted boxed original is retained (native-lib dependency
  rounds refuse otherwise); linkage still excludes deopt kernels.
  Wrapper/dispatch/linkage mismatch `bender_panicf` sites remain
  (`callgraph-wrappers.ben:113,117,194,217` — firing when no
  fallback/deopt action is set, `callgraph-wrappers.ben:81-84,189-201`;
  `callgraph-dispatch.ben:161,176,225,231`;
  `callgraph-linkage.ben:128`). T2-fix is **not** done.
- Only four `*_NUM` opcodes exist (`src/include/bender.h:2098-2101`);
  E2's raw typed executor remains NO-GO
  (`typed-deopt-publication-design.md:7`).

Dispositions: fact-kind separation, lattice corrections, guard
phases, and sidecar rules (§3, §5.5, §6) are **adopted from T2**.
Typed opcodes (T2b) and compiler-finalisation injection are
**deferred** to separate designs (S1/S2 need neither). T2-fix
(wrapper panic→fallback) is a **named precondition** for the Stage-3
Tier-A switch (§8), not part of S1/S2. Hinted-wrapper behaviour is
unchanged until T2-fix lands.

## 3. Fact kinds and granularity

1. **Semantic may-facts** — sound overapproximations: "the value in
   slot *s* of def *d* (at PC *p* where recorded) is one of these
   types/targets." Unknown callers, escapes, and taint seed **top**;
   bottom means unreachable-in-analysis only.
2. **Candidates** — user hints, PGO (P1/P2), heuristics. Select
   guarded specialisations; never semantic seeds; conflicts widen
   candidate choice, never may-facts. Today's `infer.ben` hint
   freezing (`pfixed`) is retained for legacy consumers until they
   switch (§8); in S2's own domain hints are candidates.
3. **Guarded facts** — candidate + runtime guard + success edge +
   invalidators + original-PC fallback (phases in §5.5). Only these
   justify unboxing/check elision.

Granularity, defined once: **summaries** are flow-insensitive per
(def, slot), per capture cell, and per allocation site. **Per-PC
facts** `(def, pc, slot)` are recorded during the §5.1 CFG transfer
within a def, consuming summaries at calls/captures/containers.
"Slot version" appears only inside guard obligations (a guarded read
binds the value present at that read). ∅ (proven no flow) and TOP
(unknown flow) are distinct everywhere.

## 4. S1: control-flow analysis

### 4.1 Today, and the authority S1 builds on

`callgraph-walk.ben` resolves each site by symbolmap-range name →
unique def (same unit, proven import origin; declared `--externs`
take precedence by name), else a ≤40-instruction backward scan to
the nearest writer (`ldc` const via `unit-function-bindings` /
value-identity `core-names`, `clo` child, `lds` self, `ldu` upvalue
name). Outputs: `call-map` (id→pc→singleton|nil), `core-call-map`,
`extern-call-map`, arity audit, edge lines. Graph fixpoint adds
reachability/callers/recursion and backward taint from
`dynamic-names` (`callgraph-walk.ben:13-15`). Duplicate-channel
registrations collapse onto one canonical id with the dup's call-map
adopted (`callgraph-registry.ben:41-65`,
`callgraph-graph.ben:46-88`).

**S1 input is the unified graph after `graph-fixpoint`** (canonical
ids, adopted edges). S1 must satisfy the invariant **walk ⊆ S1**
(Stage-1 exit check, §8), modulo *classified walk-unsound* sites:
walk's name-based resolution can be wrong for shadowed parameters,
so a sound S1 may legitimately exclude a walk singleton — such sites
are counted and listed as diagnostics, never silently dropped.
Compatibility projections maintain
`call-map`, `core-call-map`, and `extern-call-map` (§4.9).

### 4.2 Abstract objects and domains

Allocation-site abstraction (finite):

- **Closure sites**: each `clo` PC → abstract closure object carrying
  its def identity and creation site.
- **Function constants**: `ldc` fn/cfn constants by value identity
  (sources above); unresolved constants are TOP-callable objects.
- **Container sites**: each `mkarr`/`mktup`/`mktab`/record-ctor/tvec/
  buffer construction site (§5.4 shapes share these sites; for
  core-constructed containers the site is (core callee, call PC)).
- **Fiber sites**: each `fiber/new` construction site.
- **Capture cells**: keyed `(env-owning def, env index in the owner's
  environments list, slot)`. The VM shares the env-owning def's env
  object by reference among all closures capturing it
  (`vm.c` JOP_CLOSURE follows `fd->environments[i]` inherit chains;
  LDU/STU read/write the shared object). `clo` transfers follow those
  inherit chains, and a cell's contents merge over *all* closures
  capturing that env object across every intermediate creator. A
  cell's initial contents are the env-owning def's slot sets at each
  capturing `clo` PC — flow exists with no store ever executed.
- **Global cells**: thunk-env slots for top-level bindings (§4.7).

Domains (all monotone unions; ∅ ≠ TOP):

- `Cref(slot|c)` — callable abstract objects a slot/cell may hold.
- `Elem(site)` — element abstract objects (for container-flow calls).
- `Ret(d)` — callable sets leaving def *d*.
- `Targets(d, pc)` — per-site result: def ids, extern names, or TOP.

### 4.3 Transfers

Per canonical opcode (`bytecode-compat` canonicalisation; facts are
keyed in the **expanded** PC space Tier-A consumes, with a recorded
map back to original PCs for diagnostics/VM consumers — superop
expansion follows `callgraph-superops.ben`):

- `ldc` fn/cfn → singleton object; `clo` → its site object (+ cell
  initialisation from creator slot sets); `lds` → self;
  `movn/movf` → copy; `ldu` → cell set; cell store → add to cell set.
- **Call-shaped access**: `((xs i) …)`, `(:k tbl)`, `(rec :field)`
  resolve targets from `Elem(site)` / field sets, never from
  `Cref(callee slot)` alone (§5.4 site resolution).
- **Calls**: for target set T, bind argument sets into each target's
  params. Arity: audited-tight sites bind positionally; audit-nil
  sites (non-straight-line, `callgraph-walk.ben:347-393`), spread
  `pusha`, and vararg/structarg layouts bind TOP into the affected
  params; `&opt` defaults contribute the nil class. Destination :=
  union of targets' `Ret`; T=TOP ⇒ destination TOP **and** §4.5
  escape applies to every readable value passed or reachable.
- **Containers**: stores add value sets to `Elem(site)` (and S2
  element types); loads from param/capture/return containers with
  no allocation-site summary ⇒ **TOP** (the sound interim default;
  ∅ only when proven no flow).
- **Default rule**: an op with no transfer ⇒ destination TOP, and
  every cell/container/param the op could reach (receivers, args,
  captures of the executing def when callable escapes) is widened
  per §4.5. Unmodeled ≠ unchanged.

### 4.4 Core-function contracts (no unmodeled higher-order calls)

Callee contracts are data, consumed by both S1 and S2. Minimum table
(extending today's hand table `infer.ben:178-193` `pure-calls`):

| Family | Contract |
|---|---|
| Pure math/casts (`math/floor`, `int/u64`, …) | param/return types from `pure-calls`; no callback, no escape |
| Higher-order (`map/mapcat/filter/reduce/reduce2/each/eachp/sort/apply/seq/next`; `doseq` is a macro, contracted at its expansion) | **TOP in phase 1** (review condition C2): rev-1's family row was wrong literally — `reduce` is `[f init x]` with `f(acc, v)` and acc seeded by `init` (`boot.ben:1200-1216`), variadic `map` takes extra collections (`boot.ben:1328-1342`), and lazy `map`/`filter` retain `f` past the call (`boot.ben:1339,1749-1757`). Per-function rows (exact arg positions, callback param/return bindings, retention duration = until realization completes for lazy forms) are a Stage-1 deliverable validated against the `boot.ben` definitions; until a row lands, the target is TOP and the callable escapes (§4.5) |
| Lazy realization (`next`/seq/JOP_NEXT) | realized element := lazy-seq element set; realizing forces the underlying callable's `Ret` flow |
| Constructors (array/record/tvec/buffer/fiber) | return := its allocation site singleton; tvec kind by callee (`double-array`→`:f64`, `float-array`→`:f32`, else `tvec/new` kind arg); record ctor identity by structural interning key (§5.2) |
| `fiber/new`, `resume`, `cancel` | §4.6 |
| FFI census signatures (`callgraph-ffi-census.ben`) | declared return types; all pointer/container/closure args **escape** (§4.5); undeclared FFI ⇒ TOP return + escape |
| Unknown cfunction | return TOP; every argument escapes |

### 4.5 Escape domain (single definition, used everywhere)

A value **escapes** if it may flow to code outside the analysed
model: unknown/FFI cfunction argument; unmodeled core callee;
`eval`/dynamic code; a global env reachable from unanalysed or
tainted code; lanes/threads/event registration; return from an
exported/root def to an unknown caller; store into an escaped
container/cell; capture by an escaping closure; a fiber resumed by
unknown code. Consequences, uniformly: the value's slot/cell/element
sets become **TOP**, its shape (S2) **opens**, and defs it can be
called through get **TOP params**. Roots seeded TOP from the start:
thunk-env bindings reachable from outside analysed units, named
native-lib/extern retentions, and anything reachable by name from a
global env an `eval` could inspect. Operational root predicate: a
def is a root iff it is exported from its unit interface, retained
as a native-lib name, or declared extern; private/internal defs take
params only from analysed sites. If any unit is unanalysed or any
taint exists, every root's params are TOP (unknown callers). (This
is exactly the blindness
`callgraph-state.ben:168-177` warns about for DCE; §9 forbids
reachability-only emission gating.)

### 4.6 Fibers

**Phase 1: TOP (review condition C1).** The rev-2 modeled-lite rules
were wrong against the VM and are withdrawn: `fiber/new` takes
`(func &opt sigmask env)`, func must accept 0–1 args, and the first
non-nil resume value is delivered to stack slot 0 (or a 1-tuple for
vararg) — not "fiber/new arguments" to entry params
(`fiber.c:1238-1243`, `vm.c:4010-4019`). Yields anywhere on the fiber
stack (callees included) can reach a resume; error-masked signals
fall through `JOP_RESUME` with the signal payload in the destination
(boot `try` fibers use `:ie`/`:e` masks); `cancel` is executed by
the *resumer* and injects an error at the suspension point
(`vm.c:3079-3116,3132-3158`). Phase-1 rule, no exceptions: entry
parameter 0 is TOP, every `resume`/`cancel` destination is TOP, and
resume arguments bound to yield-result slots are TOP. Boot-internal
`try`/`defer`/`with-dyns` compile through fibers, so this is the
common case, not an edge. A modeled fiber transfer (per-PC
yield→resume with sigmask/cancel accounting) may replace TOP only
after a VM-audited contract table exists; until then §12 Q1 is
answered: TOP.

### 4.7 Global bindings, taint seeding (S1-based, iterative)

Binding-kind extraction: scan analysed units' top-level forms for
`def`/`defn` vs `var`/`:redef` declarations, cross-checked against
loaded env binding entries where present (`:value` vs `:ref`/`:redef`
shapes, `boot.ben` envs); kind-unproven bindings are treated as
`var` cells. Global cells live in the thunk env, are written via
`stu` from every unit def, and are mutated externally (`*redef*`,
eval env access, linkage rewrites): contents = union of all analysed
writes, **plus TOP if the env is reachable from unknown/tainted
code** (§4.5). `def` constants: singleton may-fact in-image, but
consumers still identity-check at attach (§1).

Taint recomputed over S1 edges to fixpoint with S1 (chicken-egg is
real: S1 needs taint for TOP seeding, taint needs resolved targets):
any target set containing a dynamic core identity — enumerated:
`eval`, `compile`, `dobytes`, `dostring`, `require`, `use`, `import`,
`ffi` (`callgraph-walk.ben:13-15`), resolved by *value identity*
(`callgraph-walk.ben:196-235` — a `(def my-eval eval)` flowing
through a param taints) — taints the executing def's effects:
everything it can touch escapes (§4.5). Defs whose callable identity
flows into tainted code get TOP params. Literal-only
`dynamic-require-sources` is today's seed, known incomplete for
computed paths: an unanalysed/computed unit ⇒ its reachable defs get
TOP params and its exports are TOP callables.

### 4.8 Selective k-CFA

A k-CFA run is a **fresh run over a context-indexed domain**, not a
post-hoc splitting of 0-CFA sets (flow-insensitive summaries carry no
provenance to partition — review condition C6). Before the run,
eligibility and contexts are fixed from the 0-CFA solution + profile:
eligible defs (higher-order, or profile-hot with ≥2 call contexts)
get up to 4 contexts (start heuristic, tuning-gated) — the hottest
≤3 call contexts by profile counts plus one base context; every
other call site maps to the base context. Ineligible defs run with
the single base context (their facts equal 0-CFA's). The
context-indexed domain is finite (contexts × defs × sets) and all
transfers are monotone unions over it, so the run terminates by the
same argument as §6.3. Changing eligibility means a new run, never
mid-fixpoint widening. Contexts are call-site strings over (caller
def, PC); self-tail recursions do not extend their own context
(they re-enter the same context, matching the §5.1 backedge).

### 4.9 Outputs and the executor predicate

`sa-call-targets`: per (def, expanded PC) → target set; per-def
`Ret` callable sets; diagnostics (walk-resolved vs S1-resolved,
singleton/multi/TOP counts by provenance). The executors'
"certain Bender call" predicate over sets: singleton def target,
excluding today's name-keyed native-direct (Tier-A/dispatch) and
FFI-alias names (`callgraph-executors.ben:109-120`) — retained
because including them only overcounts exits (perf-only predicate;
today's predicate also performs no arity check, and S1 keeps that).
Projections to
`call-map`/`core-call-map`/`extern-call-map` preserve today's
consumers byte-identically until they switch (§8).

## 5. S2: type and shape inference

### 5.1 CFG and canonical op space (prerequisite, not optional)

S2 transfers run over an explicit per-def CFG: preds/succs from
canonicalised bytecode (`bytecode-compat`), loop joins, and
self-tail-call backedges named (replacing `infer.ben`'s
`param-loop` forward-pass hack, `infer.ben:512-538`). Facts are
keyed in expanded PC space (superops expanded as in
`callgraph-superops.ben`) with an original-PC map for diagnostics.
SA facts are produced *in* expanded space and consumed there —
never remapped twice (expander already remaps
`call-map`/`core-call-map`/`taccs`); the expander's synthetic temp
slot is excluded from slot summaries.
Closed op inventory: every opcode in `src/include/bender.h` gets a
transfer row or the §4.3 default (destination TOP + reachable
widening). The existing `infer.ben` transfer tables are reused only
where audited op-by-op (note two known anomalies to disposition:
`bnot` excluded from `bit-ops` while its VM handler truncates
unchecked, and `next` typed `:bool` in `cmp-ops`).

### 5.2 Class domain

Semantic classes (finite powerset per slot; bottom=unreachable,
top=all):

| Bender value | S2 class |
|---|---|
| nil / bool / number / string / keyword / symbol | singletons |
| array / tuple / table / buffer | container classes + §5.4 site sets |
| function | S1 allocation-site objects (reconciled with §4.2) |
| cfunction | extern singleton by core name, or TOP-callable |
| fiber / lazy-seq abstract | fiber site / lazyseq class |
| record | `record R`, R per-module identity (module-qualified name + fields + kinds, `records-design.md:106` interning) |
| struct / pointer (FFI) | `struct`, `pointer` classes |
| int/u64 abstract | distinct class `u64` (boxed oracle is the int/u64 abstract, not double) |
| tvec | `tvec :f64` / `tvec :f32` kinds |
| abstract (other) | `abstract` (top for class purposes) |

### 5.3 Numeric product (specified, not sketched)

Per slot, beside the class set: `exact-int` flag and interval
`[lo, hi]` with endpoint widening at thresholds.

- **exact-int** := finite ∧ integer-valued ∧ |v| ≤ 2⁵³ ∧ cannot be
  −0.0. The product carries a separate `may-be-neg-zero` bit (set by
  −0.0 literals and ops that can produce −0.0; cleared only when
  proven impossible); exact-int requires the bit clear. (Int64
  kernels cannot represent −0.0 — `infer.ben:138-159,294-300` rules
  retained as transfers.) Any flow admitting fractional, non-finite,
  |v| > 2⁵³, or −0.0 values clears exact-int.
- **Interval**: endpoints from constants/loops, widened through the
  threshold list {−2⁵³, −2³¹, −1, 0, 1, 2³¹, 2⁵³} to `"-inf"`/
  `"inf"` (string encoding, cf. `callgraph-profile.ben:178-186`) on
  loop/SCC expansion. Overflow-to-Inf possibility ⇒ endpoint
  `"inf"` **and** exact-int cleared (mul/div overflow included);
  never "finite but unbounded."
- **Per-op rules** (conservative; unlisted ⇒ cleared):
  - add/sub: preserve exact-int iff both operands exact-int and the
    result interval stays within ±2⁵³ (sign-exact on integers).
  - mul: preserve iff both exact-int, result interval within ±2⁵³,
    and the `arith-result-type` zero-sign conditions hold.
  - div/divf: never exact-int (real division yields double).
  - mod/rem: preserve iff both exact-int and divisor proven nonzero;
    result interval `(-B, B)` (B = divisor interval bound), narrowed
    to `[0, B)` for mod only when divisor > 0 is proven.
  - shifts/bitwise (separate audited domains, §5.1): `band/bor/bxor`
    preserve iff operands exact-int within int32 range; `sl/sr`
    preserve iff operand exact-int and count interval ⊆ VM-defined
    domain for the op; `sru` is the uint32 domain; `bnot` (unchecked
    cast) preserves only for proven int32-range exact-int operands.
  Any operand class set containing a non-number ⇒ result classes TOP
  (generic overload dispatch), numeric product cleared.
- **Projection** to legacy tokens: singleton `{number}`+exact-int
  ∧ interval ⊆ [−2⁵³, 2⁵³] ∧ `may-be-neg-zero` clear ⇒ `:long`;
  `{number}` otherwise ⇒ `:number` (or `:double` when the
  flow proves double-only, mirroring `const-num-type`); `{u64}` ⇒
  `:u64`; multi-class ⇒ `:any`; empty ⇒ `:unknown`; hinted widths
  project only under guard (§5.5). Nil-unions project to `:any`
  today — consumers needing precision switch to S2 sets directly.

### 5.4 Shapes, allocation-keyed

Shape state lives **per allocation site**, monotone closed→open:

- Table site: closed = fixed key set with per-key class/numeric
  sets. Opened (sticky, never re-closed) by: unknown-key put, escape
  (§4.5), unknown-callee mutation (element sets also become TOP),
  merge with a different closed shape at a join (distinct closed
  shapes join to **open** for must-reads; may-reads union per-key
  sets over sites).
- Array/tuple site: fixed length only while no length-changing op
  (`push`/append/conj/core mutation) or unknown mutation reaches
  it; element class set tracked regardless. `mkbtp` scratch tuples
  are mutable reused buffers — element sets only, never fixed-shape.
- Slot → set of sites (may-alias). A constant-key read is a *closed
  fact* only if every site in the slot's set is closed with that key
  and no site is open; otherwise the read's class set is the union
  over sites, with open sites contributing TOP.
- Record sites: constructor identity gives `record R` class directly;
  field reads/writes follow the site's field sets.

### 5.5 Guard phases and retained guards (from T2 §7)

| Phase | Rule |
|---|---|
| Entry | boxed args intact/rooted; tag/range/arity checked before unbox; miss → exact generic entry once |
| Call return | store boxed return first; guard **only on actual successful completion** (suspended/yielded/errored calls never pass the guard); miss → continue generic/VM at post-call PC, never re-call |
| Capture read | single original-PC load; guard at successor; miss fails there without re-executing the load |
| Internal op | guard before effect; miss executes generic op once at same PC; post-effect placements explicitly forbidden unless phase-tagged |

Retained per consumer (not removable by S1/S2 facts): known-call
live-identity, inliner `inline_ok`, typed-array strip rechecks,
record tag/id guards. Guard elision needs its own dominating-guard
proof (later consumer work, not S1/S2).

### 5.6 Captures and calls in S2

Cell type sets: initial flow from creator slot sets at each `clo`
(§4.2 keying) ∪ all writes from every sharing closure; escaped cell
⇒ TOP. Calls bind via S1 target sets (multi-target ⇒ bind into all;
TOP callee ⇒ destination TOP + §4.5 escape for reachable values).
Hints: candidates only (§3); `pfixed` freezing remains solely in the
legacy `infer.ben` path until consumers switch.

### 5.7 S2 diagnostic report

The agent-implemented first slice reports the runtime class `:core/tvec`
for `double-array`, `float-array`, and `tvec/new`. These vectors have no
boxed-array allocation-site summary in S2. Vector kinds and element
reads are still unmodeled. A mutable constructor binding does not inherit
the core constructor's class from its name. Resolved function calls
contribute only when the walk and S1 agree on a singleton target; an
unresolved tail call contributes TOP to the return, and `retn` adds `:nil`.

The AI-authored `sa-literal-shapes.ben` adds per-PC read summaries for
fresh arrays, tuples and tables in a branch-free prefix. It snapshots
values at `push`, shares fields across local aliases and updates a known
field on a checked store. In `get @[k] 4`, a numeric `k` previously gave
the false singleton `:number`; the VM and corrected summary give `:nil`.
An unknown index into `@[k]` admits both. Indexed `in` raises on a miss,
whereas a table `in` can return nil. A `ret` immediately after a read uses
that result rather than older occupants of its slot.

`callk`, `calli`, `call1`, `call` and `tcall` use the same field snapshots
as `in` only for a proven fresh container with exactly one argument.
The old flow-insensitive site union could report `:number` for `(a 2)`
after `(put a 3 2)` on a one-element numeric array. That store grows
the array and fills the intervening positions with nil. The new analysis
refuses that shape rather than treating stored values as exhaustive.

Branches, unknown writes, spreads, escapes through calls and scratch
reuse prevent a closed-read claim. Unmodeled container reads widen to
TOP. General CFG, interprocedural and escaped shapes are still open.

For the S2 and `facts-v1` diagnostics, a parameter with no classes yet
is bottom during direct-call propagation. A read of that parameter waits
for its callers instead of permanently widening on the first pass.
Before propagation, `sa-open-parameters` seeds TOP for functions without
a confirmed direct caller, for possible indirect calls and for functions
passed as values, returned or stored. For example `(candidate 0)` does
not prove a numeric parameter if `(map candidate [:surprise])` also runs.
This conservative veto uses S1 slot summaries and can lose precision on
slot reuse. It neither authorizes new call edges nor proves that arbitrary
external bindings are closed. No production consumer relies on it.

The diagnostic keeps entry classes separate from writes to reused local
slots. The VM packs surplus arguments at slot `arity` as a tuple, or as
a struct for `&keys` and `&named`, even when empty. In branch-free code,
a literal loaded immediately before a push is read at the push, so a call
result reusing that register cannot become its own input. Function values
sent to a parent by signal/propagate or to a child by resume/cancel also
open the receiving function's possible argument classes.
If the bytecode references a core environment accessor (`curenv`,
`fiber/getenv`, `root-env`) or dynamic compiler/evaluator (`compile`, `eval`,
`eval-string`), S2 opens entry classes across the analyzed image: reflection
can retrieve functions without an S1 value-flow edge. S2 reports the result
of `record/define` as `:core/record-type`, which has no Tier-A boundary type.
The VM comparisons live in `test/suite-sa-types.ben`.

With `BENDER_SA_TYPES_REPORT=1`, the `sa-types2` summary separates
singleton, mixed, and unknown classes. `abi2-compatible` (formerly
`abi2-ready`) counts complete-analysis signatures with a nonempty,
fixed-arity frame and singleton classes supported by the Tier-A boundary
types. For example, `:nil` can be returned but cannot be passed, while
`:core/tvec` and `:u64` do not qualify in either position. Duplicate and
dynamically tainted definitions are excluded from this count.
`BENDER_SA_TYPES_REPORT=2` also prints each definition's class sets and
boundary verdict. These are flow-insensitive summaries of modeled sites:
slot reuse can widen them, and coverage of captures, mutation, and callers
outside the analyzed image remains incomplete. A compatible signature
does not establish legal lowering or eliminate any native guard.

Run the agent-authored VM comparisons from the checkout root:

```sh
BENDER_TOOLS="$PWD/tools" ./build/bender test/suite-sa-types.ben < /dev/null
```

## 6. Pipeline, facts format, publication, budgets

### 6.1 Placement and gensym discipline

New modules `tools/sa-cfa.ben`, `tools/sa-types.ben`, `tools/sa-facts.ben`
(≤500 lines preferred), imported `:fresh true` at phase boundaries:
S1 after `graph-fixpoint` and profile filtering (candidates need
P1/P2); S2 in the inference phase slot. Load forms must consume
**zero gensyms**: no gensym-producing macros (`and`/`or`/`each`/`try`
family) in load-time forms, per the established rule
(`loop-executor-record.ben:14-16`) — measured zero by the Stage-1
golden gate, not asserted. This is the one explicit exception to
the Clojure-style rule, which applies to the analysis logic inside
the modules. Shared mutable state goes in
`callgraph-state.ben`. Build wiring: `Makefile` (`CALLGRAPH_MODULES`,
`BENDER_INSTALLED_TOOLS`), `meson.build` install lists, amalgamation
check. `callgraph.ben` stays a driver; `infer.ben` is not grown.

### 6.2 Facts sidecar (writer/reader/trust)

Writer: the callgraph process during AOT. In-process consumers read
the live maps. The on-disk sidecar (`<image>.sa-facts.jdn`, schema
`bender-sa-facts-v1`) is for the JIT (image load) and offline
diagnostics; **file facts are candidates only** — the JIT guards
them under its live epoch contract, and no consumer treats identity
match as proof (recompute-or-guard, T2 §6).

Definition key = content hash of the def's words/constants/metadata
+ lexical child path + closure layout (never registration-order ids,
never names alone). Identity fields, all hashed into one
`identity` value: transitive source content hashes (all units +
imports), `--externs` content, `--int-policy`, compiler stamp
(version + executable size, as P2), target triple, FP-contract mode,
mkimage prelude hash, word-affecting codegen flags. Profile hash is
a **separate** field invalidating only candidate entries.

Parser bounds (enforced *during* parse, starting values frozen at
implementation): file ≤ 64 MiB; defs ≤ 100 000; PCs/def ≤ 65 536;
keys/table ≤ 1024; strings ≤ 4 KiB; depth ≤ 32; total fact entries
≤ 2 000 000. Malformed/oversized/stale ⇒ ignore file, generic
compile. No executable forms, no trusted booleans.

Record layout (frozen here; writer/reader implement exactly this):

```text
{:schema "bender-sa-facts-v1" :analysis_version N :complete bool
 :identity <hash-string> :profile_hash <hash-string>
 :defs [{:key <definition-key-string>
         :params [<numfact>…] :ret <numfact>
         :calls {<pc-string> [<target-key-or-extern-name>…] | "top"}
         :slots [{:pc n :slot n :classes [<class-name>…]
                  :exact_int bool :may_be_neg_zero bool
                  :lo <decimal|"inf"|"-inf"> :hi <…>
                  :shape <shape-ref|null>}]
         :tables {<site-id> {:closed {<keyword> <numfact>}…} | :open}
         :records {<slot> <record-key-string>}
         :refusals [<string>…]}…]}
```

`<numfact>` bundles classes+numeric product for one slot. Class sets
are arrays of bounded class-name strings (≤32 entries). Definition
keys and record keys are content strings (never process ids).
Constants are hashed into keys by content: function constants by
their target def's key, cfunctions by core name, number constants by
IEEE-754 bit pattern (so −0.0, +0.0, and NaN payloads are distinct).

### 6.3 Publication and cost budget

**Whole-or-nothing**: if analysis exceeds budget anywhere, *no*
semantic facts are published (per-def `refusals` are diagnostics
only; dependents never consume facts derived through an incomplete
def). Starting caps (heuristics, tuned by Stage-1/2 measurements):
worklist steps ≤ 20 M; total set elements ≤ 5 M facts. (RSS in the
Bender tool process is *reported*, not enforced — counters are the
enforceable budget.) Exceeding ⇒ `analysis-incomplete`
diagnostic + generic emission. Analysis time/RSS are reported per
run (§11) but never gate correctness.

Termination: S1 0-CFA (finite powersets, union joins) and §4.8
refinement terminate as argued; S2 class sets likewise; numeric
intervals terminate by threshold widening; shapes by closed→open
once. The joint S1↔S2 iteration (§4.3 container back-edge) is a
monotone product over the same finite lattices.

## 7. How S3 consumes S1+S2 (sketch)

Key = (def, S1 context when k=1, S2 argument signature at the site).
Copy budget (starting heuristic: ≤2 specialised + generic per def,
total specialised words capped) with the generic copy always emitted.
Each copy carries entry guards per §5.5 and falls back to the rooted
generic original at the original PC with no effect replay. Deopt/
materialisation reuses Goose #9; until it lands, S3 obeys today's
wrapper refusals (§8 precondition). Copies and wrappers remain
ordinary Bender functions — `(type f)` stays `:function` observably,
per owner decision. Policy details are a separate S3
design; S1/S2 guarantee only complete keys + provenance.

## 8. Staging and preconditions

0. **Probe — done** (§10). Reshaped plan accordingly.
1. **S1 diagnostics.** Exit criteria: walk ⊆ S1 invariant holds on
   fixtures + extended/I1 ports; unknown-site reduction measured on
   higher-order fixtures (incl. nbody-idiomatic's 5 sites) with a
   provenance/hotness/eligibility-graded census (param/container/
   capture/result provenance, profile hotness where P1 data exists,
   callee eligibility) replacing §10's unweighted counts;
   adversarial fixtures pass (escaped mutable cells, >8-deep chains,
   SCCs, alias-through-container calls, dynamic-core-identity
   flows); analysis cost reported. No emission change; golden-identical.
2. **S2 diagnostics.** Exit criteria: refusal-class census delta vs
   `infer.ben` (BENDER_EXEC_DEBUG native-skip reasons on probed
   ports, incl. `mixes nil/long`); legacy-token projection agrees on
   hinted fixtures; adversarial numeric fixtures (−0.0, NaN, >2⁵³,
   u64 mixing) pass. No emission change.
3. **Consumers, one at a time**, each with its §1 contract: inliner
   singleton-from-S1; typed-array kinds from S2 elements; records
   step 9 from `sa-record-slots`; Tier-A selection from S2 — **only
   after the T2-fix precondition** (fallback-or-deopt with retained
   rooted original per wrapper family, else refuse installation;
   fallback-flag derivation for S2-selected non-int params is an
   explicit implementation item, generalising today's unhinted
   int-family flag); B1 native ABI; B6 unboxing last. Each step:
   golden diffs explained, targeted suites, instruction A/B (§11).
4. **Selective k=1, S3 seeds** (§4.8, §7).

## 9. No-go list

Hints/PGO as proof; capped fixpoint claimed converged; bottom/top
conflation; name-only identity; non-TOP facts for escaped/tainted
values; guard elision from spelling; facts surviving identity
mismatch; fabricated sidecar facts treated as proof; second deopt
mechanism; post-effect replay; **bottom/reachability gating
DCE/emission exclusion**; benchmark-named shapes; env flags beyond a
kill switch; growing `callgraph.ben`/`infer.ben` instead of modules;
imperative-style new module code (except gensym-free loaders, §6.1).

## 10. Probe results (step 0, instructions-retired gated)

Agent-implemented at `c989f5561` (scratch `build/sa-probe/`, not
shipped; evidence retained there as `census.py`/`probe.py`, census
logs, and the built plain/hinted binaries — outputs were verified
equal during the run; no separate transcript file was retained).
Limits: the census is unweighted
(no provenance/hotness/eligibility grading — that grading is a
Stage-1 exit item); I1 ports are from branch `bench/idiomatic-i1`
@`263e4e944`, not this base; the hint proxy covers today's Tier-A
hint channel only.

**Census (walk resolution):**

| Port | calls resolved | unknown sites |
|---|---:|---:|
| binarytrees / lru / sha256 / merkletrees (imperative) | 11 / 12 / 30 / 17 | 0 / 0 / 0 / 0 |
| nbody (imperative) | 12 | 1 |
| binarytrees-idiomatic (I1) | 12 | 1 |
| lru-idiomatic (I1) | 14 | 0 |
| sha256-idiomatic (I1) | 27 | 0 |
| nbody-idiomatic (I1) | 7 | 5 |

**Perfect-fact proxy** (maximal truthful hints, median instructions
retired, 3 runs): binarytrees 15.088 G→15.089 G (1.000), lru
90.149 G→90.145 G (1.000), sha256 20.109 G→20.111 G (1.000). Hints
lift Tier-A type refusals, but deeper refusals remain (`slot s4
mixes nil/long`; `unhandled op lds`; profile-gated eligibility;
`body not translatable` helpers).

**Consequences adopted in this revision:** S1 targets higher-order
flow (Stage-1 metric = unknown-site reduction there, not imperative
ports); S2's nil-union powerset addresses the `mixes nil/long`
refusal class (Stage-2 metric = refusal-class census); facts alone
claim no instruction wins until Stage-3 consumers accept them. The
<5% kill criterion is rescoped to the Tier-A hint channel only.

**Stage-1 results (agent-implemented `tools/sa-cfa.ben`, diagnostics
only, `BENDER_SA_REPORT=1|2|3`).** Exit criteria met: walk ⊆ S1
holds (0 unsound) on all probed ports and fixtures; golden gate
532 cases byte-identical (8 new `cg-sa-*` fixtures included);
`make test` passes. Fixture outcomes: ho/chain(13 rounds)/scc/
capture/record gained ≥1 singleton each; escape correctly
multi (never singleton); dyn correctly TOP. Known precision
limits, by design phase: container call-shaped sites classify
multi (flow-insensitive slot summaries merge slot-reuse writes);
record-element flows are TOP until records step 9 / S2 shapes.
Graded census (sites singleton/multi/top, gained vs walk-unresolved,
analysis rounds/steps): binarytrees 25: 22/0/3, gained 0; lru 33:
20/0/13, gained 1; sha256 87: 56/3/28, gained 4; merkletrees 39:
27/0/12, gained 1; nbody 69: 22/0/45, gained 0; I1 idiomatic:
binarytrees gained 7, lru gained 8 (ctor 2), sha256 gained 14,
nbody gained 16 (ctor 3) — gains concentrate in higher-order/
idiomatic code as the census predicted. Imperative ports gain ~0
(walk already resolves them), confirming S1's value is idiomatic
flow, not imperative ports.

## 11. Gates and merit metric

Per change: `make test < /dev/null`; targeted native suites;
`make test-callgraph-golden` (diffs explained as intended; default
byte-identical until a consumer stage). Stage 1/2 exit also requires
the §8 adversarial fixtures and walk ⊆ S1 (with §4.1 classified
exceptions). Merit: A/B instructions
retired + peak RSS vs base master on the 11 extended programs
(`--native --no-auto-pgo --no-jit`, `BENDER_NO_PROFILE=1`), plus
`perf.ben` and `matrix_statistics_loops`, native and interpreter;
analysis time/RSS reported separately. Merge at net non-negative;
explain any row >3% worse by cause. Wall-clock panels only on
owner-confirmed quiet hosts.

## 12. Open questions for review

1. *(Answered in review: fiber flows are TOP in phase 1, §4.6/C1.)*
   What VM-audited contract table would a modeled fiber transfer
   require, and is it worth building before S3 needs it?
2. Global-binding extraction (§4.7): are unit-form scanning + env
   cross-checks sufficient, or does kind provenance need compiler
   metadata?
3. Closed-shape join-to-open (§5.4) vs set-of-shapes with
   must-agree reads: precision cost on the probed ports?
4. Contour identity (§4.8): (caller def, PC) strings under tail
   calls — do self-tail recursions collapse contexts usefully?
5. Are the §6.2/§6.3 numeric bounds the right starting values, and
   is whole-or-nothing publication too coarse once per-def
   dependency-closed publication is proven?
