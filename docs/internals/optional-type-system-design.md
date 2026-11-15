# Bender optional type system: design note

**AI-authored.** An agent researched and wrote this note at the project
owner's request. The owner asked what a type system for Bender would look
like and what Bender needs to support it.

The owner's standing decisions, which this note keeps, are:

- the dynamic language comes first;
- types are opt-in, used "where a compiler report says they pay";
- mandatory static typing is a non-goal;
- there is no JIT;
- the runtime stays small and keeps a working bytecode fallback;
- the target class is IL2CPP / Static Hermes.

Sources: `docs/internals/ORCHESTRATOR-PLAN.md:6-8` and
`docs/internals/typed-unboxed-roadmap.md:7`.

This is research only and changes no production code. The evidence is master
5815b147. Two agent-generated surveys back it, both in this directory:

- `optional-type-system-existing-typing.md` covers the hints, the inference
  tool and the typed native tier;
- `optional-type-system-runtime-soundness.md` covers redefinition, mutation,
  value encoding, marshal and fibers.

---

## 0. Summary

- **What exists.** Bender already has *advisory* types:
  - `^type` hints on `defn` parameters and returns (boot.ben:12-105);
  - a type-inference tool (tools/infer.ben);
  - typed C kernels (Tier-A) that trust the hints inside and check them at
    the boundary (callgraph-wrappers.ben:61-120).

  The hints never reach the compiled function. FuncDef has no type field
  (bender.h:1561-1604), the interpreter ignores hints, and only the AOT tools
  read them through a side channel (specials_def.c:427-504,
  compile_api.c:120-182).
- **What this design adds.** A gradual type system that is **sound where
  declared**, in the Static Hermes model:
  - typed code is checked when compiled;
  - values entering typed code from untyped code are checked at the boundary;
  - inside typed code every static type is a fact, so the AOT tier can drop
    its guesses and guards.
- **Principle 1: types never change meaning.** A typed program computes
  exactly what the same program computes with its types erased, or it stops
  earlier with a type error. So `int` is a *refinement* of number (an
  integer-valued double), not a new arithmetic. Wrapping int32 arithmetic is
  an explicit intrinsic, never a side effect of an annotation. This keeps the
  interpreter, the AOT tiers and untyped callers in agreement.
- **Principle 2: no new opcode and no new value tag.** All 16 NaN-box tags are
  used (bender.h:515-532, :784-806). Adding a tag would touch about 60
  `switch (bender_type …)` sites in 25 files, plus marshal. The new pieces are:
  - types live as **FuncDef metadata**;
  - boundary checks use the existing `tchck` (JOP_TYPECHECK, vm.c:2738-2740)
    plus check intrinsics;
  - typed containers and records are **abstract types** with fixed layouts;
  - unboxing happens only in native code.
- **Required extensions, in order:**
  1. a type vocabulary and syntax (macros);
  2. a type checker (written in Bender, run as a compile-time pass);
  3. boundary-check generation;
  4. typed arrays and records as abstract types (C modules);
  5. a FuncDef type section with marshal support and a load-time type verifier;
  6. typed bindings (`var`, `:redef`, globals);
  7. AOT consumption of proven types;
  8. optional interpreter quickening;
  9. tooling (coverage report, annotation advisor).
- **First milestone.** Typed scalar functions (`f64`, `int`, `i32`, `bool`,
  `nil`, `string`, optionals, `any`):
  - checked by a tool-side checker;
  - entered through checked prologues;
  - consumed by Tier-A as proven facts.

  The target is ttfx's 338 functions refused as "type-unproven"
  (typed-path-capability-audit.md, census) and the numeric Benchmarks Game
  programs. Estimate: about 2-3 agent-weeks.
- **Pre-existing defect found.** It should be fixed regardless of this design.
  The Tier-A boundary checks an `:i32`/`:long` parameter only for "is a
  number" (callgraph-wrappers.ben:69), then converts it with
  `bender_unwrap_integer` (:91-93), which truncates with `(int32_t)`
  (bender.h:967). So passing `3.7` to an `^i32` kernel silently computes with
  `3`, while the boxed original computes with `3.7`. That breaks principle 1
  today.

---

## 1. What exists today

