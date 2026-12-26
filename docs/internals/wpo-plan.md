I think there is a better architectural approach for Bender than either implementing Stalin wholesale or moving all optimization into LLVM.

**Keep the bytecode architecture, but separate the point at which Bender discovers optimization opportunities from the point at which it generates optimized machine code.**

We can preserve the existing VM, portable bytecode, native executors, C backend, and dynamic language semantics while gaining much of the information that makes Stalin effective.

I would pursue this as a new whole-program optimization layer for `--native`.

## 1. First, how LLVM actually does it

LLVM absolutely does compile an intermediate representation. LLVM even has a binary serialization of that representation called **LLVM bitcode**.

The important distinction is what information the representation retains.

| Property | Bender bytecode | LLVM IR |
|---|---|---|
| Representation | Register-based VM instructions | Typed SSA |
| Variable identity | Reusable frame slots | Distinct values for each definition |
| Arithmetic | Frequently dynamically typed | Explicit operand types |
| Closures | Materialized environments and upvalues | Frontend-defined representations |
| Function calls | VM calling conventions | Explicit calling conventions |
| Memory operations | Often implicit in VM operations | Explicit loads and stores |
| Primary purpose | Execution and portability | Optimization and code generation |

Consider this Bender expression:

```clojure
(defn square-sum [x y]
  (+ (* x x) (* y y)))
```

Conceptually, our bytecode might resemble:

```text
mul  2 0 0
mul  3 1 1
add  2 2 3
ret  2
```

Slot `2` has two different meanings during execution.

LLVM could represent a proven floating-point specialization as:

```llvm
define double @square_sum(double %x, double %y) {
  %a = fmul double %x, %x
  %b = fmul double %y, %y
  %c = fadd double %a, %b
  ret double %c
}
```

Every intermediate value has a distinct identity. LLVM can reason about its lifetime, dependencies, representation and uses.

LLVM also performs whole-program optimization through **LTO** and **ThinLTO**, where information from independently compiled modules is combined before final machine-code generation.

ThinLTO is particularly interesting for Bender because it uses compact function summaries to make global optimization decisions without loading and optimizing every function body simultaneously.

That is a technique worth borrowing.

## 2. Was following SBCL's approach a mistake?

**No. I would retain that architectural decision.**

There is an important nuance to SBCL's architecture.

SBCL has multiple conceptual compiler stages:

- **IR1:** Higher-level representation, type inference, control-flow analysis, transformations and optimization.
- **IR2:** Lower-level representation, storage allocation, representation selection and machine-specific operations.
- **Backend:** Register allocation and machine-code generation.

SBCL delays many representation and machine-level decisions until it has sufficient information.

That is still a good principle for Bender.

The opportunity is to collect and retain more semantic information before our existing bytecode compiler commits to storage locations, environment layouts and generic operations.

**Analyze early, specialize late.**

We can do both.

## 3. What Bender actually has today

I inspected the current implementation and the other agent's assessment understates several existing capabilities.

| Capability | Actual status |
|---|---|
| Whole-program call graph | Already implemented |
| Interprocedural type inference | Already implemented, with limitations |
| Typed-vector propagation through function calls and returns | Already implemented |
| Nested-loop scalarization | Already implemented for qualifying nests |
| Captured mutable-state specialization | Experimental, default-off |
| Private native calling convention | Experimental, default-off |
| LLVM emission | Existing limited offline backend |
| Original-bytecode verification | Substantial existing infrastructure |
| GC | Non-moving generational collector |

The last point is particularly helpful. Bender's existing collector being non-moving simplifies some native optimizations, although rooting, backing-storage lifetime and write barriers remain essential.

Relevant existing modules:

- [callgraph-inference.ben](tools/callgraph-inference.ben)
- [native-typed-arrays.ben](tools/native-typed-arrays.ben)
- [native-loop-strip-nest.ben](tools/native-loop-strip-nest.ben)
- [native-private-call.ben](tools/native-private-call.ben)
- [native-backend-llvm.ben](tools/native-backend-llvm.ben)
- [bytecode-rep-verify.ben](tools/bytecode-rep-verify.ben)

