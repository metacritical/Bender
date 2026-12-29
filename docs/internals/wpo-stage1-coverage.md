# Stage 1 capability review

This AI-authored review follows the user's two capability lists. It
tracks Stage 1 implementation separately from the historical assessment. The assessment
and recommendations remain unchanged. **Implemented** refers to the
stated Bender scope. **Partial** means some programs use the mechanism,
with the remaining boundary shown. **Open** indicates a missing general
facility even where a local counterpart exists. No rating implies parity
with SBCL or a measured speedup.

## Acceptance criteria for the shared pipeline

The user set this implementation order. Each stage should feed the next
through shared analyses, with benchmark workloads used for qualification:

1. Capture semantic SSA, including loops and backedges, at original compilation.
2. Solve whole-program types, effects, escapes and aliases to a fixed point.
3. Choose storage across joins and calls, with explicit conversions and ABI constraints.
4. Inline CFGs with effect checks and recovery information.
5. Use interprocedural lifetimes for stack placement and allocation elimination.
6. Lower to machine IR with CFG liveness, register assignment and spilling.
7. Share typed lowering and recovery across ARM64, x86-64 and portable C.

Before promoting a capability, identify the general pass and its supported
program structures, show production integration, verify correctness and
fallback, demonstrate actual execution, and measure representative workloads.
Record planning, emitted code, execution counts and elapsed time separately.
An isolated test or benchmark improvement cannot establish completeness.

## Compiler capabilities

| Capability | Status | Execution evidence and boundary |
|---|---|---|
| Type inference | Partial | Fresh semantic batches propagate arguments and results through verified recursive call edges. Unknown calls and externally visible entries can still yield `any`. |
| Flow-sensitive refinement | Partial | Slot SSA intersects incoming path facts, refines finite ranges and preserves unchanged versions through backedges. Redefinitions invalidate dependent tests. Native coverage varies by consumer. |
| Unboxed arithmetic | Partial | Numeric leaves and caller arithmetic use doubles. Dynamic operations can still require VM slots. |
| Specialized arrays | Implemented | Typed vectors have specialized access and guarded bounds paths. Ordinary mutable arrays retain tagged elements. |
| Representation selection | Partial | Per-function minimum cuts price conversions on individual phi edges including latches. Native truth-only Boolean/number joins use a predicate bit. Mixed payloads still require fallback. |
| Native calling conventions | Partial | Numeric helpers can return predicates. Opt-in ARM64 raw recursion passes doubles between guarded peers. Other light frames remain tagged. |
| Inlining | Partial | The shared inliner remaps cyclic CFGs and loop metadata. Live execution covers verified arithmetic and loop children at a forwarding tail call. The machine C variant keeps separate bodies and can use validated child VM branch counts. General effects and nested calls remain unsupported there. |
| Stack allocation | Partial | Fixed storage covers selected small arrays and tuples. Escaping values need managed identity. |
| Escape analysis | Partial | Lexical summaries and local aliases can remove allocations. Backward argument demand proves when a closed callee does not observe a pair operand in semantic SSA. Open entries and unknown effects limit propagation. |
| Register allocation | Partial | Direct arithmetic uses ARM64 and SysV x86-64 linear scan. The shared allocator drives live AArch64 scalar leaves and opt-in standalone loops, including spills and phi transfers. The optional read-only poll view avoids callback clobbers. Machine calls with scanned roots remain open. Portable C uses the host allocator. |
| Generational GC | Implemented | Runtime barriers and collection verification remain mandatory for optimized code. |
| Direct machine-code generation | Partial | Direct JIT regions cover selected shapes. The standalone AArch64 tier emits guarded assembly for scalar leaves and call-free loops. General native AOT emits C. |
| Optimization diagnostics | Implemented | Opt-in notes identify uncertain arguments, generic dispatch, boxed results and missing guards. They describe unguarded VM facts; they do not count executions. |

## Progressive typed SSA

