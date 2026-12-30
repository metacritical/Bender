# Stage 1 execution plan

AI-authored by OpenAI GPT-6.3 Astra under the user's direction. This is
the implementation sequence following the [capability review](wpo-stage1-coverage.md).
It leaves the original proposals and assessment intact. Stage 1 remains
the recommended compiler. Stage 2 remains experimental.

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

## Operating rules

- Optimize program structure, never a workload name, fixed input or source
  identity. Preserve canonical programs. Use the existing same-host Spinel
  measurements for context. Compare against the fastest applicable Bender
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