There is also newer AI-authored work on `perf/native-hotpaths` that extends typed-vector propagation through captured variables and supports additional nested-loop cases. That branch currently descends from the merged reader work.

We should account for those improvements before designing replacements.

---

# 4. My proposed architecture

I would introduce a **whole-program analysis layer alongside the existing compiler**, initially without introducing another executable IR.

```text
                    Bender source
                          │
                   Reader and macros
                          │
                  Resolved lexical forms
                          │
              ┌───────────┴────────────┐
              │                        │
       Existing compiler        Semantic facts
              │                        │
       Bender bytecode          Binding identities
              │                 Capture relationships
              │                 Constructor provenance
              │                 Mutation information
              │                        │
              ├────────────────────────┘
              │
       Whole-program analysis
              │
       ┌──────┴───────────────────┐
       │                          │
   Function summaries       Value-flow analysis
   Call graph               Escape analysis
   Effects                  Representation analysis
       │                          │
       └───────────┬──────────────┘
                   │
          Specialization planner
                   │
          Independent verification
                   │
          ┌────────┼──────────┐
          │        │          │
       C backend  LLVM     ARM64 backend
          │        │          │
          └────────┴──────────┘
                   │
           Optimized executable
                   │
          Existing VM fallback
```

The existing bytecode remains the authoritative executable representation.

The extra analysis only exists during native compilation, with minimal runtime metadata where required for safe execution.

Ordinary interpreted execution should incur no additional cost.

## 5. The clever part: reconstruct SSA without replacing bytecode

We do not need to rewrite Bender's compiler into an LLVM-like compiler to obtain the benefits of SSA.

We can construct **an analysis-only SSA representation from existing bytecode**.

For example:

```text
Original bytecode:

ldc  0 10
mul  1 0 0
add  0 1 0
ret  0
```

The analyzer assigns versions:

```text
slot0.1 = constant 10
slot1.1 = multiply slot0.1 slot0.1
slot0.2 = add slot1.1 slot0.1
return slot0.2
```

Now we know that `slot0.1` and `slot0.2` are different values.

For control-flow joins and loops, we introduce analysis-only phi nodes.

```text
i.0 = 0

loop:
    i.1 = phi(i.0, i.2)
    ...
    i.2 = i.1 + 1
    goto loop
```

That gives us:

- Accurate value lifetimes.
- Constant propagation.
- Loop induction variables.
- Elimination of redundant type checks.
- Bounds-check elimination.
- Dead-value elimination.
- Representation inference.
- Escape analysis.
- More reliable function-target identification.

Every analyzed instruction retains its original bytecode PC.

This is valuable because the existing VM, debugging infrastructure, verifier and deoptimization paths already understand those PCs.

### Why this matters specifically for Bender

The current typed-array analyzer explicitly requires all definitions of a slot to agree on its type.

That can lose information unnecessarily:

```clojure
(let [a (double-array 100)]
  (calculate a))

(let [b "hello"]
  (print b))
```

If the compiler reuses the same frame slot for `a` and `b`, a flow-insensitive analysis can lose the typed-vector information.

SSA-style value identities solve this without changing the bytecode instruction set or frame allocator.

**This would be my first foundational optimization project.**

---

# 6. Optimize earlier by retaining semantic information

Reconstructing SSA solves many problems, but some information is much easier to capture before bytecode emission.

I would add an optional compiler mechanism that records semantic facts while the existing compiler resolves bindings.

For example:

```clojure
(defn make-vec [n]
  (double-array n 0.0))

(def xs (make-vec 5))

(defn advance []
  (put xs 0 (+ (xs 0) 1.0)))
```

Before lowering, the compiler knows:

- `xs` refers to one particular lexical binding.
- `make-vec` is a specific function.
- `double-array` is a known constructor.
- `xs` is captured by `advance`.
- The binding is immutable, although its contents are mutable.