| Piece | State | Evidence |
|---|---|---|
| Syntax | `^type` before a parameter, `^type` before the arg vector (return), or `{:hint {:params […] :returns T}}`. Unhinted parameters are `:number`; `^float` aliases `:double` | boot.ben:12-105 |
| `fn` | Rejects `^` parameters | specials_fn.c:110-114 |
| Storage | Def attributes only. Exported to tools via `:analysis-retained-hint-paths` under a retention flag. **Not in FuncDef, not marshalled** | specials_def.c:427-504; compile_api.c:120-182 |
| Vocabulary (closed) | `:long :i32 :i16 :i8 :u64 :u32 :u16 :u8 :double :float :number :array :tuple :pointer :string :keyword :symbol :bool :table :struct :buffer :fiber :function :cfunction :abstract`, with aliases `:int`→`:i32`, `:i64`→`:long`, `:f64`→`:double`, `:f32`→`:float`. No user types, element types, function types or optionals | callgraph-ctypes.ben:34-60 |
| Checking | Interpreter: never. Tools: arity and vocabulary (callgraph-hints.ben:44-194). A hint that contradicts the inferred body refuses emission. Native: the Tier-A wrapper panics on a wrong tag (no fallback) | callgraph-wrappers.ben:61-120 |
| Inference | Lattice `:unknown` < leaves (`:long :double :bool :nil` and int and float widths) < `:number` < `:any` (sticky). Facts are **per register slot**, not per value. PGO seeds unhinted parameters; there is a whole-program fixpoint of at most 8 rounds. Array reads give `:number`. Closed local table shapes only | infer.ben:10-209, :300-400, :679-680 |
| Safety inside kernels | `abort()` on out-of-bounds, int-domain, integrality or division-domain violations. Integers are exact only to ±2^53 | callgraph-tier-a-flow.ben:233-275, :364-372 |
| Typed data | None: no typed arrays, no records except `ffi/defstruct` (C layout in native memory) | boot.ben:5482-5550 |
| Measured payoff | One hinted function went 1.21 s → 0.34 s (about 3.5×, isolated); a dispatch pilot about 1.56×; ttfx census: 8 kernels emitted, 783 refused (338 type-unproven) | typed-path-capability-audit.md; ORCHESTRATOR-PLAN.md:13 |

What is missing for a sound system:

- a runtime home for types;
- types beyond `defn` signatures (locals, fields, lambdas, containers,
  functions);
- integer refinements that are actually checked;
- a soundness story for mutation, redefinition and `eval`;
- boundary checks in the interpreter path;
- typed data representations.

---

## 2. Goals and non-goals

**Goals**

1. Optional, local adoption: typing one hot module must pay off without typing
   its callers.
2. **Sound where declared.** Inside typed code, a value of static type T is a
   T, guaranteed by compile-time checking plus boundary checks.
3. Types never change meaning (principle 1).
4. No opcode changes and no new value tag (principle 2), in line with the
   public-bytecode study (`tmp/public-bytecode-target/DESIGN.md`, not
   moved into docs).
5. Large AOT payoff: unboxed scalars, fixed-offset records, raw typed-array
   access, direct calls, no type guards in typed regions.
6. Clear compile errors with source positions, and a report of where boundary
   checks sit.

**Non-goals**

- Mandatory typing, or type inference over whole untyped programs as a
  language feature. The AOT tool keeps inferring internally.
- Changing dynamic Bender semantics.
- Typing every library function on day one. Generic library functions stay
  `any` until generics land.
- Soundness against the debugger editing frame slots, or against `unsafe/*`
  and FFI pointer writes. These are explicitly unchecked escape hatches.

---

## 3. The type language

Types are written as data, so **no reader change is needed**. Scalars are
keywords; constructors are tuples. The existing `^` hint syntax carries them.

### 3.1 Scalars

| Type | Meaning (dynamic representation unchanged) | Native representation |
|---|---|---|
| `:f64` (alias `:double`, `:number`) | any double | `double` |
| `:int` | integer-valued double, \|x\| ≤ 2^53 | `int64_t` |
| `:i32`, `:u32`, `:i16`, `:u16`, `:i8`, `:u8` | integer-valued double in that range | the C width |
| `:f32` | double exactly representable as float | `float` |
| `:i64`, `:u64` | `int/s64` and `int/u64` abstracts (wrapping, as today) | `int64_t` / `uint64_t`, unboxed |
| `:bool`, `:nil` | booleans; nil | `int` / nothing |
| `:string`, `:symbol`, `:keyword`, `:buffer` | the Bender types | pointers |
| `:any` | anything: the dynamic type | boxed `Bender` |

