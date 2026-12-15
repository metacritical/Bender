# Resume the Bender performance work — 2026-12-15

AI-authored handoff under the owner's priorities. Start with the [task tree](../../todos.md).
The last implementation on local `master` at this checkpoint is
`baa58271b7b4913d5a6a3ed4ff1856ff05a7e54a`. The recovery commit adds
documentation only. The first engineering task is [G1 5.6](gc.md#56).
Performance parity with Julia/SBCL, then C/Rust, is still a goal.

| Work | Read first | First unresolved decision |
|---|---|---|
| [GC and spawn](gc.md) | corrected GC vs 5.5, then combined vs corrected GC | Investigate transient 200K retention and combined churn RSS; verify the first-use race fix in the combined build. |
| [Goose](goose.md) | C6 passed the native N-body target; stopped experiments and Tier-A reproducers | Verify other record rows and independently recheck both shape repairs before expanding deopt. |
| [Static analysis and idioms](analysis.md) | S1 and S2 are separate branches | Reconcile the CFA implementations and validate against live calls before consuming facts. |
| [Profiles and direct JIT](profiles.md) | P10 collector and automatic destination are siblings after `2949ca647` | Close admission and fallback gaps; use P8 to verify downstream decisions. |
| [Native compiler](native.md) | B1 ABI, B2 resume rules | Require safe original-PC exits before broadening loop coverage. |
| [Measurements and backlog](followups.md) | D2 after every milestone | Recollect matched counters; reserve timing claims for an owner-confirmed quiet host. |

## Restore without the old worktrees

On the original machine the local snapshot is in
`$HOME/Bender-Recovery/2026-12-15/`. Copy the directory as a unit for
off-machine recovery. `bender.bundle` contains Git history and named task
branches; `refs.txt` records their exact tips. Run in a new directory:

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
| `cluster2/integration` | `c8c0761c5` | `bender-cluster2` | Preserved rejected columns experiment. **Do not integrate wholesale.** |
| `cluster2/qualified` | `a34e62850` | `bender-c2-qualified` | Columns-free S2, P6/P7/P9 and Goose audits. |
| `cluster2/s2-qualified` | `5df8c4353` | `bender-qualification-notes` | Above plus selected S2 fixes and older checklist edits. Resolve `todos.md` against this handoff. |
| `cluster2/s1-validation` | `b8cdd9f3a` | `bender-c2-s1` | Independent `tools/sa-cfa.ben` changes. |
| `cluster2/goose9-p4` | `fd87bf2c5` | `bender-c2-deopt` | Unsafe shape inference; follow-up in `bender-ta-shape-lifetime`. |
| `cluster2/tier-a-shape-lifetime` | `b3b05cfc6` | `bender-ta-shape-lifetime` | Focused repair on `fd87bf2c5`; independent recheck and full gates pending. |
| `cluster2/p10-sampling` | `95c3af4d4` | `bender-c2-p10` | Private diagnostic on `f2c720ef0`; no production bypass. |
| `cluster2/p10-auto-owner` | `c78e3bd8b` | `bender-p10-auto-owner` | Destination ownership only; reconcile VM/build lists. |
| `cluster2/direct-jit` | `e4bff5513` | `bender-c2-direct` | Includes Linux runner; `bender-c2-x64` is an older Rosetta check. |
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