After lowering, the optimizer may have to rediscover this from `ldu`, calls, constants and frame slots.

Instead, retain records conceptually like:

```clojure
{:binding-id 42
 :constructor :double-array
 :element-type :f64
 :binding-mutable false
 :contents-mutable true
 :captured-by [advance]
 :defining-function 7}
```

These facts should use actual lexical binding identities, never symbol names alone.

They would be produced during the existing compilation process, after macro expansion as bindings are resolved. We should avoid a second macro-expansion pass because macros may have compile-time effects or produce different generated symbols.

The final optimizer combines:

```text
Early semantic facts
        +
Final bytecode analysis
        +
Whole-program call graph
        +
Optional profile information
        =
Native specialization decisions
```

The final bytecode and runtime guards remain authoritative. Stale or inconsistent early facts must result in refusal.

This gives Bender much of the benefit of a higher-level IR without maintaining a second compiler frontend.

---

# 7. Solving the dynamic-language problem

This is where I would depart most significantly from Stalin.

Stalin generally benefits from reasoning about a closed program. Bender needs to support dynamic calls, mutable state, fibers, runtime compilation, module loading and debugging.

We can establish **closed-world assumptions locally**, wherever they can be proven or guarded.

## A. Classify function effects

Every analyzed function gets an effect summary.

Illustrative examples:

| Function | Effects |
|---|---|
| `square` | Pure numeric |
| `math/sqrt` | Known numeric operation with defined error behavior |
| `advance` | Reads and writes typed vectors |
| `gen-random` | Reads and writes one captured scalar |
| `array/push` | Mutation, possible allocation and storage relocation |
| `print` | I/O |
| `yield` | Suspension |
| `eval` | Dynamic code execution |
| Unknown function | Conservatively unrestricted |

Effects propagate through the call graph until they reach a fixed point.

For instance:

```clojure
(defn distance [x y]
  (math/sqrt (+ (* x x) (* y y))))
```

If all operations have known behavior, Bender can determine that this function needs no general-purpose VM dispatch for its numeric specialization.

An `eval` somewhere else in the program should not automatically disable this optimization.

## B. Guard once at the boundary

Consider:

```clojure
(defn sum-array [xs]
  (var sum 0.0)
  (for i 0 (length xs)
    (+= sum (xs i)))
  sum)
```

A generic execution path may repeatedly perform:

```text
Check receiver type
Check element kind
Check index type
Check bounds
Read value
Box value
Check addition operands
Add
Box result
Repeat
```

The desired specialization is conceptually:

```c
if (is_f64_tvec(xs)) {
    double sum = 0.0;
    double *data = checked_data(xs);
    int32_t n = checked_length(xs);

    for (int32_t i = 0; i < n; i++) {
        sum += data[i];
    }

    return box_double(sum);
}

return generic_execution(...);
```

The actual emitted implementation must preserve Bender's polling, interruption and numeric semantics, but the important optimization is moving checks outside the repeated work.

If a region cannot resize the vector, invoke unknown code, or otherwise invalidate its backing storage, we can reuse the validated information within that region.

Bender already has pieces of this. The proposed global analysis would allow more code to qualify automatically.

## C. Use runtime identity guards for dynamic bindings

Suppose the analysis discovers:

```clojure
(defn transform [x] (* x x))
```

A caller can use a specialized native function provided the actual live callee matches the expected function and its relevant environment assumptions.

Conceptually:

```c
if (matches_expected_function(callee)) {
    return optimized_transform(x);
}

return generic_call(callee, x);
```

For mutable module bindings, we could later introduce version counters where every relevant mutation is covered.

Initially, I would prefer direct identity guards. They are easier to verify.

For loops we hoist guards only when effect analysis proves the binding cannot change within the guarded execution interval.

That allows dynamic redefinition while preserving fast execution for stable code.

