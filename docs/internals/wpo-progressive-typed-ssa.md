**Yes, but type inference should be progressive.** We don't need to establish every type before constructing typed SSA. In fact, SSA makes it considerably easier to infer types, track escaping values, and establish proofs across function boundaries.

I would recommend combining typed SSA and WPO into a unified optimization architecture for Bender.

## 1. Typed SSA does not require statically typed source

Every SSA value has a type, but that type can initially be unknown or dynamic.

For example:

```clojure
(defn square [x]
  (* x x))
```

Initial SSA:

```text
%1 : Any = argument 0
%2 : Any = multiply %1 %1
return %2
```

Suppose WPO discovers these callers:

```clojure
(square 2.5)
(square 3.7)
(square 9.1)
```

It can construct a specialized version:

```text
%1 : F64 = argument 0
%2 : F64 = multiply.f64 %1 %1
return.f64 %2
```

The generic version remains available for callers whose argument types cannot be established.

This is closely aligned with Stalin-style specialization.

## 2. Types would be progressively refined

Bender could use an abstract type lattice:

```text
                    Any
                     │
       ┌─────────────┼─────────────┐
       │             │             │
     Number       Collection    Callable
       │             │             │
   ┌───┴───┐    ┌────┼────┐    ┌───┴────┐
   │       │    │    │    │    │        │
  F64    Other Array Tuple Map Closure Native
   │
 Constant(42.0)

                    Bottom
                (unreachable)
```

This is a simplified conceptual lattice. The actual implementation should support unions, constants, numeric ranges, collection shapes and callable target sets, while distinguishing semantic types from machine representations.

| Inferred type | Possible representation |
|---|---|
| `Any` | Boxed Bender value |
| `Number` | Boxed or justified numeric representation |
| `F64` | Native `double` |
| `Bool` | Native boolean |
| `Tuple<F64,F64>` | Scalar pair or boxed tuple |
| `Array<F64>` | Guarded numeric array access |
| `Closure<fn42>` | Known closure and environment |
| `Constant<42>` | Compile-time constant |
| `Bottom` | Unreachable code |

Inference begins conservatively and refines information as proofs become available.

## 3. What happens when something escapes?

**Type inference and escape analysis are separate dimensions.**

A value can escape while retaining a fully known type.

Consider:

```clojure
(defn make-point [x y]
  [x y])
```

### Case A: No escape

```clojure
(defn distance-squared [x y]
  (let [p (make-point x y)]
    (+ (* (p 0) (p 0))
       (* (p 1) (p 1)))))
```

Assuming numeric inputs and proven call targets, WPO can inline `make-point`, eliminate the tuple and generate:

```c
double distance_squared(double x, double y) {
    return x * x + y * y;
}
```

No heap allocation. No tuple indexing. No boxing inside the specialized computation.

### Case B: Escapes to a known caller

```clojure
(defn get-point [x y]
  (make-point x y))
```

The tuple escapes `make-point`, but WPO can continue tracking it through `get-point`.

If every relevant consumer can be specialized, the compiler could potentially use an internal aggregate return representation:

```c
typedef struct {
    double x;
    double y;
} Point;
```

Materialization into a real Bender tuple happens wherever observable semantics require it.

### Case C: Escapes to unknown code

```clojure
(defn publish-point [callback x y]
  (callback (make-point x y)))
```

If `callback` cannot be resolved, the compiler must assume it might retain the tuple or observe its identity.

It creates a proper GC-managed tuple before invoking the callback.

The compiler can still optimize numeric computations leading up to that boundary.

### Escape classification

| Escape status | Optimization opportunity |
|---|---|
| No escape | Scalar replacement |
| Local escape | Local representation optimization |
| Known caller | Interprocedural scalar replacement |
| Known closure | Environment specialization |
| Unknown callback | Materialize boxed object |
| Global storage | Preserve heap representation |
| Fiber suspension | Preserve live values and GC visibility |
| Unknown | Conservative representation |

Escape does not automatically invalidate type knowledge. It primarily constrains representation, lifetime, aliasing and allocation elimination.

## 4. What happens when there is no proof?

Bender should support four optimization strategies.

| Evidence | Strategy |
|---|---|
| Statically proven | Direct specialized execution |
| Proven after a runtime guard | Guarded specialization |
| PGO suggests a likely type | Speculative specialization with guards |
| Insufficient information | Generic execution |

For example:

```clojure
(defn add [x y]
  (+ x y))
```

If profiling indicates predominantly numeric calls, generate something conceptually equivalent to:

```c
Bender add(Bender x, Bender y) {
    if (is_number(x) && is_number(y)) {
        return wrap_number(
            unwrap_number(x) + unwrap_number(y)
        );
    }

    return generic_add(x, y);
}
```

If the caller already proves both inputs are compatible doubles, it can call a specialized implementation directly:

```c
double add_f64(double x, double y) {
    return x + y;
}
```

**PGO determines which specialization is worth generating. Proofs and guards determine whether it is safe to execute.**

## 5. Should WPO happen simultaneously with typed SSA?

**Yes. This is the architecture I would recommend.**

SSA should be the common representation over which WPO operates. Local SSA construction happens as functions are compiled, while whole-program analysis operates across those functions once sufficient program information is available.