| Capability | Status | Execution evidence and boundary |
|---|---|---|
| Control-flow graphs | Implemented | Validated original PCs, predecessors, successors and reachability. |
| SSA construction | Implemented | Supported bytecode has versioned values, pruned joins and explicit conditional writes. |
| Interprocedural analysis | Implemented | Conservative target and effect summaries. An unresolved call stays open. |
| Escape analysis | Partial | Fresh values can be tracked through selected lexical calls; summaries alone cannot authorize removal. |
| Unboxed numeric specialization | Partial | Numeric and checked int32 operations execute in native leaves. The standalone physical loop subset handles guarded binary64 arithmetic with verified backedge polls. General loops still rely on other executors. |
| Scalar replacement | Partial | Local array writes preserve order and aliases through bounded forward joins. An opt-in loop pass handles one preheader numeric array with fixed indices and materializes aliases at interruption. Growth and heap-reference writes fall back. The semantic optimizer replaces immutable pairs at verified dead call arguments, with differential oracle checks and original-bytecode fallback; this cross-call case has no live native execution at `78eac37bd`. |
| Direct-call specialization | Partial | Up to four captured targets at a join can use live descriptor checks alongside unresolved alternatives. |
| Recursive specialization | Partial | Guarded raw ARM64 components support 1–3 numeric arguments, up to 16 slots and 64 instructions. A root tail call returns to the VM. Arbitrary signatures and effects remain open. |
| General representation-specific SSA | Open | Storage annotations exist on verified subsets; there is no general physical SSA for all VM values. |
| Universal typed SSA lowering | Open | Boxed lowering supports cyclic scalar CFGs with parallel copies. General effectful control flow and native recovery remain incomplete. |
| Whole-program representation selection | Open | Guarded standalone scalar loops and AArch64 leaves use the batch planner. A forwarding caller and callee execute with a separately planned child ABI. General executable cross-function cuts and cross-unit placement remain open. |
| General allocation elimination | Open | Small aggregate elimination does not cover arbitrary object graphs and observable identity. |

The 13 compiler ratings remain three Implemented and ten Partial. The
12 progressive SSA ratings remain three Implemented, five Partial and
four Open.

## Verification

Use the [integration ledger](wpo-progress.md) for exact commands and
prerequisites. `test-wpo-register-c` executes generated C, `test-wpo-direct`
counts guarded calls, `test-wpo-unboxed` checks raw transfers and recovery,
and `test-wpo-scalar` compares allocation counts against disabled and forced
fallback controls. `test-wpo-evidence` captures execution profiles separately
from the timing runs. The [benchmark guide](../benchmarks.md) describes the
three unscored workload diagnostics and their comparison limits.

The AI-authored profile and machine checks below run individually from a
checkout with a local C compiler and Python 3. Machine execution requires a
supported Clang target, matching runtime headers and native executors.
The physical checks require little-endian AArch64 with NaN-boxed values
on macOS or Linux, and require hits under stock guards for both loop
polling modes. The separate lifetime suite compares the semantic
rewrite with the original VM result and checks intentional native refusal.

```sh
make -j4 NATIVE_EXECUTORS=1 all
make NATIVE_EXECUTORS=1 test-wpo-machine-c
make NATIVE_EXECUTORS=1 test-wpo-physical-arm64
build/bender --no-jit test/suite-wpo-lifetime-arguments.ben
make NATIVE_EXECUTORS=1 test-native-index-tail
make NATIVE_EXECUTORS=1 test-wpo-profile-v2
make NATIVE_EXECUTORS=1 test-wpo-inline-feedback
make NATIVE_EXECUTORS=1 test-wpo-read-feedback
make NATIVE_EXECUTORS=1 test-wpo-loop-array
make NATIVE_EXECUTORS=1 test-wpo-feedback
make NATIVE_EXECUTORS=1 test-wpo-pgo-cycle
make NATIVE_EXECUTORS=1 test-wpo-sites ARGS="--all --extended"
```

The last command checks original-PC counts against the work profile.
`BENDER_WPO_SITES=1` requests generated events at build time. Use the same
setting with `BENDER_NO_PROFILE=1 ./app --work-profile work.json` at run
time for `work.json.sites.json`. The table holds 16,384 rows with a probe
limit of 32. Check `dropped` and `truncated` before interpreting a result.
Labels count visits before guards; retired instructions and VM dispatches
are separate events. Allocation totals include the entire VM, including
the allocations that preceded counter setup.