This is similar in principle to speculative optimization in modern dynamic-language runtimes, but it can be done ahead of time.

---

# 8. Solving closure overhead without eliminating closures globally

This is an important opportunity for FASTA and functional programs.

Consider the existing benchmark:

```clojure
(var seed 42)

(defn gen-random []
  (set seed (% (+ (* seed IA) IC) IM))
  (/ (* 1.0 seed) IM))

(defn select-char [cum chars]
  (def r (gen-random))
  ...)
```

There are several distinct things here that should be optimized separately.

| Captured value | Possible optimization |
|---|---|
| `IA` | Constant propagation when proven immutable |
| `IC` | Constant propagation |
| `IM` | Constant propagation |
| `gen-random` | Direct native callee after identity validation |
| `seed` | Explicit access to shared mutable state |
| Closure object | Retain whenever observable |

Instead of treating the entire closure as an obstacle, generate a specialized native helper that takes its required environment explicitly.

Conceptually:

```c
static double gen_random_native(SeedState *state) {
    double seed = state->seed;

    seed = fmod(seed * 3877.0 + 29573.0, 139968.0);

    state->seed = seed;

    return seed / 139968.0;
}
```

The caller can then invoke it directly:

```c
double r = gen_random_native(state);
```

Here `SeedState` illustrates the concept. A first implementation should operate through the existing validated environment storage, maintaining its GC and mutation contracts.

### More aggressive optimization

If analysis proves that no external observer can access the seed during a particular execution interval, keep the scalar in a C local across multiple iterations.

```c
double seed = load_seed(environment);

for (...) {
    seed = next_seed(seed);
    ...
}

store_seed(environment, seed);
```

The compiler must publish the current state at every observable boundary, including interruptions, exceptions and dynamic calls.

Two closures created from separate invocations must still have independent state. Closures sharing an environment must continue to share it.

The optimization removes unnecessary environment traffic without changing the language's closure semantics.

### Why optimize the entire call chain?

There is already an AI-authored [FASTA captured-leaf experiment](docs/internals/fasta-captured-leaf-results.md).

It achieved approximately **4.35% improvement** on its historical benchmark, missing the predefined 5% promotion threshold.

That is useful evidence.

It suggests that specializing `gen-random` in isolation leaves substantial overhead elsewhere.

I would target the complete hot path:

```text
sequence-generation loop
          │
      select-char
          │
      gen-random
          │
      seed update
```

The goal is to remove repeated VM transitions across this chain, while preserving the original random sequence and arithmetic order.

---

# 9. Solve the fiber and GC problem with precise execution boundaries

This is probably the hardest correctness problem.

Native execution needs to preserve:

- Fiber suspension and resumption.
- Quantum interruption.
- GC roots.
- Exceptions.
- Debugging and tracing.
- Exact mutation ordering.
- Correct VM state on fallback.

We should use the original bytecode as the recovery mechanism.

For every optimization region, record the necessary restoration information.

Conceptually:

```text
Original PC: 87

Live values:
    slot 0 = boxed reference xs
    slot 1 = native int32 i
    slot 2 = native double sum
    slot 3 = dead

Pending effects:
    none

Resume:
    bytecode PC 87
```

During normal execution, `i` and `sum` can remain in native registers or C locals.

At an observable boundary, publish the required live state and return to the existing runtime.

```text
             Native execution
                    │
       ┌────────────┴────────────┐
       │                         │
   Continue normally       Boundary reached
       │                         │
   Native locals            Publish live values
                                 │
                            Publish exact PC
                                 │
                           Runtime handles event
                                 │
                          Revalidate assumptions
                                 │
                         Resume native or VM
```

An important rule: **never replay a completed side effect**.

If a native operation has already incremented the FASTA seed, returning to the bytecode instruction that increments it again would silently corrupt the program.

Each permitted exit must distinguish:

- Before the operation.
- After the operation.
- Whether an externally visible mutation has completed.

### Build on existing work

Bender already has experimental count-based typed-vector execution strips and representation verification.

