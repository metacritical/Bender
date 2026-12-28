# Stage 1 capability review

This AI-authored review follows the user's two capability lists. It
describes the Stage 1 paths through `6e99a7deb`. The historical assessment
and recommendations remain unchanged. **Implemented** refers to the
stated Bender scope. **Partial** means some programs use the mechanism,
with the remaining boundary shown. **Open** indicates a missing general
facility even where a local counterpart exists. No rating implies parity
with SBCL or a measured speedup.

## Compiler capabilities

| Capability | Status | Execution evidence and boundary |
|---|---|---|
| Type inference | Partial | Slot SSA propagates numeric ranges and types. Unknown calls can still yield `any`. |
| Flow-sensitive refinement | Partial | Nested tests and implied immediate comparisons affect emitted branches. Equality guards narrow argument types. Backedges preserve entry constraints only. |
| Unboxed arithmetic | Partial | Numeric leaves and caller arithmetic use doubles. Dynamic operations can still require VM slots. |
| Specialized arrays | Implemented | Typed vectors have specialized access and guarded bounds paths. Ordinary mutable arrays retain tagged elements. |
| Representation selection | Partial | Conversion costs guide numeric joins in acyclic SSA. Native truth-only Boolean/number joins use a predicate bit. Mixed payloads still require fallback. |
| Native calling conventions | Partial | Numeric helpers can return predicates. Opt-in ARM64 raw recursion passes doubles between guarded peers. Other light frames remain tagged. |
| Inlining | Partial | Early SSA can inline a verified branching child at a forwarding tail call. General effects and nested calls remain unsupported there. |
| Stack allocation | Partial | Fixed storage covers selected small arrays and tuples. Escaping values need managed identity. |
| Escape analysis | Partial | Lexical summaries and local aliases can remove allocations. Unknown effects limit propagation. |
| Register allocation | Partial | Direct arithmetic uses ARM64 and SysV x86-64 linear scan. Selected ARM64 loops have stable spill locations. Portable C uses the host allocator. |
| Generational GC | Implemented | Runtime barriers and collection verification remain mandatory for optimized code. |
| Direct machine-code generation | Partial | Direct JIT regions cover selected shapes. General native AOT emits C. |
| Optimization diagnostics | Implemented | Opt-in notes identify uncertain arguments, generic dispatch, boxed results and missing guards. They describe unguarded VM facts; they do not count executions. |

## Progressive typed SSA

| Capability | Status | Execution evidence and boundary |
|---|---|---|
| Control-flow graphs | Implemented | Validated original PCs, predecessors, successors and reachability. |
| SSA construction | Implemented | Supported bytecode has versioned values, pruned joins and explicit conditional writes. |
| Interprocedural analysis | Implemented | Conservative target and effect summaries. An unresolved call stays open. |
| Escape analysis | Partial | Fresh values can be tracked through selected lexical calls; summaries alone cannot authorize removal. |
| Unboxed numeric specialization | Partial | Numeric and checked int32 operations execute in native leaves. General loops still rely on other executors. |
| Scalar replacement | Partial | Local array writes preserve order and aliases through bounded forward joins. Loops, growth and heap-reference writes fall back. |
| Direct-call specialization | Partial | Up to four captured targets at a join can use live descriptor checks alongside unresolved alternatives. |
| Recursive specialization | Partial | Guarded raw ARM64 components support 1–3 numeric arguments, up to 16 slots and 64 instructions. A root tail call returns to the VM. Arbitrary signatures and effects remain open. |
| General representation-specific SSA | Open | Storage annotations exist on verified subsets; there is no general physical SSA for all VM values. |
| Universal typed SSA lowering | Open | Early semantic lowering handles verified acyclic bodies; arbitrary effects and control flow still require bytecode. |
| Whole-program representation selection | Open | Local conversion costs and bounded call sequences do not solve global storage choices. |
| General allocation elimination | Open | Small aggregate elimination does not cover arbitrary object graphs and observable identity. |

## Verification

Use the [integration ledger](wpo-progress.md) for exact commands and
prerequisites. `test-wpo-register-c` executes generated C, `test-wpo-direct`
counts guarded calls, `test-wpo-unboxed` checks raw transfers and recovery,
and `test-wpo-scalar` compares allocation counts against disabled and forced
fallback controls. `test-wpo-evidence` captures execution profiles separately
from the timing runs. The [benchmark guide](../benchmarks.md) describes the
three unscored workload diagnostics and their comparison limits.
