# Performance recovery snapshot — 2026-12-15

The branch names, open tasks and verification results in this directory
belong to the recorded revisions. Before applying a patch, compare it with
the current checkout and check the [architecture](../architecture.md)
and [build instructions](../building.md). These records preserve recovery
paths for earlier work.

AI-authored handoff under the owner's priorities. Start with the [task tree](../../todos.md).
The implementation baseline for comparisons is `baa58271b7b4913d5a6a3ed4ff1856ff05a7e54a`.
The offline tooling through `8fc2d4aed` descends from the recovery notes
at `ff4ce38ef`. The columns-free compiler candidate `583e03b40` contains
the same probes plus S1/S2 and P7. A candidate merge is not a master merge.
The first engineering task is [G1 5.6](gc.md#56).
Performance parity with Julia/SBCL, then C/Rust, is still a goal.

| Work | Read first | First unresolved decision |
|---|---|---|
| [GC and spawn](gc.md) | 128-task headroom stabilized churn near 28 MiB | Check producer majors with compact handles and qualify heap-owned spawn state. |
| [Goose](goose.md) | C6 landed through `6547d9879`; native N-body records reached 30.64G instructions | Reduce record Merkle trees and LRU costs; qualify the reviewed shape repairs before expanding deopt. |
| [Static analysis and idioms](analysis.md) | S1/S2 with Tier A through `820cc570e` | Qualify standalone bytecode oracles, operand domains and linked entry costs. |
| [Profiles and direct JIT](profiles.md) | Private P10 path validation at `4c4cfb655`, independent JIT at `a59e06431` | Measure optimized profile validation costs and repeat JIT peak-memory outliers. |
| [Native compiler](native.md) | B1 ABI, B2 resume rules | Require safe original-PC exits before broadening loop coverage. |
| [Measurements and backlog](followups.md) | D2 after every milestone | Recollect matched counters; reserve timing claims for an owner-confirmed quiet host. |

## Restore without the old worktrees

On the original machine the local snapshot is in
`$HOME/Bender-Recovery/2026-12-15/`. Copy the directory as a unit for
off-machine recovery. `bender.bundle` contains Git history and named task
branches; `refs.txt` records their initial tips. Follow `LATEST.md` for
the cumulative update and its additional refs. The original snapshot
alone predates the combined branches. To inspect the initial checkpoint:

```sh
save="$HOME/Bender-Recovery/2026-12-15"
(cd "$save" && shasum -a 256 -c SHA256SUMS)
git clone -b master "$save/bender.bundle" bender-restored
cd bender-restored
git bundle verify "$save/bender.bundle"
git fsck --full
git branch -r
git worktree add -b resume/gc ../bender-gc cb3c4c8da
git worktree add -b resume/analysis ../bender-analysis 5df8c4353
```

`evidence/` beside the bundle holds selected original receipts. `verify-g156/`
contains the kernel and process summaries plus build hashes at `834482ced`;
`cluster2/` the three columns gate JSON files; `c2-p10/` the earlier AOT
cost summary and `95c3af4d4` live tests; `qualification-notes/` the two
S2 suite logs. `spawn-g156/` and `c6-check/` contain focused checks only.
Treat paths embedded in these files as historical. Full pending panels
and qualification runs need fresh completion receipts at the candidate tip.

The clone's `origin` is the bundle. Branches appear under `origin/`;
short commit IDs in these notes work in either repository. In an intact
repository skip the clone and use fresh worktree names. Run `git show
<sha>:<path>` for branch-only documents. Do not depend on a `/private/tmp`
path, a previous build directory, an attached session or a running job.
Rebuild generated inputs with the tracked commands on the named revision.
The snapshot covers task refs, not private research, stashes, the untracked
conversation export or unrelated active development. Preserve those in the
original checkout. In particular, the six modified runtime files in
`/private/tmp/bender-sa` at `83d2ec789` are separate research, not part of
this task's committed state. Never use a cleanup or reset as part of restoration.

## Branch map

The paths below are original locations under `/private/tmp/`, useful only
for finding additional logs. Commit IDs take precedence over moving names.
All are separate from the integration target `master`.

| Branch | Tip to inspect | Original worktree | Disposition |
|---|---|---|---|
| `goose/g156-verify` | `834482ced` | `bender-verify-g156` | Measured GC; supersedes `74e566d9c` for qualification. |
| `goose/g156-resume` | `8e7bb75ca` | `bender-resume-g156` | Adds promotion fixtures, evidence and ASan expectation. |
| `goose/gc-mode-safe` | `02a4bcfad` | `bender-gc-mode-safe` | Race correction on `5eb227fd8`. |
| `goose/yield-resume` | `862580032` | `bender-resume-yield` | Spawn repairs after `perf/proc-spawn` at `d4e47d033`. |
| `goose/spawn-g156` | `cb3c4c8da` | `bender-spawn-g156` | Combines `5eb227fd8` and `862580032`; excludes the later race and ASan fixes. |
| `perf/gc-g1-step3a` | `a2e621240` | `bender-g1s3` | Owner attribution blocker. |
| `goose/c6-check` | `b85271481` | `bender-c6-check` | Records candidate. |
| `goose/c6-store-gc` | `e08fc7499` | `bender-c6-store-gc` | Pressured stores, missing earlier push checkpoint. |
| `goose/c6-push-gc` | `92faab2d1` | `bender-c6-push-gc` | Single-major push checks pass; additional saved-PC cases outstanding. |
| `goose/c6-saved-pc` | `e776e4943` | `bender-c6-saved-pc` | Nested light calls, inline tail capacity and multi-hop return witnesses. |
| `goose/c6-master-check` | `566376360` | `bender-c6-master-check` | Stopped at direct return-GC observation. |
| `goose/c6-return-check` | `d2c5e1222` | `bender-c6-return-check` | Multi-hop test and separate direct/trampoline return checks. |
| `goose/format-push-pressure` | `826586f02` | `bender-format-push-pressure` | Pressure, both polls, scratch reuse, failed frames, pre-poll FP and print differential. |
| `goose/g156-format-check` | `f11ab39ff` | `bender-g156-format-check` | Format repairs on `02a4bcfad` with cached GC thresholds. |
| `goose/format-master-check` | `4e330f456` | `bender-format-master-check` | Isolated format staging on `dd5673f94`, without 5.6. |
| `goose/format-staging-1645` | `f8e3986a6` | `bender-format-staging-1645` | Both full suites passed at the earlier tip; native print instructions +9.42%. |
| `goose/format-decimal-cost` | `e6fe12b99` | `bender-format-decimal-cost` | Reuse the exact signed width and shared decimal writer in private scratch. |
| `goose/format-decimal-qualify` | `e6fe12b99` | `bender-format-decimal-qualify` | Frozen optimized build; compare to `baa58271b` and `4e330f456`. |
| `cluster2/integration` | `c8c0761c5` | `bender-cluster2` | Preserved rejected columns experiment. **Do not integrate wholesale.** |
| `cluster2/qualified` | `a34e62850` | `bender-c2-qualified` | Columns-free S2, P6/P7/P9 and Goose audits. |
| `cluster2/s2-qualified` | `5df8c4353` | `bender-qualification-notes` | Selected S2 fixes integrated at `43858b2f7`; recovery checklist retained. |
| `cluster2/s1-validation` | `b8cdd9f3a` | `bender-c2-s1` | Integrated at `583e03b40`. |
| `cluster2/merge-qualified` | `583e03b40` | `bender-merge-qualified` | S1/S2, P6/P7/P9 and Goose #8/#12 evidence. |
| `cluster2/analysis-integration` | `6a87539be` | `bender-analysis-integration` | Same code as `583e03b40` on the offline merge; differs only in recovery notes and checklist. |
| `cluster2/s1-writer` | `75e8dd963` | `bender-s1-writer` | Rejected: stale singleton after a captured write. |
| `cluster2/s1-cell-guard` | `18ed91bec` | `bender-s1-cell-guard` | Rejected: mixed captured callbacks still give false singletons. |
| `cluster2/s1-cell-top` | `73b2a1474` | `bender-s1-cell-top` | Widen writable captures; ordinary uncaptured joins still fail. |
| `cluster2/s1-callable-joins` | `2f6115629` | `bender-s1-callable-joins` | Rejected: fixes lookup and overload alternatives but misses indirect redefinition and rest inputs. |
| `cluster2/s1-open-inputs` | `7714aba76` | `bender-s1-open-inputs` | Widen known reflective images and seed implicit arguments. |
| `cluster2/s1-reflection-precision` | `3870b04cd` | `bender-s1-reflection-precision` | Rejected: `import*` can replace a macro outside the passive-read proof. |
| `cluster2/s1-cli-scope` | `6d117e3d1` | `bender-s1-cli-scope` | Position-tagged expansion records and conservative unresolved user macro handling. |
| `cluster2/s1-master-check` | `91c245a11` | `bender-s1-master-check` | Earlier CLI changes and regenerated entry masks. |
| `cluster2/s1-syntax-check` | `04c4f5b70` | `bender-s1-syntax-check` | NUL heads corrected; still misclassifies shadowed declaration macros. |
| `cluster2/s1-shadowed-defn` | `8185b346a` | `bender-s1-shadowed-defn` | Stock declaration macro identity and positive and negative controls. |
| `cluster2/goose9-p4` | `fd87bf2c5` | `bender-c2-deopt` | Unsafe shape inference; follow-up in `bender-ta-shape-lifetime`. |
| `cluster2/tier-a-shape-lifetime` | `b3b05cfc6` | `bender-ta-shape-lifetime` | Focused repair on `fd87bf2c5`; independent recheck and full gates pending. |
| `cluster2/p10-sampling` | `95c3af4d4` | `bender-c2-p10` | Private diagnostic on `f2c720ef0`; no production bypass. |
| `cluster2/tier-a-qualification` | `0460f3036` | `bender-tier-a-qualification` | Rejected: truncation and duplicate C declarations. |
| `cluster2/tier-a-store-proof` | `3c0ee3a31` | `bender-tier-a-store-proof` | Constructor PC remapping, CFG store proof and missing-slot correction. |
| `cluster2/tier-a-golden` | `20067073a` | `bender-tier-a-golden` | Remove literals from rejected candidates; 40 diagnostic differences remain. |
| `cluster2/tier-a-samples` | `2b1570b71` | `bender-tier-a-samples` | Standalone sample fixtures and result printer follow-up. |
| `cluster2/boxed-install` | `d2654d271` | `bender-boxed-install` | Keep the current closure on failed VM-owned fallback registration. |
| `cluster2/boxed-registry` | `455b738da` | `bender-boxed-registry` | Rejected: missing late publication and standalone ordering regression. |
| `cluster2/boxed-publish` | `d4c002847` | `bender-boxed-publish` | Publish selected callable at definition; preserve standalone registration order. |
| `cluster2/boxed-authority` | `b3f44d6e6` | `bender-boxed-authority` | Bind generated operations directly and publish selected dispatch metadata. |
| `cluster2/boxed-descriptors` | `f151d4084` | `bender-boxed-descriptors` | Plain hinted descriptors and imported installer-name collision. |
| `cluster2/boxed-site-publication` | `6c0fa3646` | `bender-boxed-site` | Includes `cluster2/boxed-site` at `52c184d5a`; check declaration location and retain the original on refusal. |
| `cluster2/boxed-int-domain` | `e64a91eae` | `bender-boxed-int-domain` | Round each unhinted arithmetic operation in binary64. |
| `cluster2/compiler-site-check` | `40eaca856` | `bender-compiler-site-check` | S1, Tier A and site selection on `6e42db5c3`; 14 focused suites passed. |
| `cluster2/boxed-number-index` | `b81466d39` | `bender-boxed-number-index` | Guard numeric indices and round return-only double kernels. Use the element correction too. |
| `cluster2/compiler-authority-check` | `50fd07599` | `bender-compiler-authority-check` | Check each array and tuple element tag before arithmetic; undo stores on fallback. |
| `cluster2/s1-constructor-order` | `19f9d0721` | `bender-s1-constructor-order` | Match compiler dictionary order for evaluated constructors. |
| `cluster2/s1-macro-constructor` | `e2b2ad026` | `bender-s1-macro-constructor` | Preserve compiler head expansions with their positions. |
| `cluster2/tier-a-index-width` | `5500969fb` | `bender-tier-a-index-width` | Require compatible tail reads and refuse indexed raw paths through a float32 ABI. |
| `cluster2/standalone-index-oracle` | `9ce4be664` | `bender-standalone-index-oracle` | Fractional seeds, error and fixture-growth checks. |
| `cluster2/compiler-joint-qualify` | `ce6fc41b5` | `bender-compiler-joint-qualify` | Frozen before the tail and live-grid fixes. |
| `cluster2/standalone-live-grid` | `2f32c04a5` | `bender-standalone-live-grid` | Require successful native samples independently for each numeric kernel. |
| `cluster2/tier-a-tail-result` | `87bb509c7` | `bender-tier-a-tail-result` | Core and shaped tail returns, mixed float32 reentry. |
| `cluster2/s1-stateful-scope` | `ed3bd62c3` | `bender-s1-stateful-scope` | Mutable dependencies, bounded declaration scan, expansion reuse and lexical `do`. |
| `cluster2/standalone-lexical-owner` | `72644c217` | `bender-standalone-lexical-owner` | Select standalone declarations by source owner before resolving dependencies. |
| `cluster2/numeric-operand-proof` | `c52ce509a` | `bender-numeric-operand-proof` | Boxed operand proof. Scalar-only C needs the following follow-up. |
| `cluster2/numeric-standalone-guard` | `9f38cc292` | `bender-numeric-standalone-guard` | Self-contained checked conversion in scalar C99 samples. |
| `cluster2/numeric-relay-guard` | `c6901b44b` | `bender-numeric-relay-guard` | No raw `:u64` widening to a floating parameter. |
| `cluster2/standalone-declaration-id` | `464a33d8d` | `bender-standalone-declaration-id` | Record actual root operands through closure pruning. |
| `cluster2/linalg-cost-proof` | `d45824f92` | `bender-linalg-cost-proof` | Exact linked constants restore the prior masks; generic call hints stay off. |
| `cluster2/standalone-oracle-closure` | `c2b796768` | `bender-standalone-oracle-closure` | Resolve owned boxed dependencies independently of C eligibility. |
| `cluster2/compiler-oracle-qualify` | `72f871f4d` | `bender-compiler-oracle-qualify` | Superseded before testing: zero-argument helper chains were skipped. |
| `cluster2/compiler-guard-check` | `820cc570e` | `bender-compiler-guard-check` | Joint compiler; focused checks and idiomatic profile inspection. |
| `cluster2/compiler-boxed-qualify` | `820cc570e` | `bender-compiler-boxed-qualify` | Frozen checkout for optimized compiler gates. |
| `cluster2/s2-push-classes` | `7cd7c9927` | `bender-s2-push-classes` | Recover adjacent literal loads at argument pushes. |
| `cluster2/s3-copy-census` | `289084523` | `bender-s3-copy-census` | Opt-in offline census; rejects noncanonical argument vectors. |
| `cluster2/s3-i1-panel` | `67786de95` | `bender-s3-i1-panel` | S2 plus S3 and the reproducible eleven-port evidence panel. |
| `cluster2/s4-index-evidence` | `1ec70187e` | `bender-s4-index-evidence` | First tuple-bounds diagnostic on the expanded compiler branch. |
| `cluster2/s4-offline-check` | `09bed9d7d` | `bender-s4-offline-check` | Isolated S4 diagnostic, tests and documentation on `26ea16f0e`. |
| `cluster2/compiler-executor-recheck` | `4a9fc20e0` | `bender-compiler-executor-recheck` | Frozen compiler for the bounded executor rerun. |
| `cluster2/p10-auto-owner` | `c78e3bd8b` | `bender-p10-auto-owner` | Destination ownership only. |
| `cluster2/p10-reconcile` | `fc0798c6e` | `bender-p10-reconcile` | VM ownership, strip diagnostic, callback and suspended-stop fixes. |
| `cluster2/p10-effect-owner` | `0e7457b0a` | `bender-p10-effect-owner` | Workload-owned replay verdicts, worker handoffs and shared-channel observations. |
| `cluster2/p10-stack-proof` | `0979ada05` | `bender-p10-stack-proof` | Physical stack, precommit validation, closure identity and latch reservations. |
| `cluster2/p10-scheduler` | `5479e6726` | `bender-p10-scheduler` | Header retry, external suspension and scheduler refill diagnostic. |
| `cluster2/p10-observation` | `ccdb64564` | `bender-p10-observation` | Opt-in boxed dispatch, strip work counters and profile activation at return. |
| `cluster2/p10-emitted` | `33072e887` | `bender-p10-emitted` | Private compiler-emitted nested helper recording with real VM comparison. |
| `cluster2/p10-repeated-sites` | `a20c0469b` | `bender-p10-repeated-sites` | Private repeated-call observations. |
| `cluster2/p10-cache-proof` | `81e4176c9` | `bender-p10-cache-proof` | Distinct cache lines and debug refusal. |
| `cluster2/p10-master-check` | `1233314bd` | `bender-p10-master-check` | Rebuilt private trial on `6e42db5c3`; both sets of Make targets retained. |
| `cluster2/p10-compression` | `509c00914` | `bender-p10-compression` | Read-only SHA-256 compression, live ancestors and measured-arm profile and coverage checks. |
| `cluster2/p10-image-check` | `f9c6111c4` | `bender-p10-image-check` | Frozen optimized gate and same-image cost comparisons. |
| `cluster2/p10-numeric-drain` | `b7634247d` | `bender-p10-numeric-drain` | Numeric signature reuse at `f41a9310d` and a forced cache collision. |
| `cluster2/p10-numeric-check` | `b7634247d` | `bender-p10-numeric-check` | Frozen optimized comparison for the private drain. |
| `cluster2/p10-group-bind` | `1bb3d263c` | `bender-p10-group-bind` | Grouped binding with independent per-occurrence guards. |
| `cluster2/p10-schedule` | `a472dee37` | `bender-p10-schedule` | Observe read-only prefixes; the VM still owns every schedule store. |
| `cluster2/p10-branch-events` | `e4c1cc201` | `bender-p10-branch-events` | Forward branches in private numeric helpers, not yet OpenSimplex. |
| `cluster2/p10-floor-proof` | `f555a1255` | `bender-p10-floor-proof` | Private OpenSimplex proof and real short-stack and exceptional-input controls. |
| `cluster2/p10-span-cost` | `95370977f` | `bender-p10-span-cost` | Bytecode span validation cost experiment. |
| `cluster2/p10-floor-qualify` | `8b7922711` | `bender-p10-floor-qualify` | Joint private candidate. Optimized cost and full gates remain. |
| `cluster2/p10-validation-batch` | `856b8df23` | `bender-p10-validation-batch` | Skip bound-call searches at leaf owners only; both profiled controls improved at `-O0`. |
| `cluster2/p10-path-proof` | `fe57fb266` | `bender-p10-path-proof` | Remove stored leaf evidence; independently derive it at prepare and drain. |
| `cluster2/p10-local-qualify` | `fe57fb266` | `bender-p10-local-qualify` | Superseded before optimized testing by the reservation checks. |
| `cluster2/p10-path-bounds` | `b9c2265a2` | `bender-p10-path-bounds` | Reject a complete reservation that exceeds the fixed event buffer. |
| `cluster2/p10-bounds-qualify` | `4c4cfb655` | `bender-p10-bounds-qualify` | Same change on `164565163` for the optimized four-pair panels. |
| `cluster2/p10-event-span` | `d99b52a85` | `bender-p10-event-span` | Independent live walks with shared event and span bounds. |
| `goose/k5-backlog` | `f92f1dfee` | `bender-k5-backlog` | GC/spawn, race and ASan fixes plus three-arm worker backlog probe. |
| `goose/k5-worker-budget` | `7a0f89400` | `bender-k5-worker-budget` | Five rounds of seven budget arms plus busy-inbox witnesses. |
| `goose/k5-headroom` | `b6c6b5a20` | `bender-k5-headroom` | Remaining headroom, PID root fix and FIFO progress gate. |
| `goose/k5-linux-check` | `e26bcd15e` | `bender-k5-linux-check` | Linux checks on the staged K5 runtime. |
| `goose/k5-handle-layout` | `e1a3ca94a` | `bender-k5-handle-layout` | Compact handle charge and proxy lifetime. |
| `goose/k5-vm-state` | `70e4833a5` | `bender-k5-vm-state` | Same-thread VM-switch correction and regression. |
| `goose/k5-heap-handles` | `04956685d` | `bender-k5-heap-handles` | Earlier joint staging, before parked mailbox root isolation. |
| `goose/k5-registry-heap` | `bccad4275` | `bender-k5-registry-heap` | Heap-local registry and lane 0 count. |
| `goose/k5-batch-heap` | `afaad8e10` | `bender-k5-batch-heap` | Heap-local batches and PID retirement. |
| `goose/k5-batch-claims` | `42f732f8e` | `bender-k5-batch-claims` | Eager capture rollback and inline teardown. |
| `goose/k5-saved-wire-check` | `680b8cdde` | `bender-k5-saved-wire-check` | Joint modular controls. Hold after narrow GC and reentry failures; optimized control at `bender-k5-saved-wire-opt`. |
| `goose/k5-batch-reentry` | `0bc61ce14` | `bender-k5-batch-reentry` | Scoped empty-array, nested routing and closed-ctl fixes. |
| `goose/k5-pack-rollback` | `fac970888` | `bender-k5-pack-rollback` | Nested channel rollback and strict sender correction. |
| `goose/k5-rollback-check` | `e2630ca40` | `bender-k5-rollback-check` | Hold for select locking and refused-send cleanup. |
| `goose/c6-cost-audit` | `b4b042b45` | `bender-c6-cost-audit` | Mixed ABI 4/5 linkage and release assertions corrected. |
| `goose/c6-live-gates-check` | `8d4400263` | `bender-c6-live-gates-check` | Merged at `c2d212515`; use the VM fast-path corrections through `6547d9879`. |
| `goose/integrate-c6-70194` | `6547d9879` | `bender-integrate-c6-70194` | Tested C6 integration on `70194ee75`, fast-forwarded into local master. |
| `cluster2/merge-offline-facts` | `56e5d9411` | `bender-merge-offline-facts` | S2, P7, S3, installed census and paired GC runner. |
| `cluster2/s4-hoisted-bound` | `8f17bd5ea` | `bender-s4-hoisted-bound` | Tuple induction with a hoisted limit. |
| `cluster2/s5-forward-joins` | `6cbdab284` | `bender-s5-forward-joins` | Compact forward joins and pending argument checks. |
| `cluster2/s45-forward-check` | `f4ef79a8e` | `bender-s45-forward-check` | Joint five-suite diagnostic check. |
| `goose/spawn-init-fault` | `ff4dfd4b9` | `bender-spawn-init-fault` | Includes the PID exhaustion root fix and scheduler-only retention check. |
| `cluster2/direct-jit` | `e4bff5513` | `bender-c2-direct` | Earlier three-architecture tests; the two review issues below apply. |
| `cluster2/jit-recheck` | `42fcf5e40` | `bender-jit-recheck` | Linked direct capability and IA-32 subnormal refusal with ELF32 link test. |
| `cluster2/jit-combined` | `4efa1ccee` | `bender-jit-combined` | Superseded: includes rejected `75e8dd963`. |
| `cluster2/jit-dispatch-integration` | `b0dd68054` | `bender-jit-dispatch-integration` | Superseded: includes unqualified S1/S2 through `6a87539be`. |
| `cluster2/jit-runtime` | `30bc22fe7` | `bender-jit-runtime` | JIT on `1312793a5`, independent of S1/S2. Separate builds in `bender-jit-runtime-{arm,x64,vm}`. |
| `cluster2/jit-master-check` | `ff6c3c5de` | `bender-jit-master-check` | Same runtime on `ac29d8960`, delayed publication and private IA-32 logs. |
| `cluster2/jit-i386-image` | `d08aa344e` | `bender-jit-i386-image` | ELF32 target-generated AOT image tests; runtime gate pending. |
| `cluster2/jit-integration-6556` | `5e77ad90d` | `bender-jit-integration-6556` | Independent staging; verify memory and ELF32 gates before integrating. |
| `cluster2/jit-staging-1645` | `a59e06431` | `bender-jit-staging-1645` | Same direct runtime and launcher checks on `164565163`; check reverse-order LRU and ELF32 results. |
| `cluster2/jit-image-fix` | `fe11b611f` | `bender-jit-image-fix` | Literal ELF32 script delivery and automatic launcher checks. |
| `cluster2/offline-integration` | `26ea16f0e` | `bender-offline-integration` | P6/P9 tools, Goose #8/#12 audits and subsequent recovery notes; base of this update. |
| `cluster2/i2-leaf` | `0fc3ea9a9` | recreate from ref | Negative instruction result. |

## Qualification and integration

For open work without another tip, start from the current reviewed local
`master` and compare to the pinned baseline above. Inspect the actual
checkout with `git status -sb`, `git worktree list`, `git rev-parse HEAD`
and `git log --left-right --cherry-mark --oneline master...HEAD`.
Use one integration owner, disjoint worktrees and scoped commits. Announce
shared edits first. Compare patch-equivalent commits before cherry-picking.
Keep original refs. Only fast-forward a fully reviewed descendant.

From the selected checkout root, with a host C compiler, Make and Python 3:

```sh
make -j2 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 test-run-vm-inline </dev/null
make NATIVE_EXECUTORS=1 test-callgraph-golden CALLGRAPH_GOLDEN_BASE=baa58271b </dev/null
make NATIVE_EXECUTORS=1 test </dev/null
BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1 BENDER_HEAP_VERIFY=1 \
  make -k NATIVE_EXECUTORS=1 test </dev/null
```

These are gates to run, not claims of passing them. Serialize heavy jobs,
bound each with a process-group watchdog, and save logs before rerunning.
Use the immediate reviewed parent as the golden baseline for incremental
changes; the default HEAD comparison on a clean tree proves nothing about
the patch. Investigate every changed byte in the 542-case historical set.
For deliberate new emissions, isolate the intended delta, compare unchanged
paths exactly, test VM parity and document the diff. Run relevant native,
PGO, install, GCC modular/amalgamation and sanitizer gates, then [D2](followups.md#d2)
on the actual combined revision. A timeout or partial log is pending.

Independent review is required before merging new analysis/profile-driven
generation decisions or the shared deoptimization mechanism. The requested
Opus signoff remains outstanding; Sol reviews found concrete bugs but do
not discharge it. Preserve the original VM bytecode as the only IR, the
self-contained interpreter, C AOT, dynamic identity and observable behavior.
No upstream publication. At each handoff record base, resulting SHA, paths,
clean/dirty state, checks, unmatched evidence and the next decision here and
in `todos.md`. Per-ticket billing data was unavailable.