The [typed-vector strip evidence](docs/internals/tvec-native-region-c3.md) also documents a previous state-restoration hazard. That is a strong reason to implement this incrementally.

I would initially:

1. Retain the existing polling contracts.
2. Keep object references in traced runtime locations.
3. Unbox numeric temporaries only.
4. Allow optimized execution within independently verified regions.
5. Refuse optimization at unsupported boundaries.
6. Extend delayed state publication only after differential and forced-deoptimization testing.

We should not loosen existing native admission rules simply to get more benchmark coverage.

---

# 10. Solve code bloat through shared specializations

This is the second major problem with unrestricted Stalin-style optimization.

Imagine:

```clojure
(defn add [a b] (+ a b))
```

An unrestricted compiler might generate many variants:

```text
add_int_int
add_int_double
add_double_int
add_double_double
add_constant_1_int
add_constant_2_int
...
```

Multiply that across thousands of functions, recursive call graphs and closures, and compilation becomes expensive.

Instead, specialize primarily by **representation**, sharing implementations between callers.

For example:

```text
add_boxed
add_f64_f64
add_i32_i32_checked
```

Different call sites with the same verified representation reuse the same implementation.

Different closures with compatible layouts can share native code while receiving their individual environments as arguments.

### Proposed initial specialization budgets

These are engineering starting points, to be tuned with measurements.

| Resource | Initial budget |
|---|---:|
| Specialized variants per function | 2 |
| Known targets at a polymorphic call site | 2 |
| Interprocedural specialization depth | 3 |
| Recursive specialization | One stable representation per recursive group |
| Automatic inlining | Small, proven profitable callees |
| Additional executable text | 10% program-wide target |
| Exceeded budget | Shared generic implementation |

A compiler should estimate profitability using something like:

```text
estimated benefit =
    execution frequency
    × eliminated operations
    − additional guards
    − boundary costs
    − code-size penalty
```

Profiles can determine where to spend the budget.

Static verification and runtime guards determine whether the optimization is legal.

### A particularly useful technique: outline cold code

For example, rather than duplicating a complete fallback into every specialized function:

```c
if (unexpected_type)
    return generic_fallback(...);
```

Keep fallback handling in shared cold helpers.

The optimized path remains compact, improving instruction-cache behavior and giving Clang or LLVM smaller functions to optimize.

We should explicitly measure executable text size and retired instructions. Generated C source size alone is not a reliable measure of code bloat.

---

# 11. Whole-program optimization without whole-program compilation

This is where I would borrow the most from LLVM ThinLTO.

For every function, produce a compact summary.

Conceptually:

```clojure
{:function advance
 :parameters [:f64
              :f64-array :f64-array :f64-array
              :f64-array :f64-array :f64-array
              :f64-array]

 :returns :f64-array

 :effects [:read-vector :write-vector]

 :captures []

 :calls [math/sqrt]

 :may-yield false
 :may-allocate false
 :may-call-unknown false

 :loops 3
 :maximum-loop-depth 2}
```

This is an illustrative possible summary, subject to verification of all actual operations.

Then analyze summaries across the program.

```text
Module A ── summaries ──┐
Module B ── summaries ──┤
Module C ── summaries ──┼── Global analysis
Module D ── summaries ──┤
Libraries ─ summaries ──┘
                             │
                    Select specializations
                             │
                   Import necessary bodies
                             │
                     Generate native code
```

This provides:

- Interprocedural constant propagation.
- Cross-module type inference.
- Closure-target resolution.
- Effect propagation.
- Escape analysis.
- Cross-module specialization.
- Selective inlining.
- Incremental compilation opportunities.

Eventually, summaries could be cached using source content, normalized bytecode, compiler version, compilation options and dependency identities.

When one module changes, invalidate affected summaries and specializations rather than recompiling unrelated modules.

This is how we can make whole-program optimization practical for large applications.

---

# 12. Escape analysis and allocation elimination

