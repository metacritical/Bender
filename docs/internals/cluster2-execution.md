# Cluster 2 execution plan

AI-authored plan, 2026-12-15. The owner assigned S1–S9, P3–P10 and
I1–I3 to this track starting at local master `4e2d7eb36`, then authorized
Goose #9 here as well. Use the
[static analysis](static-analysis-handoff.md) and [PGO](pgo-handoff.md)
handoffs for technical constraints. This assignment supersedes their
older branch and deopt ownership notes.

The Goose coordinator owns every other Goose item and process-spawn
performance, and will update `todos.md` for the split with Step 5.6.
Cluster 2 owns whole-program escape and closure analysis (S5/S6) in
`tools/sa-*`; Goose #11/#12 are local passes. Check merged work before
starting either pair and reuse existing facts where their scope permits.
Request an independent read-only Opus review for the shared deopt
mechanism and each new analysis/profile-driven code generation change.

## First parallel work, then sequential gates

1. **I1:** review the eleven ports from `263e4e944` against the imperative
   sources. Verify each output using the extended manifest, at check and
   bench sizes, VM and native. Fail on missing evidence. Keep input,
   algorithm, numeric order and result demand comparable; flag exceptions.
   Save instruction and peak RSS pairs and native refusal reasons. Recheck
   the largest gaps on the current compiler before choosing I2 targets.
2. **S1/S2:** distinguish a possible runtime class from a legal native ABI
   value. Test typed vectors, nil unions, mutation, captures, redefinition
   and unknown calls against observed VM values. First changes are diagnostic
   only: no broadened admission. Check that emitted code stays identical.
3. **P8:** isolate cache and replay per extended entry. Require matching
   output, two accepted observations and actual trained installation on the
   third build before timing. Test missing, stale and cross-entry evidence.
   Keep hard no-JIT cold, collection, offline build and trained runs separate.
4. **P10:** measure prefix weighting and periodic sampling independently.
   Test nested helper calls, rollback, exits, throws, parking and GC at
   original PCs before changing recorder admission. Compare downstream
   choices and quantify every difference. Target +10–15% collection cost
   versus profiling off across eleven workloads, including SHA and noise.

## Compiler sequence

5. **P7/P4 and Goose #9:** define one versioned facts interface for AOT and JIT. Keep
   static may-sets, observed candidates and live guarded facts distinct.
   Coordinate with Goose before editing shared files. Cluster 2 owns the
   shared deopt mechanism and its destination-passing consumer. Start the
   Tier-A exit audit in parallel with I1. Distinguish rollback to a boxed
   call from resumption after committed effects. Specify original PC,
   rooted live values, committed effects,
   guard failure and poll resume. Prove a forced exit at every supported
   boundary matches the VM without duplicate effects or skipped interrupts.
   For #9, first prove fresh result identity, alias safety and correct
   allocation/GC timing on one array-return chain. Force failures before
   and after nested writes. Refuse any path with incomplete recovery proof.
   Measure escaped allocations, native coverage, instructions and peak RSS
   against the boxed path; require independent review before enabling it.
6. **I2/S1–S3/P5:** rank idioms by measured cost and refusal reason.
   Start with one guarded call or counted range, measure, then expand to
   budgeted variants, closure inlining, destructuring and pipeline fusion.
   Preserve fallback, identity, redefinition, evaluation order and laziness.
   Reject wins from doing less work or changing the port to imperative code.
7. **S4–S9:** ranges and integer overflow; escape/lifetime; closure captures;
   effects; alias/mutation; interprocedural constants and dead code. For each,
   land a conservative diagnostic and counterexamples before a separately
   reviewed consumer. Coordinate shared local analyses with Goose.
8. **P6/P3/P9:** reuse verified training for optional Clang PGO with a clean
   unsupported-tool fallback. Validate JIT profile identity, read/update
   and merge behavior with explicit no-JIT and offline controls. Track SBCL
   throughout; qualify Stalin only if available. **I3** follows demonstrated
   I2 parity, one file at a time with golden and compile-cost gates.

## Integration

Workers commit only scoped changes on separate branches. The Cluster 2
integration owner serializes heavy jobs and integrates to local master only.
Announce shared paths before editing or merging. Send the coordinating
session base/tip, changed decisions, counterexamples and measurements for
independent different-model review before merging any new facts-to-code
path. Keep unreviewed candidates on named branches.

Track fixtures, runners and rerun commands in Git. Run focused suites,
`make test < /dev/null`, callgraph goldens, VM inline and GCC compile checks.
Compare retired instructions and peak RSS against the same base for the
idiomatic and imperative ports, eight micro rows and extra matrix loop,
VM and native. Require non-negative net merit and investigate any row
over 3% worse. Run both language panels at milestones. Reserve wall-time
claims for an owner-confirmed quiet host. Clear generated benchmark builds,
retain receipts, and update `todos.md` with merged commits only.
