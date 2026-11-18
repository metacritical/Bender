# Native efficiency roadmap: results and remaining gaps

AI-authored implementation, tests and studies under the user's direction. This closes the scoped Phases 4–10 execution, not the overarching efficiency gap. No old timing protocol was rerun, no default changed, and no new Bender–SBCL speed ratio is attributed to these phases.

## Integrated milestones

| Phase | Checkpoint and decision |
|---|---|
| 4: residual call work | [`b7dba11e`](native-call-residual-results.md): larger light/rich callers with the same emitted public control still take 7.879×/6.946× as long with private packets. Each completed packet replays 15 full matcher/verifier pairs, despite fewer VM dispatches. Direct no-packet control is 1.609× slower when private mode is enabled; not a subtractable marginal packet cost. |
| 5: proof reuse | [`c884e53c`](native-proof-reuse-results.md): 15 → 1 full verifier calls per successful packet by reusing only an immutable registered instruction proof. Exact live structure, debug maps and all observable state stay fresh. Elapsed falls 15.7%/14.2% **within** the private route; no new public comparison or rationale for enabling it. |
| 6: larger scalar region | [`4f2a5326`](native-scalar-tail-results.md): raw state stays resident through a bounded pure suffix. Linked symbols grow. One marginal linear elapsed result (0.949×, [0.887, 0.996]), branch inconclusive (1.000×, [0.897, 1.122]). No general elapsed gain. |
| 7: exact-frame inlining | [`683005b8`](native-exact-leaf-inline-decision.md): defer. Removing the generated `_raw` helper alone is not inlining the real executor. Post-frame arithmetic embedding would require a stronger callback/retirement ownership contract and fresh evidence of value. |
| 8: specialized data access | [`84432ac3`](native-tuple-read-results.md): same-coverage native tuple fold: **36.3%** lower elapsed for 64 elements, **52.6%** lower for 4,096. Process instructions are 0.652×/0.487×. Exact-source, read-only boxed tuple with checks on element type and exact poll/fallback; not a claim about mutable arrays, unboxed storage or fewer allocations. |
| 9: lazy frames | [Decision](native-lazy-frame-decision.md): no-go for the present private tiny-call candidate. Cost is not isolated, and real GC/finalizer, stack/closure, debugger, trace/profile and suspended-fiber observers all depend on the existing contract. No prototype or contract relaxation. |
| 10: integration | Keep successful bounded experiments and negative evidence, leave researched switches default-off, and audit rather than reinterpret historical cross-runtime observations. |

The strongest new result comes from admitting a whole read-only data-and-arithmetic region with a single justified receiver/range guard, not from making a few doubles cross an expensive call boundary. It is a result for one nine-word fold and two sizes, not a throughput estimate for ordinary arrays or applications.

## Frozen cross-runtime evidence that remains valid

Ratios below are **Bender / SBCL elapsed** paired geometric means within each original protocol, not ratios of displayed medians. The experiments have distinct code paths, inputs and boundaries. Do not chain a Phase 5/6/8 ratio onto any of these or compare their PMU with hot-loop instruction counts.

| Frozen study and path | Workload-specific Bender/SBCL elapsed |
|---|---|
| [Original six matched numeric kernels, Bender frame-native](bender-sbcl-comparative-study.md) | Linear reduction **3.75×**, nested **4.15×**, branch **3.84×**, harmonic division **5.38×**, rational-helper calls **2.04×**, Mandelbrot grid **3.18×**. Controlled kernels, not complete Benchmarks Game applications. |
| [Weighted reduction, explicit resident descriptor](bender-sbcl-weighted-results.md) | **2.029×**, with inclusive process instructions ~30.24 vs 7.02 per iteration after normalization. The frozen artifact is an explicit-descriptor witness, not evidence that normal generation activated that specialization in that study. |
| [Verified scalar-CFG full calls](scalar-sbcl-results.md) | Weighted branch **2.322×**, extra arithmetic **2.771×**, copies **2.338×**, opaque caller root **2.641×**. Actual normal-source residency, not an isolated arithmetic-body comparison. |

The frozen studies match numeric inputs, relevant binary64 types, ordered computations and exact result/checksum bits on selected finite cases. SBCL's compiled functions use the declared type and optimization policy, including `speed 3`, `safety 3` and the stated `notinline` constraints where applicable; these are not unchecked integer shortcuts. Semantics still differ in what machine work the runtimes must do: Bender retains explicit polls at taken backedges, real VM frames and materialization, while SBCL's inspected steady loops have no equivalent per-edge poll. Full-call wrappers, result boxing, FP trap policy, clocks and startup are not identical. Process PMU includes startup and warmup, and static machine ranges contain cold paths. None of the comparisons proves equal interruption, allocation or FP exception behavior.

There is no matched SBCL measurement for the new tuple fold. Substituting an unboxed `double-float` array for the boxed immutable Bender tuple would change the representation being measured. A future comparison should first use a boxed/general representation with equivalent bounds, mutation, error and allocation semantics, with a separate, explicitly labelled specialized-storage arm if desired.

## Integration checks and next priorities

- Latest native tests: **33,539/33,539** assertions across 159 suites, zero skips. Latest disabled golden: **492** cases byte-identical. Phase 5 private matrices passed with reuse off and on; Phase 6 and Phase 8 each passed all seven focused exact-state configurations. Retained runs disclose test-only corrections and the known sanitizer custom-stack warning.
- Offline phase audits reproduced the retained pair summaries (54, 54, 36 and 36 warm/retained children, respectively). Final archive integrity audit verified **2,678** inventory entries across seven evidence stores, and nine additional frozen weighted-provenance input hashes. No historical workload was relaunched. Retained absolute scratch paths document provenance; archive inventories use relative paths and can be checked after checkout.
- Retain C and original bytecode. No JIT, new IR, ignored poll, omitted real frame, relaxed FP or changed type representation. Production rollout of the tuple fold would require broader source coverage, shape stability across compiler changes, representation and mutation review, and additional workloads. Other residual targets are no-packet dispatch/TLS overhead, bounds proofs for more than one safe shape, and allocation/effect-heavy code; none is a finished optimization here.

No scoped phase claims current-build SBCL parity, nor does the roadmap completion mean arbitrary native calls, mutable arrays, allocation elision or lazy frames are solved.