Stalin's allocation optimizations are particularly attractive for Bender.

Consider:

```clojure
(defn magnitude [x y]
  (def point [x y])
  (math/sqrt
    (+ (* (point 0) (point 0))
       (* (point 1) (point 1)))))
```

A sufficiently capable optimizer should determine that `point`:

- Never escapes.
- Has a known length.
- Is accessed through known indexes.
- Has no observable object identity in this context.

It could reduce the expression to:

```c
return sqrt(x * x + y * y);
```

No tuple allocation.

No GC pressure from the tuple.

No indexing overhead.

### Classify allocations by escape behavior

| Classification | Strategy |
|---|---|
| Completely local, identity unobservable | Scalar replacement |
| Fixed-size temporary with proven local lifetime | Native temporary storage where safe |
| Passed to a known non-retaining callee | Interprocedural scalar replacement |
| Escapes through return or storage | Existing heap allocation |
| Unknown escape behavior | Existing heap allocation |
| Shared across fibers | Existing runtime-managed allocation |

Start with scalar replacement. It avoids introducing general-purpose stack-resident GC objects.

### Important benchmark caveat

The current [binary-trees.ben](bench/benchmarksgame/binary-trees.ben) explicitly requires building the complete tree and retaining its allocation workload.

Eliminating the entire tree would invalidate that benchmark comparison.

For `binary-trees`, I would instead investigate:

- Specialized fixed-size allocation.
- Faster initialization.
- Proven-safe write-barrier elimination.
- Allocation locality.
- Reduced recursive call overhead.

Similarly, a tuple used as a persistent hash-table key generally escapes. We should not assume that all temporary-looking containers are eliminable.

---

# 13. What I would implement first

I would organize this as a sequence of independently measurable changes.

| Phase | Work | Primary target |
|---|---|---|
| 0 | Establish baseline and qualify existing native-hotpaths changes | All relevant workloads |
| 1 | Bytecode SSA value identities and def-use analysis | All native workloads |
| 2 | Interprocedural function and effect summaries | Whole-program analysis |
| 3 | Typed-vector and constructor provenance | `nbody-tvec`, `fannkuch-tvec` |
| 4 | Guard hoisting and nested-loop scalarization | `nbody`, `fannkuch`, `spectralnorm` |
| 5 | Direct closure calls and explicit captured-state access | `fasta`, closure benchmarks |
| 6 | Shared unboxed internal calling conventions | `tak`, `takr`, `fib`, numeric kernels |
| 7 | Escape analysis and scalar replacement | Allocation-heavy workloads |
| 8 | Profile-guided specialization budgets | Entire benchmark panel |
| 9 | Cached cross-module summaries and selective code import | Large applications |

### Phase 1 should initially produce no different executable code

The first implementation should be diagnostic.

For every function, report:

```text
function: advance

bytecode instructions: ...
distinct SSA values: ...
resolved calls: ...
unresolved calls: ...
typed vector receivers: ...
redundant kind checks: ...
provable index bounds: ...
captured immutable bindings: ...
captured mutable bindings: ...
potentially escaping allocations: ...
native specialization blockers: ...
```

Then we will know precisely where information is being lost.

This prevents us from spending weeks implementing an optimization that existing infrastructure already handles or that does not address the actual bottleneck.

## 14. Proposed implementation modules

I would keep this modular and implement most of the analysis in Bender itself, consistent with the existing compiler tooling.

```text
tools/
  wpo/
    driver.ben
    cfg.ben
    ssa.ben
    def-use.ben
    bindings.ben
    summaries.ben
    effects.ben
    call-targets.ben
    representations.ben
    constants.ben
    ranges.ben
    escape.ben
    closures.ben
    specialization.ben
    profitability.ben
    verify.ben
    report.ben
```

Only the parts that genuinely require runtime or compiler integration should require new C code.

Initially, the optimizer would feed verified information into existing emitters:

