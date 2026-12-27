# Stalin-inspired extensions to Bender WPO

AI-authored assessment of the Gemini recommendations supplied by the user.
This supplements the [original proposal](wpo-plan.md). Track execution in the
[ledger](wpo-progress.md). All entries below are planned experiments unless
explicitly marked complete. Retain the portable C backend.

## Evidence and limits

Stalin 0.11's `stalin.1` (upstream checkout `3512824660`, lines 173–203,
236 onward, 447 onward and 532 onward) describes closed compilation, recursive
union types, per-expression representations, lifetime analysis, closure
optimization and configurable analysis precision and runtime safety. It does
not establish that unlimited cloning, unchecked arithmetic or a new frontend
are necessary. Generated C from either compiler can use a modern C compiler.

The [historical screen](../../bench/results/native-hotpaths-67ab761df/README.md)
reported 2.327× C elapsed time across nine Game workloads. All timing attempts
were load-flagged. FASTA's 64.82× ratio counts retired instructions; its
elapsed ratio was 7.126×. Neither is a comparison with Stalin. Treat 1–1.5× C
elapsed time on selected numeric kernels as a hypothesis to test per workload.

## Additions to the existing phases

- [ ] **2 — effects.** Preserve unresolved calls, implicit callbacks, upvalue
  writes, suspension and observable failures. Propagate unknown effects through
  recursive groups. Require negative tests for indirect calls. No diagnostic
  summary alone licenses a transformation.
- [ ] **3 — facts before slot allocation.** Capture lexical binding IDs,
  constructor origins, capture owners, mutation and field provenance during
  the existing resolved compilation, without running macros twice. Map facts
  back to final bytecode; reject drift. Measure what is lost on captured
  FASTA and nbody-tvec parents. Consider a separate typed expression IR only
  if recorded facts and SSA demonstrably cannot express a profitable case.
- [ ] **4 — loops.** Prove bounds, overflow freedom and non-overlap separately.
  Use C `restrict` only for a verified access contract covering all aliases and
  lifetimes. Test overlapping views, callback invalidation and zero trips.
  Inspect vectorization diagnostics and machine code. Preserve strict FP,
  error order, polling and original-PC recovery; compare NaN payloads, signed
  zeros, infinities and forced exits against the VM.
- [ ] **5 — closures.** Erase storage for proven singletons internally while
  preserving argument evaluation and observable identity. Distinguish a known
  function body from a unique closure instance. Try explicit environment
  parameters, shared mutable cells, guarded finite-target calls and direct
  higher-order reductions. Test shared versus independent generators,
  rebinding, callback errors, lazy versus eager behavior and exact FASTA output.
- [ ] **6 — private C calls.** Compare boxed calls with shared typed helpers,
  small struct returns and out-parameters. Inspect actual ABI spills. A compact
  union needs a disjoint sentinel or explicit tag; test every limit and nil.
  Remove frame traffic only with verified recovery and root obligations.
- [ ] **7 — allocation.** Extend scalar replacement across proven non-retaining
  calls. Trial bounded scratch storage for pointer-free temporaries. Keep
  escaping objects under the normal GC unless a separately reviewed allocator
  proves tracing, lifetime, barriers, identity and reclamation. Preserve every
  required tree allocation in binary-trees. Test forced GC, aliases and yields.
- [ ] **8 — bounded context sensitivity.** Compare one shared body with
  call-site-specific variants selected from prior-run profiles. Vary budgets
  for code bytes, compile time and recursive groups. Merge equivalent bodies
  and outline cold paths. Require the ledger's cross-build retraining test.
- [ ] **9 — reuse.** Cache parameterized summaries with dependency and settings
  validation. Test invalidation after changing a callee, capture layout,
  compiler options or profile. Compare clean and incremental builds.

## Phase 10 research gate: sealed compilation

Start with one sealed module and a manifest of imports, exports, bindings and
permitted effects. A candidate `--closed-world` option is a proposal only.
Demonstrate that all possible writers and code-loading paths are accounted for,
including aliases, runtime imports, `eval`, FFI and callbacks. Reject an
unverifiable seal with a diagnostic. Ordinary native compilation retains
guards and fallback. Compare the same program with and without sealing; require
proof that eliminated guards were actually on the hot path.

Sealing does not imply single-fiber execution, relaxed scheduling, unchecked
access, or fast math. Keep those policy choices independent. No global
`-ffast-math`, removal of GC roots, skipped polls or unchecked memory accesses
are authorized by this plan. A future relaxed numeric or cooperative scheduling
experiment requires a separate user decision, documented semantics and separate
results. Never score a relaxed result as strict parity.

### Sealed reduction experiment

The AI-authored Phase 10 prototype accepts one standalone module with
stock core bindings, no imports and no external entry points. Use a native
build with a host C compiler. From the checkout:

```sh
make all
./build/bender --aot test/fixtures/wpo-sealed-guard.ben --native --no-auto-pgo --closed-world -o build/sealed
./build/sealed
make test-wpo-sealed-aot
./build/bender test/suite-wpo-seal.ben
./build/bender test/suite-wpo-sealed-guard.ben
```

The last suite compiles a C probe on macOS and Linux. It instruments the
specific comparison guard and exercises an interrupt and an invalid resume.
The CLI regression checks that the same guard disappears in the emitted C
and that both ordinary and sealed images execute the native function.

The source verifier admits numeric leaves, single-accumulator reductions,
binary arithmetic, conditionals with both branches checked, direct calls to
earlier leaves and optional trailing prints. It rejects unrecognized forms
before evaluation. Analysis and image generation read one immutable snapshot.
The emitter matches each binding by source, unique name and arity. Only a
boxed reduction with a separate bytecode proof can omit the loop counter's
number check: initialization must establish a nonnegative number, and the
only other write must add a positive immediate in place. Resumption after
initialization checks the invariant or returns to the VM at the incoming PC.
The external limit retains its guard. A valid seal can yield no optimization.

The source seal selects candidates. The proof is local and does not establish
that arbitrary cross-module assumptions are safe. The prototype excludes
incremental reuse, partitioning and PGO. It provides no sandbox for untrusted
code and makes no elapsed-time claim.

## Measurement gate

Use isolated, alternating runs with identical inputs and validated outputs;
report elapsed time, instructions, dispatch and guard counts, allocation,
compile time, peak memory and executable text size. Compare baseline, static
WPO and trained WPO on held-out inputs. Keep GPU and parallel results separate.
Use the [Stalin adapter](../../bench/stalin/README.md) to inventory 47 cases;
score only matched implementations with an actual verified Stalin executable.
Report compiler flags and safety settings. Missing ports, unavailable compilers,
timeouts and incorrect outputs remain visible and unscored. Retain the project's
Natalie or ClojureNative verification requirement for benchmark publication.