Integer types are **refinements**:

- `(+ a b)` with `a, b : i32` has type `:int`, because the sum fits ±2^33,
  which is exact. It is not `:i32`.
- `(* a b)` with `a, b : i32` has type `:f64`, because 2^62 exceeds 2^53 and
  is not exact. A programmer who wants int32 multiply-and-wrap writes
  `(i32/mul a b)`, an intrinsic with identical meaning in typed and untyped
  code.
- Narrowing is explicit: `(as :i32 x)` checks the value, and `(i32/wrap x)`
  wraps it.
- Range facts from `for` loops and comparisons refine `:int` to narrower
  ranges, so `(for i 0 n …)` with `n : i32` gives `i : i32` and array
  indexing needs no range check.

### 3.2 Composite and structural types

| Type | Meaning | Soundness note |
|---|---|---|
| `[:? T]` | T or nil (optional) | Typed code must test for nil before using it as T (flow-sensitive narrowing on `if`, `when`, `nil?`) |
| `[:or T U]` | union (limited: scalars and records) | Narrowed by `type` tests, `match` or record predicates |
| `[:tuple A B C]` | fixed-length immutable tuple | Sound: tuples are immutable (value.c:778); a boundary check walks the elements once |
| `[:tuple-of T]` | immutable tuple, all T | Same; the element check is O(n) at the boundary and free afterwards |
| `[:struct {:k T}]` | immutable struct with known keys | Sound (immutable); typed reads use the struct's lookup, or record layout (§5) |
| `[:fn [A B] R]` | function type | Checked at call boundaries (§4.3); no higher-order wrapper cost unless untyped |
| `:array`, `:table` | plain mutable Bender containers, elements `:any` | Sound only as opaque `any`-element containers (§4.4) |
| `[:array-of T]`, records, typed buffers | **typed containers** (§5) | Sound because the container checks its own writes |
| `[:fiber Y R]` | fiber yielding Y and returning R | Phase 3; resume values are checked on entry |

### 3.3 Nominal records

```janet
(defrecord Particle {:x :f64 :y :f64 :vx :f64 :vy :f64 :alive :bool})
(def p (Particle :x 0 :y 0 :vx 1 :vy 2 :alive true))
(p :x)                  # works in untyped code too (abstract :get hook)
(set (p :x) 5)          # checked write: (set (p :x) "a") raises everywhere
```

A record type names a fixed layout. Values are instances of a `core/record`
abstract (§5.2), so untyped code uses them through the ordinary
`get`/`put`/`length`/`next` opcodes, and typed AOT code uses fixed offsets.
Methods go in a record-type method table, reachable as Bender keyword-callee
calls.

### 3.4 Generics (phase 3)

Simple parametric functions:

```janet
(defn ^[:array-of T] amap [^[:fn [T] T] f ^[:array-of T] a] …)
```

They are checked once and instantiated per call site in AOT, which gives
specialization by monomorphization. Until then the core library (`map`,
`filter`, `reduce`, …) is typed with `:any` and sits at a boundary.

### 3.5 Syntax extension (macros only)

- Parameters and returns: as today, with the vocabulary extended to §3.1-3.3.
- Locals: `(let [^:int i 0 ^:f64 acc 0] …)`, `(var ^:f64 acc 0)`,
  `(def ^:i32 n …)`.
- Functions: `fn` accepts `^` parameters, which lifts the restriction at
  specials_fn.c:110-114.
- Assertion and cast: `(as T x)`, which checks and returns the value.
- Module switch: `(declare-typed)` at the top of a file. In a typed module an
  unannotated parameter is an error rather than `:any`, Static Hermes
  "sound mode" style. Outside typed modules annotations are opt-in per
  function.

---

## 4. Soundness model

### 4.1 Where checks happen

A **boundary** is any point where a value whose type the checker cannot prove
flows into a typed slot. Checks are placed only there:

| Boundary | Check |
|---|---|
| Entry of a typed function called from untyped code or an unknown callee | Checked prologue (§4.2) |
| Result of calling an untyped or `any` function from typed code | Check at the call's destination |
| Reads of `var`, `:redef` and dynamic bindings (`dyn`, `defglobal`) | Check unless the binding itself is typed (§4.5) |
| Upvalues that an untyped closure can `set` | Check at read, or forbid untyped `set` on typed captures (the compiler knows every closure that captures a slot) |
| Reads from plain `array`/`table`/`struct` values | Check per read (transient) unless the element type is `any` |
| Fiber `resume`/`yield` values, channel receives, `unmarshal`, `eval`, lane imports | Check on entry |
| `as` casts | Explicit check |