```text
                  Whole-program facts
                           │
          ┌────────────────┼────────────────┐
          │                │                │
    native-spec      native-loop-strip   native-call-edge
          │                │                │
          └────────────────┼────────────────┘
                           │
                    Existing backends
```

This should also make the analysis reusable by a future JIT.

## 15. Should we switch entirely to LLVM?

I would **not switch the default backend yet**.

LLVM cannot automatically recover all of Bender's semantics from generic runtime calls.

For example:

```c
Bender z = bender_generic_add(x, y);
```

LLVM may have very limited knowledge of:

- Whether `x` and `y` are numbers.
- Whether the operation allocates.
- Whether it can invoke user code.
- Whether it can signal an error.
- Whether it can change VM state.

If Bender first establishes that both values are suitable unboxed doubles, it can generate:

```c
double z = x + y;
```

Clang already knows how to optimize that expression very effectively.

LLVM becomes especially useful once Bender has exposed sufficiently clean native operations.

My preferred responsibilities would be:

| Bender optimizer | Clang/LLVM |
|---|---|
| Language semantics | Register allocation |
| Function identity | Instruction selection |
| Closure analysis | Machine-level scheduling |
| Type and representation inference | SIMD vectorization |
| Escape analysis | Low-level dead-code elimination |
| Runtime guards | Target-specific optimizations |
| Fiber and GC correctness | Machine-code generation |
| Specialization selection | Machine-level inlining decisions |

We could additionally evaluate Clang ThinLTO on generated C and runtime code after improving semantic lowering.

That is a relatively independent experiment.

---

# 16. How we should validate the optimization

Every optimization should initially be independently switchable and default-off.

Proposed modes:

```bash
bender --native program.ben

bender --native --wpo program.ben

bender --native --wpo-report program.ben
```

These are proposed options, not current commands.

For each implementation stage, measure:

- Wall-clock time.
- Retired instructions.
- CPU cycles.
- Interpreter dispatches.
- Native continuation refusals.
- Allocated bytes.
- GC time.
- Guard failures.
- Native executable text size.
- Compilation time.
- Peak compilation memory.

Correctness gates should include:

- Full `make test`.
- Clojure compatibility tests.
- Existing native parity tests.
- Bytecode verifier tests.
- Forced deoptimization at every supported exit.
- GC stress.
- Interrupt and fiber resumption tests.
- Dynamic rebinding tests.
- Closure aliasing and shared-state tests.
- Exact benchmark output validation.
- Byte-identical existing generated outputs when disabled.

Performance qualification should use the existing benchmark infrastructure, with verified Natalie or ClojureNative comparisons where applicable, alongside C, Rust, SBCL and Chez.

The ratios quoted by the other agent are useful hypotheses for prioritization. I have not independently reproduced them against the newly merged `master`, so I would avoid promising specific speedups yet.

---

# 17. The architectural synthesis

I would borrow different ideas from each compiler:

| Compiler | Technique to borrow |
|---|---|
| **Stalin** | Whole-program value-flow analysis, representation specialization, closure elimination |
| **SBCL** | Early semantic optimization and delayed machine representation selection |
| **LLVM** | SSA, function summaries, ThinLTO, machine-level optimization |
| **HotSpot** | Guarded specialization and precise deoptimization |
| **Julia** | Interprocedural type inference and specialized internal calling conventions |
| **MLton** | Whole-program representation analysis and selective monomorphization |

Bender is in a particularly good position because it already has a portable execution engine, an AOT compiler, native executors, bytecode verification and multiple experimental lowering mechanisms.

The missing piece is a shared analysis layer that connects these capabilities.

**My recommendation is to make Bender's next major compiler project an analysis-only SSA and whole-program inference layer, retaining the existing bytecode as the execution and recovery format.**

That preserves the SBCL-inspired decision to lower late, gains Stalin-style visibility across functions, controls code growth through shared specializations, and preserves dynamic semantics through checked execution boundaries.

No compiler changes have been made as part of this investigation. This is my proposed architecture and implementation plan.