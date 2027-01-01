# Stage 1 execution plan

AI-authored by OpenAI GPT-6.3 Astra under the user's direction. This is
the implementation sequence following the [capability review](wpo-stage1-coverage.md).
The [recommendation update](wpo-stage1-recommendation.md) records current
priorities and the measured reasons for them.
It leaves the original proposals and assessment intact. Stage 1 remains
the recommended compiler. Stage 2 remains experimental.

## ARM64 progress at 9b0f2b94d

Stage 1 now emits [relocatable application objects](../architecture.md#backend-support-and-ownership)
for selected ARM64 functions. The [numerical comparison](../benchmark-legacy.md#arm64-code-generation)
tests interval proofs, edge facts and recovery-aware copies with compact
instructions and NaN guard propagation. Keep these switches opt-in.
For the next comparison, track admission of nested loops, time spent
in the generated C fallback, and the cost of reconstructing live slots.
The [FASTA execution trace](../benchmark-performance.md#what-ran-in-fasta)
shows why counting emitted symbols alone misses the limiting operation.

## Starting point and success measures

At `d3f149b8a` the 14-entry census verified 56 bodies. Of 281 static
arithmetic sites, 86 had independent numeric proofs. The ordinary global
plan kept all 281 boxed. The local option selected four initialization
operations and emitted no application spans. At `3cd4b3a9e` the older
executors already ran all 5,040 calls to `count-flips` at size 7 with
one process-wide VM exit. A successful native entry alone tells us
little about the work done inside it.

Track these separately for each change:

1. **Analysis:** verified bodies, operations proved numeric, unknown input
   origins, alias and effect refusals. Keep refused bodies visible.
2. **Storage:** selected widths for loop phis, array elements, calls and
   results. Count conversions, guards and reasons for keeping boxed values.
3. **Emission:** match proof IDs to original bytecode, generated hooks and
   linked symbols. Compare actual continuing paths with the same inputs and
   safety obligations. Report static symbol sizes separately.
4. **Execution:** count selected-path hits, misses, late recoveries and
   interpreter transfers with probes. Demonstrate forced fallback and check
   all observable state. Keep timed binaries free of probes.
5. **Performance:** compare paired elapsed milliseconds, win counts, load
   warnings and small-input regressions. Preserve negative results. The
   application goals are Fannkuch 10 ≤250 ms, N-body 5M ≤400 ms and
   K-nucleotide ≤600 ms. Keep the 28-workload panel separate from the
   original 35-row goal; use the original workload set for claims against
   that goal. Initial overall target: ≤1.50× C; longer term ≤1.10×.

## Implementation sequence and gates

| Step | General compiler work | Evidence required before advancing the claim |
|---|---|---|
| 1. Keep initialized elements raw | Prove full initialization of a mutable array using the loop header, length origin, induction phi, store and all exits. Reuse the guarded signed representation and remove repeated dirty-bit tests and tagged loads after the proof. | Synthetic fills and copies, incomplete writes, wrong bounds, aliases, late refusal, and linked signed execution. Compare ordinary WPO, existing signed helper, candidate and C on unchanged Fannkuch. |
| 2. Preserve local facts through loops | Split effects at observation points. Seed numeric components from checked arguments, immutable facts and guarded element reads. Close over every incoming phi edge. Keep unknown calls boxed, with explicit materialization and invalidation where they can observe state. | A loop with an unrelated effect retains its induction and accumulator. A callback that mutates a captured cell forces revalidation. Require raw arithmetic in a repeated application body, with the linked hook executed. |
| 3. Share representation and dispatch | Give each value separate inferred type, storage and conversion records. Resolve identity and effects separately for lexical calls, builtins and array invocation. Select one checked private ABI for caller, callee and recursive components. Public and dynamic entries keep their boxed contract. | A caller loop crosses two functions and a branch join without unnecessary conversions. Inspect arguments and results, including closure owner changes, unknown targets, recursion and mixed joins. |
| 4. Extend region lifetime | Inline eligible CFGs into the caller. Hoist invariant type, shape and disjointness checks across repeated calls. Keep raw array state until a required observation or exit. Preserve ordering at every mutation, callback, poll and exception. | Demonstrate fewer checks and copies per iteration on an independent loop and N-body. Compare against ordinary WPO, which already beat the dense helper. Reject any approach requiring unbounded poll deferral or replay of a committed write. |
| 5. Reduce allocation and dispatch | Propagate interprocedural escape and lifetime summaries through closures and recursive groups. Scalar-replace eligible aggregates. Investigate temporary string slices and table calls using allocation profiles, retaining hashing, identity, GC, weak references and finalizers. | Show allocation and barrier counts with VM differentials on escaping, aliased and nonescaping programs. Measure K-nucleotide without changing the program, table or scoring rules. |
| 6. Lower through shared machine IR | Carry widths, control flow, safepoints, exact recovery PCs and root maps through portable C and the direct backends. Extend linear scan to managed calls, ABI clobbers, spill slots, parallel copies and scratch reloads. Leave host register choice to C compilers. | Compare linked ARM64 and native x86-64 continuing paths with C, SBCL and Chez. Test randomized frame and FP equivalence, interrupt/resume and forced GC. Keep translated x86 results separate. |
| 7. Qualify and publish | Use measured cost and fresh profile data for selection. Exercise VM+JIT, VM+JIT+PGO, Native+WPO and combined Native+PGO+WPO+JIT. Recheck libraries and installed tools. | Score feedback and JIT only with same-process execution evidence where required. Run clean minimal, JIT, native, golden and ordinary suites; rerun the panel and review regressions. Integrate through `wpo/integration`, local `master`, then public `master` and verify documentation deployment. |

## Architecture and dependencies

The target is **one typed SSA architecture for bytecode, portable C AOT
and the JIT**, without an LLVM dependency. Direct ARM64 and SysV x86-64
emitters share machine IR. The seven steps above order experiments.
The following dependencies govern the compiler itself:

1. Capture semantic operations before slot assignment. Preserve source
   coordinates and binding identities. Separately decode and verify the
   authoritative executable CFG, slot SSA, stack heights and poll PCs.
2. Solve types, ranges, nullability, shapes, dispatch targets, aliases,
   escapes and effects together across recursive components. Revisit
   callers when results change. Bound the number of variants per calling
   context, widen on budget exhaustion and retain a generic entry.
3. Index facts by compilation unit, function path and SSA version. Record
   provenance, assumptions, invalidators, selected representation,
   lifetime, recovery location and any materialization recipe. The
   representation query answers how a value lives; a separate call plan
   chooses direct, guarded multi-target or generic dispatch. Backends
   consume the same decisions and may reject unsupported ones.
4. Price conversions at loop joins, calls, captures and returns together.
   Recompute affected facts after inlining or scalar replacement. Verify
   every conversion, parallel copy, identity guard and side exit against
   the original executable. Before an effect, replay can start at its PC.
   After a committed effect, resume at the next unexecuted operation.
5. Lower from that verified plan into all three backends. Use shadow
   analysis and VM differentials before replacing an existing fast path.
   Cache dependency and policy fingerprints separately from observations.

### Required capabilities and completion tests

The [capability ledger](wpo-stage1-coverage.md) owns the ratings. The
six implemented rows below are continuing regression obligations.
The other 19 require broader implementation. Each test below is also
subject to the execution and timing gates above.

| SBCL-inspired capability | Status | Steps | Required evidence |
|---|---|---|---|
| Type inference | Partial | 2–3 | Infer arguments, captured values, loop-carried types and results across a recursive component. Unknown inputs widen safely. |
| Flow-sensitive refinement | Partial | 2–4 | Verify both arms, zero trips and backedges. Invalidate range, shape and identity facts on every relevant write or callback. |
| Unboxed arithmetic | Partial | 1–4 | Keep numeric, signed integer, bitwise and predicate computations raw through a real hot loop. Check overflow, signed zero, rounding and FP flags. |
| Specialized arrays | Implemented | 1–4 | Retain typed vector behavior. For ordinary arrays prove element kind, backing, bounds, aliases and publication separately. |
| Representation selection | Partial | 2–4 | Inspect per-edge conversions and costs through mixed joins, nullable values, container elements and closure cells. |
| Native calling conventions | Partial | 3, 6 | Inspect raw arguments, multiple eligible result kinds, tail calls, ABI preservation and exact boxed re-entry. |
| Inlining | Partial | 4 | Verify CFG and origin remapping across branches, loops, nested calls and exceptions. Enforce size and recursion budgets. |
| Stack allocation | Partial | 5–6 | Verify nonescaping stack objects at safepoints, including scanned references, stack limits, suspension and safe materialization. |
| Escape analysis | Partial | 3–5 | Propagate alias and lifetime summaries through callers, closures and recursion; unknown consumers retain managed identity. |
| Register allocation | Partial | 6 | Use Poletto–Sarkar linear scan with CFG liveness, precolored ABI registers, farthest-end spilling, aligned slots, scratch reloads and rewritten operands. Test high pressure across calls. |
| Generational GC | Implemented | 1–7 | Verify every new store and root map with eager collection, separate runtime barrier policies, old-to-young writes and forced recovery. |
| Direct machine-code generation | Partial | 6 | Execute linked and JIT regions on both target architectures. Check managed calls, safepoints, origins and instruction selection in disassembly. |
| Optimization diagnostics | Implemented | 1–7 | Keep notes opt-in. Identify uncertain operands, generic dispatch, boxing, missing guards, unsupported native instructions and source locations. |

| Progressive typed SSA capability | Status | Steps | Required evidence |
|---|---|---|---|
| Control-flow graphs | Implemented | 1–6 | Preserve exact successors, predecessors, reachability and original PCs through rewrites. Reject malformed edges. |
| SSA construction | Implemented | 1–4 | Preserve supported versions, conditional writes, ordered operands, simultaneous phis and loop latches. Report every refusal. |
| Interprocedural analysis | Implemented | 2–5 | Maintain conservative call and effect summaries. Distinguish known identity from a safe specialized signature. |
| Escape analysis | Partial | 3–5 | Track allocation identity and containment per SSA version through phis, stores, returns and unknown calls. |
| Unboxed numeric specialization | Partial | 1–4 | Prove or guard live inputs and preserve selected widths to loop exits and callers. Check actual raw operations in production code. |
| Scalar replacement | Partial | 5 | Replace eligible tuples, array cells and record fields across joins and loops. Reconstruct shared objects once on each required exit. |
| Direct-call specialization | Partial | 3–4 | Compare known, polymorphic and unknown targets. Recheck target identity, arity, environment and invalidation epoch. |
| Recursive specialization | Partial | 3, 6 | Specialize self and mutual recursion by bounded context. Verify frame reuse, non-tail continuations, stack exhaustion, polls and fallback. |
| General representation-specific SSA | Open | 2–4, 6 | Make representations and conversion edges explicit for every supported value, including tagged values, raw scalars, references and virtual aggregates. Reject incomplete plans. |
| Universal typed SSA lowering | Open | 4–6 | Run the same verified plan through bytecode, portable C and JIT. Match VM state at each forced exit, including roots, slots, inline frames and effects. |
| Whole-program representation selection | Open | 2–4, 7 | Solve across call graphs, recursion, closures, modules and library boundaries. Verify dependency invalidation and retain the exported ABI. |
| General allocation elimination | Open | 5–6 | Remove allocations only with lifetime and observability proofs. Test identity, exceptions, weak references, finalizers, GC debt and reification. |

### Cross-cutting work and the performance assessment

These obligations supplement the 25 ratings. They follow
[the accepted SSA recommendation](wpo-progressive-typed-ssa.md),
[the Spec work](wpo-spec-progress.md) and sections 7–10 of the
[historical assessment](wpo-performance-report.md).

- **Executable specifications and AI-generated programs (steps 2–3).**
  Start with contracts, reproducible fixtures and counterexamples. Then
  infer checks and guards, select storage and lower it, and only then
  use lifetime optimization and feedback. Label evidence as tested,
  bounded, sampled, violated or unknown. Record guarded and independently
  proved facts separately. Preserve function identity and never execute
  arbitrary contracts or macros to establish a compiler proof.
- **Specialization and incremental builds (steps 3–7).** Use bounded
  Stalin-style context specialization, Chez-style direct calls and
  Nelua-style explicit layouts where Bender can validate them. Include
  body, import, toolchain, representation policy and ABI dependencies in
  incremental checks. Reject stale profiles. Measure compile time, peak
  memory and code size as well as runtime.
- **Libraries (steps 3, 6–7).** Support no-`main` objects, static archives
  and shared libraries with explicit exports. Qualify private WPO and
  exported bodies under dynamic loading, GC and callbacks. Test headers,
  manifests and symbol visibility on macOS, Linux and Windows. Keep
  unsupported targets visible.
- **Performance work beyond scalar loops (steps 3–6).** Cover raw recursion
  on Fibonacci/Tak/Takr, exact integer and bitwise lowering, typed records
  and specialized hash tables, allocation in binary trees and JSON, safe
  stackless coroutine specialization, vectorization and data layout,
  numerical library calls and startup. For matrices separate allocation,
  conversion, dispatch and library time. For fibers verify suspension,
  cancellation, stack observability and scheduler semantics.
- **Diagnostics and profiles (all steps).** Report analyzed and specialized
  functions, direct and indirect calls, native coverage, residual boxing,
  bounds checks, helper calls, allocations removed and remaining, fallback
  reasons, GC time and linked code size. Extend feedback with distributions,
  lifetimes, representation outcomes and safepoints. Identify missing data
  explicitly. No estimate may masquerade as an execution counter.
- **Qualification (step 7).** Compare Native WPO off/on, C, SBCL and Chez
  with the same inputs and documented timing boundaries. Keep Rust, Julia,
  Go, Zig and LuaJIT in daily coverage; retain Natalie and ClojureNative as
  ordinary participants. Use deep runs for exhaustive coverage. Preserve
  unscored cells and reasons. Report pairwise and common-subset results.
  Retain separate VM, VM+JIT, VM+JIT+PGO, Native+WPO, trained Native+WPO
  and combined trained Native+WPO+JIT controls.
- **Publication (step 7).** Update README, architecture, benchmark tables
  and the public benchmark page from qualified artifacts. Verify the
  deployed revision and CSVs. Keep documentation CI independent of
  release gates. Track infrastructure, release engineering and deferred
  phases 17–22 separately.

| Matched group | First elapsed target vs C | Long-term target vs C |
|---|---:|---:|
| Warm numerical (8) | 1.10× | 1.00× |
| Extended (11) | 1.75× | 1.15× |
| Game (9) | 1.50× | 1.10× |
| Startup and parallel (5) | 1.50× | 1.15× |
| Matched Stalin ports (2) | 3.00× | 1.25× |
| All matched (35) | 1.50× | 1.10× |

## Operating rules

- Optimize program structure, never a workload name, fixed input or source
  identity. Preserve canonical programs. Compare against the fastest applicable Bender
  path as well as ordinary WPO. A slower candidate stays off.
- Keep the VM authoritative. Test signed zero, integer limits, FP status,
  exception order, GC roots, barrier policy, quantum exhaustion, fibers and
  exact resumption. Source annotations, executable specifications and
  profile observations can nominate a guard; none can replace proof.
- Keep independent flags, bounded analysis and a tested fallback. Review
  each change before integration. Serialize Make invocations across
  checkouts. Start each qualification with `make clean`, rebuild with the
  selected flags and check `build/bender -v` against the measured commit.
- Require a separate repeat and an unaffected broader panel before any
  default change. Keep a candidate experimental when the evidence is
  limited to one workload, one architecture or a noisy measurement.