Inside typed code, between checks, there are no guards.

### 4.2 Checked prologue and dual entry, without new opcodes

The compiler emits a prologue at PC 0 of every typed function:

```
tchck  a0 <type-mask>          # coarse tag check, existing JOP_TYPECHECK (vm.c:2738)
ldc    t  i32/check            # refinement checks call an intrinsic cfunction
push   a0
call   t  t
... body (typed) ...
```

- `tchck` already raises a type error on a tag mismatch (`vm_assert_types`).
- Refinements such as integrality, ranges, record identity and tuple element
  types are calls to check intrinsics with stable identity, as in the bytecode
  study's intrinsic registry. The AOT tier recognizes them.
- **Dual entry:**
  - AOT direct calls from typed callers that have proved argument types jump
    past the prologue, to a C function with a typed signature.
  - Interpreted calls always run the prologue. That costs a few dispatches per
    call, acceptable because hot code is native.
  - The prologue length is stored in the type metadata so the native tiers
    know where the unchecked body starts.

### 4.3 Function values

- A typed function passed as a value to untyped code keeps its checked
  prologue, so it is safe by construction.
- An *untyped* function passed into a parameter of type `[:fn [A] R]` is
  accepted after a tag check. Its *results* are then checked at each call
  site in typed code. Arguments typed code passes to it need no check, since
  untyped code accepts anything.

This is the transient strategy: it allocates no higher-order wrappers and
costs one check per call.

### 4.4 Mutable containers

This is the central soundness problem. A typed function that receives a plain
Bender array as `[:array-of :f64]` cannot trust it, because any untyped code
can `put` a string into it later. The value-level survey confirms arrays
extend and nil-fill on put (value.c:782-794).

Options:

- **(a) Typed containers enforce their own invariant (recommended).**
  `[:array-of :f64]` is a `core/f64array` abstract whose `put` hook checks the
  element type in C. Untyped code can share it freely and still cannot break
  it. Typed AOT code reads raw `double*`. Section 5.1 covers this.
- **(b) Transient reads.** A plain array typed as `[:array-of T]` is checked
  at every element read. That is sound but costs a check per read; it is
  acceptable for interop code, not for hot loops.
- **(c) Copy at the boundary.** Convert a plain array into a typed array once.
  That is O(n), and identity is lost.

The type system accepts all three: (a) for typed data, and (b) and (c) at
interop edges, with the cost reported.

### 4.5 Redefinition, globals and `eval`

The runtime survey gives the rules this must respect:

- **Plain `def`** embeds the value as a compile-time constant
  (compile.c:377-380). A re-`def` creates a new environment entry, and
  already-compiled callers keep the old value (specials_def.c:410). **Typed
  calls to a `def`'d function are therefore sound by construction**: the
  callee identity is fixed at compile time, which is the same property the
  compiler's inlining and identity guards rely on (compile_call.c:194-304).
- **`var`** is a one-element array cell that any holder of the environment's
  `:ref` can write (specials_def.c:279-286). **`:redef`** bindings are dynamic
  reference cells (compile.c:381-386). A typed `var`/`:redef` binding gets a
  **typed cell**, a one-slot record (§5.2) whose `put` checks the declared
  type. Every writer, typed or not, is then checked. Untyped bindings read by
  typed code are checked at the read.
- **`defglobal`/`setdyn`/`dyn`** have no static identity; they are always
  `:any` with a check at the read.
- **`eval`/`compile`/`asm`/`unmarshal`.** Code compiled at run time is typed
  only if it passes the checker against the environment's declared binding
  types, which are stored in binding metadata alongside today's `:hint`.
  Otherwise it is untyped and meets typed code only at checked boundaries.
  Bytecode from `asm`/`unmarshal` carries types only if the type verifier
  (§6.3) accepts them; otherwise the types are dropped and the code runs as
  untyped.
- **Prototype mutation** (`table/setproto`, table.c:606) does not affect
  typed code. Records are nominal and do not use table prototypes. Method
  calls on records resolve through the record type's method table at compile
  time for `defrecord` methods, and through the guarded keyword-callee path
  otherwise.