```text
                  Source code
                       │
                       ▼
              Reader / Macro expansion
                       │
                       ▼
              Semantic resolution
                       │
                       ▼
              Initial typed SSA
              (Any types allowed)
                       │
                       ▼
            Local type inference
                       │
                       ▼
        ┌─────────────────────────────┐
        │       Whole-program SSA     │
        │                             │
        │  Call graph                 │◄──── PGO
        │  Type propagation           │
        │  Constant propagation       │
        │  Escape analysis            │
        │  Alias analysis             │
        │  Effect analysis            │
        │  Closure analysis           │
        │  Specialization             │
        │  Inlining                   │
        │  Scalar replacement         │
        │  Dead code elimination      │
        │                             │
        │     Iterate to fixpoint     │
        └─────────────────────────────┘
                       │
                       ▼
           Representation selection
                       │
                       ▼
                Optimized SSA
                       │
         ┌─────────────┼─────────────┐
         ▼             ▼             ▼
      Bytecode      Native C        JIT
         │             │             │
         ▼             ▼             ▼
         VM         Clang/GCC    Machine code
```

These analyses reinforce each other.

For example:

1. Type inference identifies a known closure.
2. Call graph analysis resolves its target.
3. Inlining exposes a temporary tuple.
4. Escape analysis establishes that the tuple never escapes.
5. Scalar replacement eliminates the allocation.
6. Constant propagation simplifies the remaining arithmetic.
7. Dead code elimination removes unused operations.
8. Type inference refines the resulting values further.

This is why a strictly linear, single-pass optimization pipeline leaves opportunities behind.

## 6. Each SSA value should carry multiple kinds of information

This is where I would borrow ideas from Stalin, LLVM, Julia and modern speculative JITs.

Conceptually:

```text
SSA Value %42
────────────────────────────────
Semantic type:    Number
Representation:   F64
Constant:         Unknown
Range:            [0, 1000]
Nullable:         No
Escape:           None
Aliases:          None
Origin:           Function argument
Proof:            Dominating guard
Source location:  math.ben:42
Recovery PC:      128
```

For an aggregate:

```text
SSA Value %73
────────────────────────────────
Semantic type:    Tuple
Shape:            [F64, F64]
Length:           2
Mutable:          No
Escape:           None
Identity observed: No
Representation:   Scalar pair
Allocation:       Eliminated
Recovery:         Materialize tuple
```

Most of this information can reside in separate analysis tables indexed by SSA value ID, keeping the core IR compact.

## 7. How this relates to Stalin

Stalin's particularly valuable idea is **polyvariant analysis**: analyzing the same function under different calling contexts.

Consider:

```clojure
(defn twice [f x]
  (f (f x)))
```

Called as:

```clojure
(twice square 3.0)
(twice inc 10)
(twice unknown-function value)
```

Bender could generate:

```text
twice$known_square$f64
twice$known_inc$number
twice$generic
```

The first specialization could become:

```c
double twice_square(double x) {
    double t = x * x;
    return t * t;
}
```

The generic version retains ordinary dynamic dispatch.

We would bound specialization using the budgets introduced in Phase 8 to prevent uncontrolled compilation time and binary growth.

## 8. Would this improve compilation speed?

Potentially, especially given what we have discovered during Phase 8.5.

| Current architecture | Proposed architecture |
|---|---|
| Reconstruct SSA from bytecode | Construct SSA during compilation |
| Recover lexical relationships | Preserve lexical relationships |
| Rediscover value provenance | Retain semantic provenance |
| Repeated whole-program scans | Dependency-driven worklists |
| Analyze generated C text | Transform structured IR |
| Recompute analysis on rebuild | Cache validated function summaries |
| Separate backend optimizations | Share backend-independent optimizations |

However, typed SSA itself does not guarantee faster compilation. Context-sensitive inference can become extremely expensive without bounded specialization, dependency tracking, compact data structures and incremental analysis.

Our recent scalability findings make these requirements particularly important.

## 9. How I would introduce this into our roadmap

I would preserve the existing WPO implementation and progressively migrate it.

| Phase | Work |
|---|---|
| 8.5 | Complete compiler scalability improvements |
| 9 | Incremental compilation and dependency-aware caching |
| 10 | Closed-world optimization research |
| **11** | **Early semantic IR and typed SSA construction** |
| **12** | **Unified interprocedural type and escape inference** |
| **13** | **SSA optimization passes and specialization** |
| **14** | **SSA-to-bytecode lowering** |
| **15** | **Direct SSA-to-portable-C lowering** |
| **16** | **Shared SSA infrastructure for JIT and AOT** |

Initially, the new SSA pipeline could run in shadow mode alongside the existing compiler. We would compare its conclusions and generated behavior before allowing it to replace any production path.

The existing bytecode would continue serving as the correctness reference and fallback.

## My recommendation

Bender should ultimately have **one typed SSA optimization architecture with three execution backends**, supporting:

- Fully dynamic source code.
- Optional type annotations.
- Progressive type inference.
- Stalin-style whole-program specialization.
- Escape and alias analysis.
- Guarded speculative optimization.
- Incremental compilation.
- Profile-guided recompilation.
- Portable C generation without an LLVM dependency.
- VM and native execution with precise recovery.

The key principle is that **dynamic typing should remain a language feature without imposing unnecessary dynamic operations on every execution path.** Wherever the compiler can establish sufficient evidence, it should specialize. Wherever it cannot, Bender should retain its existing dynamic semantics.