### 4.6 Fibers, interrupts and the debugger

- Frame slots are boxed `Bender` values scanned by the GC (gc.c:823). Quantum
  interrupts poll at calls and backward jumps (vm.c:796-803, :3133). Native
  code that keeps unboxed locals must **materialize them boxed** at every
  call, back-edge poll, yield and GC point, and at native-to-VM exits. That is
  the existing exit discipline of Tier-B (exit at the original PC), extended
  to typed locals. Doubles and int53 values box losslessly into the NaN box,
  so this conversion never allocates. `:i64` is the exception: it boxes into
  an `int/s64` allocation, so native code defers that to exits only.
- The debugger can write any value into a slot (debug.c:327-343). Debugger
  writes are declared outside the soundness guarantee. Optionally, a frame
  edited by the debugger is flagged and always resumes in the interpreter.

### 4.7 Blame and errors

- Boundary failures raise ordinary Bender errors, catchable with `try`, of
  the form "expected :i32 for parameter n of f, got 3.7". The sourcemap points
  at the boundary.
- Compile-time type errors are compile errors with source line and column.
- Lints flag annotations that cost more than they gain, for example a check
  inside a hot loop.

---

## 5. Representations: typed data without new tags

### 5.1 Typed arrays (`src/core/typedarray.c`, new module)

- Abstract types `core/f64array`, `core/f32array`, `core/i32array`,
  `core/u8array`, … with a header `{count, capacity, elem_kind}` and inline
  raw storage.
- Abstract hooks give dynamic code full access through existing opcodes:
  - `get`/`put` (index access, with `put` converting and checking the
    element);
  - `length`;
  - `next` (iteration);
  - `marshal`/`unmarshal` (lanes, images);
  - `tostring`.
- AOT typed code reads and writes the raw buffer with bounds checks that range
  facts can eliminate.
- Typed Bender code also gets fast `in`/`put` fast paths for these abstracts
  in the interpreter: implementation behind JOP_GET/JOP_PUT, no new opcode.
- This also fills the "no typed arrays" gap for games and numeric code, and
  needs no type system to be useful.

### 5.2 Records (`src/core/record.c`, new module)

- A `defrecord` creates a **record descriptor** with:
  - its name;
  - field keywords, field types and offsets;
  - a method table;
  - a per-field "nullable" bit.
- An instance is one `core/record` abstract: a descriptor pointer followed by
  the fields. Scalars are stored unboxed or boxed according to a layout
  choice.
  - *Boxed fields* (one `Bender` each) keep GC marking trivial and suit the
    first version.
  - *Unboxed fields* (`double`, `int32_t`) save memory and conversions, and
    need a descriptor-driven mark function.
- `get`/`put` hooks map a keyword to an offset (a perfect hash or small table
  in the descriptor). `put` checks the field type, so untyped code can mutate
  records soundly.
- Typed AOT code uses `obj->fields[k]` at a constant offset: S3 field access
  with no hashing and no guard beyond the record-type check at the boundary.
- Record identity checks (`[:record Particle]`) compare descriptor pointers.

### 5.3 Typed cells

`(var ^:f64 acc 0)` at top level, and typed `:redef` bindings, use a one-field
record as their cell. Section 4.5 covers this.

### 5.4 Native representations

| Static type | Native C |
|---|---|
| `:f64` | `double` |
| `:int` and the int widths | `int64_t` or the C width; narrowing is proved by refinement |
| `:bool` | `int` |
| records | pointer to the struct |
| typed arrays | pointer to the header and data |
| other types | boxed `Bender` |

Tier-A already emits all of these scalar forms.

---

## 6. Where types live and how they are trusted

### 6.1 FuncDef type metadata

The section is optional and marshalled under a flag. Bit 0x80000000 is the
only free flag bit (bender.h:1281-1323). The public-bytecode study proposes
moving the codegen generation out of bits 29-30, which also frees those, so
the two changes should be designed together.

```c
typedef struct {
    uint16_t prologue_len;        /* checked-prologue length (dual entry) */
    uint16_t nparams;
    BenderTypeRef ret;
    BenderTypeRef *params;        /* nparams */
    BenderTypeRef *slots;         /* per-slot type at each PC range, optional */
    uint32_t nslotranges;
    BenderTypeTable *types;       /* interned type expressions, record descriptor refs */
} BenderFuncTypes;
/* BenderFuncDef gains: const BenderFuncTypes *types; */
```

Per-slot types are per PC range, because registers are reused. infer.ben's
current per-slot granularity is exactly what causes refusals today, and the
roadmap ranks "per-PC slot versioning" as the top lever
(typed-unboxed-roadmap.md).

- **asm and disasm** get a `:types` key, so tools and external producers see
  the same data.
- **Marshal** writes the section after the closure bitset (marsh.c:1224-1232)
  and re-verifies it on load. Lanes use the funcdef code cache
  (marsh.c:92-93), so verifying once per definition is cheap.

### 6.2 Who produces types

The **type checker** runs on macroexpanded Bender forms. It is bidirectional:
signatures are annotated and locals are inferred within a function. It runs
in two modes:

1. **Tool mode** for milestone 1: `tools/typecheck.ben` beside the callgraph
   tools, reusing infer.ben's lattice and the hint vocabulary.
2. **Compiler pass**: enabled by `(declare-typed)` or the compile-environment
   key `:typecheck`. It emits the prologue, the type section and boundary
   checks.

The checker is written in Bender and lives in its own modules
(`tools/typecheck-*.ben`, and later `src/boot` integration), per AGENTS.md.

### 6.3 Type verifier (load-time trust)

Types from untrusted sources (asm, unmarshal, external producers) must not be
trusted blindly, because the AOT tier and interpreter quickening would act on
them. A **type verifier** (C, `src/core/typeverify.c`):

- runs a linear, per-PC abstract interpretation over the bytecode using the
  metadata;
- checks that every typed slot is produced by an operation whose result type
  matches, given the opcode's typing rule (for example `add` of two `:f64`
  gives `:f64`, and of two `:i32` gives `:int`);
- checks that the prologue matches the parameter types;
- checks that calls to typed callees respect the callee's signature or pass
  through a check.

On failure the metadata is dropped and the code runs as untyped; it is never
rejected. This is the JVM's verifier idea applied to *optional* types, and it
is cheap because the opcode typing rules are simple.

### 6.4 Interplay with PGO and inference

- In typed code, PGO is not needed for types: facts replace evidence.
- In untyped code, inference and PGO keep working exactly as today. The
  annotation advisor (annotation-advisor-spec.md) uses PGO evidence to
  *suggest* annotations, never to insert them silently. That matches the
  owner's rule.
- Mixed code: the native tiers treat boundary checks as guards whose failure
  raises an error, unlike PGO guards, which fall back to the interpreter.

---

## 7. How each tier uses types

| Tier | Benefit |
|---|---|
| Compiler | Type errors at compile time; constant `def` callee signatures known; prologue emission |
| Interpreter | Modest. Optionally, PC-preserving quickening to internal typed ops that skip tag tests (public-bytecode study §C.1). Dispatch cost remains, so expect a small gain; do not claim more without measuring |
| Tier-B executors | Guards removed in typed regions; record and typed-array fast paths |
| Tier-A kernels | Proven parameter and slot types replace hints plus inference, so far fewer refusals (the 338 "type-unproven" ttfx functions are the target set). The wrapper becomes the prologue's native twin, raising a normal error on mismatch instead of panicking |
| Whole-program AOT | Direct typed calls between typed functions (no boxing between kernels); monomorphized generics; records at fixed offsets; unboxed loops |

---

## 8. Required Bender extensions, ranked

| # | Extension | Where (new modules per AGENTS.md) | Kind | Tier for implementation |
|---|---|---|---|---|
| 0 | **Fix the Tier-A int boundary truncation** (check integrality and range before `bender_unwrap_integer`) | tools/callgraph-wrappers.ben | bug fix, independent | strong (native codegen) |
| 1 | Type vocabulary and `^` syntax for locals, `fn`, `var`, `as`, `declare-typed` | boot.ben macros (a new boot section), specials_fn.c restriction lifted | language surface | mid |
| 2 | Type checker (tool mode, then compiler pass) | tools/typecheck-*.ben, then a compile hook | new subsystem | strong (compiler semantics) |
| 3 | Boundary-check generation (prologue via `tchck` plus check intrinsics; checks at call results, reads of `var`/dynamic bindings, resume) | compiler pass plus `src/core/typecheck_intrinsics.c` | compiler and runtime | strong |
| 4 | Typed arrays | src/core/typedarray.c (abstract type, marshal) | runtime | strong (GC and marshal) |
| 5 | Records and typed cells | src/core/record.c; `defrecord` macro | runtime | strong |
| 6 | FuncDef type section, asm/disasm `:types`, marshal, type verifier | bender.h field, marsh.c section, src/core/typeverify.c | bytecode metadata | strong |
| 7 | Typed bindings (environment metadata `:type`, typed `var`/`:redef` cells) | specials_def.c, boot.ben | compiler | strong |
| 8 | AOT consumption (Tier-A/B read types, per-PC slot types, typed direct calls, re-boxing at safepoints) | tools/callgraph-*, loop-executor* | native codegen | strong |
| 9 | Interpreter quickening for typed ops (optional) | per public-bytecode study §C.1 | VM | strong |
| 10 | Tooling: typed-coverage and boundary-cost report; annotation advisor | tools/ | tooling | mid |

No opcode is added. `tchck` already exists. Everything else is metadata,
macros, abstract types, intrinsics or native-tier work.

---

## 9. Roadmap and first milestone

**M0 (independent, now):** extension #0, the Tier-A int truncation fix.

**M1 Typed scalar functions (≈ 2-3 agent-weeks):**
- the vocabulary `:f64 :int :i32 :u32 :u8 :bool :nil :string :keyword :any
  [:? T]`, with locals and returns;
- the checker in tool mode on single modules;
- the prologue via `tchck` plus `int/check`-style intrinsics;
- type metadata kept in a sidecar first (as hints are today) to avoid
  touching FuncDef;
- Tier-A consumes proven types.

Gate: results and errors byte-identical to the erased program on the test
suites, with no wall-clock claims until the frozen timing gate. Report the
change in the ttfx kernel census (8 emitted / 338 type-unproven) and in
Benchmarks Game nbody, spectralnorm, mandelbrot and fannkuch native coverage.

**M2 Typed data (≈ 2-3 weeks):** typed arrays, records, typed cells, and
container types in the checker. Gate: an S3-style fixed-offset record access
in native code; marshal round trips; lanes.

**M3 Bytecode-level types (≈ 2 weeks):** the FuncDef type section, asm/disasm,
marshal, the type verifier and dual entry. Gate: verifier differential tests;
types from untrusted asm are dropped, not trusted.

**M4 Breadth (open-ended):** function types, generics with monomorphization,
fiber types, typed core-library signatures, the compiler-pass mode by
default in `(declare-typed)` modules, and interpreter quickening.

---

## 10. Risks

1. **Boundary cost.** Gradually typed systems (Typed Racket's experience) can
   get *slower* when typed and untyped code alternate in hot paths. Mitigations:
   - transient checks only, with no deep higher-order wrappers;
   - a report of check counts per boundary;
   - the guidance "type a whole hot module, not one function in a loop".
2. **Generic library functions.** Until generics land, typed code calling
   `map` or `reduce` gets `:any` results and a check per call. A typed core
   subset is needed early for practical use.
3. **Annotation burden.** Mitigated by local inference within functions and
   the PGO-driven advisor.
4. **Semantics drift.** Principle 1 must be tested mechanically: every typed
   test also runs with types erased and must produce identical results and
   errors.
5. **Mutable plain containers.** Typed code meeting plain arrays and tables
   pays per-read checks. Developers must adopt typed arrays and records in hot
   paths.
6. **Metadata in images and lanes.** It needs a marshal format change and
   verification. Older images without the section remain untyped and valid.
7. **Interpreter expectations.** The payoff is mainly native. The interpreter
   gains little, so the claims should say so.
8. **Interaction with existing hints.** The existing `^:long`-style hints must
   keep working. They become annotations under the new checker, and "trusted
   hint" semantics end, because hints are now checked.

---

## 11. Relevance to "faster than LuaJIT without a JIT"

- LuaJIT wins by specializing at run time on observed types. A sound typed
  subset gives Bender those facts **ahead of time and with certainty**, so
  typed hot code needs no guards or deoptimization at all. That is what
  Static Hermes does, and it is the most credible route to the owner's
  2-3× native target (typed-unboxed-roadmap.md:7) on code that is typed.
- Untyped code still depends on inference, PGO and the inline caches and
  quickening in the public-bytecode study. The two plans complement each
  other: types for the hot core, and dynamic speedups for everything else.
- Records and typed arrays remove the two largest remaining costs in numeric
  and game code: hash-based field access, and boxed element access.
