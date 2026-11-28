# GC verifier failure triage (HEAD 6333a15bb)

AI-authored triage note. An orchestrating agent found four groups of failures
while gating another change and delegated this analysis to an agent. The
agent built scratch copies (`git archive`) of HEAD, of `6025f386a` (the parent
of the five recent GC commits) and of each of those commits. It also built an
instrumented verifier, an AddressSanitizer build and a `NATIVE_EXECUTORS=1`
build. No repository source was changed.

## Summary

| # | Failure | Class | Root cause | User-visible risk | Proposed fix | Priority |
|---|---|---|---|---|---|---|
| 1 | `young unmarked via struct-value / struct-key / tuple-elem / array-elem / fiber-env` in suite-gc-barrier-pages, -env-queue, -minor, -owner0-barrier, -proc-chain-depth, -verify-large-holder, suite-proc | **false positive** (verifier mode) | The failures occur only with `BENDER_GC_VERIFY_OLD_HOLDERS=1`, the opt-in conservative mode that `5a40757ad` kept. That mode checks every *old* holder, reachable or not, and the holders it reports are garbage. Most are malloc-path large structs and tuples (>512 B, no slab page, so "old from birth"). The rest are arrays on aged pages and, in suite-proc, a dead fiber on an old mixed page. The non-destructive re-mark found 27,687 reports across 39 GC, proc, fiber, ev, lane and marsh suites, and none of their holders was live. Plain `BENDER_GC_VERIFY=1` passes everything. (`BENDER_VERIFY_OLD_HOLDERS`, the other spelling, is not read anywhere, so it is a no-op.) | None. A minor frees young objects that only garbage refers to. ASan (default, arena-poisoned, arena + verify) is clean on all 7 suites plus 3 related ones. | Make the mode precise: when it reports, re-mark from all roots in the same epoch with pruning off, and abort only if a reported holder becomes reachable (sketch below). Separately, stop child interpreters inheriting the flag (`env -u BENDER_GC_VERIFY_OLD_HOLDERS`), because suite-gc-verify-large-holder asserts exactly what the mode cannot satisfy. | low (verifier hygiene) |
| 2 | `test/suite-gc-proc-minor-no-candidates.sh`: `c_fiber() == base + 1` (test-gc-proc-minor-no-candidates.c:177) | **stale test harness** | The test compiles with `-DBENDER_NATIVE_EXECUTORS` but links `build/libbender.a`. (a) On a default library `BENDER_GC_WORK_TICK` is `(void)0` (gc_internal.h:318-322), so `work_gc_fiber_minor` never moves and A3 cannot pass. (b) Worse, `BenderVM` has `int native_possible` under `#ifdef BENDER_NATIVE_EXECUTORS` (state.h:190) ahead of `fiber`, `gc_alloc_ctx` and `sweep_pending`. The test therefore reads and writes `bender_vm` at shifted offsets, so `alloc_owned` never attributes to the fixture. It passes against a `make NATIVE_EXECUTORS=1` library and when compiled with the amalgamation (`-include build/c/bender.c`) on a default tree. No make target runs it. | None (test only). The ABI mismatch is undefined behavior inside the test binary. | Build the test as one translation unit with the amalgamation and `-DBENDER_NATIVE_EXECUTORS`, as `test-capture-analysis` does (Makefile ~613-622). Or have the .sh refuse with an explicit "needs NATIVE_EXECUTORS=1 library" message after probing the build mode. Then wire it into a make target. | medium (silent UB test, unrun) |
| 3 | `test/suite-gc-scoped-stale-stamp.sh` under `BENDER_GC_SCOPED_MODE=global`: `++b_tries < 100000` (test-gc-scoped-stale-stamp.c:159) | **stale test** | In global mode `bender_collect_fiber_minor` always delegates to `bender_collect_minor` and sets `bender_fiber_minor_last_kind = 0` (gc_collect_scoped.c:234-238). The inner loop `for (j = 0; j < k;)` advances `j` only on `last_kind == 2`, so it spins until the guard assert. The test (`31c09607c`, 2026-11-09 10:46) is three hours older than the global mode (`21a2667c2`, 13:47) and never knew about it. Default and `full` modes pass. | None. The stale-stamp hazard the test guards cannot arise in global mode, where no scoped sweep exists. | Skip when `bender_gc_scoped_mode() == BENDER_GC_SCOPED_GLOBAL`. Alternatively, after the first A minor, exit 0 with "no scoped minors in this mode" when `last_kind != 2`, or bound the inner loop by attempts and treat "no scoped work" as a skip. | low |
| 4 | suite-gc-profile-scoped `< 200 us` (and the 5K→10K flatness ratio) under `BENDER_HEAP_VERIFY=1` | **stale test (timing under a debug mode)** | `bender_heap_verify` is O(world): it walks every listed object across all fiber lists. It runs at the end of the narrow proc sweep (`bender_sweep_proc_owned`, gc_sweep_heaps.c:472-478), which is inside the `:cm-ms-work` window the suite times. The child inherits `BENDER_HEAP_VERIFY` (suite line 59 unsets only `BENDER_LANES`). Measured: 218 µs at 5K procs, 443 µs at 10K (×2.03), so the cost is linear in live procs and comes from the verifier, not from the profile-table regression the suite guards. | None. | Add `-u BENDER_HEAP_VERIFY -u BENDER_GC_VERIFY -u BENDER_GC_VERIFY_OLD_HOLDERS` to the child `env` (the suite is a cost guard, not a correctness probe), or skip the timing asserts when the parent sees `BENDER_HEAP_VERIFY`. | low |

**No failure in this set is a real barrier or remembered-set bug, and no
minor collection frees a live object.** No memory-corrupting bug was found.

## Method for failure 1

The verifier (`bender_gc_verify_minor`, gc_verify.c:98) walks every listed
object after minor marking. By default it checks only holders that are
stamped (or disabled). It also checks unstamped *old* holders when
`check_old` is set, either because the minor pruned an array
(`bender_gc_minor_pruned > 0`) or because `BENDER_GC_VERIFY_OLD_HOLDERS=1`
(gc_verify.c:117). The code comment above that line already says the
conservative path "can report garbage".

To decide each report independently, the agent instrumented the scratch
verifier (patch in the appendix). For each report it records the holder
(type, stamp, slab or large, page age, owner, mixed) and the young referent.
When the walk ends with a report, it **continues marking in the same epoch**
with `gc_minor_phase = 0` from `bender_mark_roots()` plus the current fiber.
That extends the minor's own marking, which already included the scoped
extras (own fiber, xfb bucket, shallow ev mark, deferred drain), with
everything reachable from the global roots, unpruned. A holder still
unstamped afterwards is unreachable from the union of both root sets: it is
garbage. With `TRI_NOABORT=1` a run whose reports are all garbage continues,
which is safe because the extra marking only retains more.

An earlier version of the instrumentation started a *fresh* epoch with
`bender_clear_all_reachable_bits`. It missed the scoped-only roots and,
under no-abort, perturbed later collections. That produced spurious
"stamped young array with unmarked element" reports. The same-epoch version
eliminated them. They were artifacts of the instrumentation, not of the
runtime.

Results:

| Suite (first report) | Holder → young | Holder identity |
|---|---|---|
| barrier-pages, env-queue, minor | LARGE struct (owner 0) → young **function** on a mixed owner-0 page, `struct-value` | the `dofile`/`run-context` options struct (keys `chunks env source on-parse-error on-compile-error on-status`, boot.ben ~3421-3457), dropped after the file ran; its callbacks are young closures |
| owner0-barrier | LARGE struct → young **tuple** (owner 1), `struct-value`, in the scoped (fullroots) verifier | a dropped test result struct (`t-sweep-owner junk mode corrupted v-old …`) |
| proc-chain-depth | LARGE struct → young keyword, `struct-key` | a dropped `proc/lanes-stats` result (47 keys: `procs-spawned major-max-ms …`); the exact case `5a40757ad` describes |
| verify-large-holder | LARGE struct → young keyword, `struct-key` | the suite's own deliberately dropped large holders (`dropped0..`); this suite exists to assert they are *not* reported, which the mode contradicts by construction |
| suite-proc | slab **fiber** (page age 2, owner 0, mixed) → young **table** owned by fiber 649, `fiber-env`, in a scoped minor of fiber 666 | a dead proc fiber whose env table is young |

The whole set ran with `TRI_NOABORT=1`: 39 suites (`suite-gc*`, `suite-proc*`,
`suite-process*`, `suite-fiber*`, `suite-ev*`, `suite-lanes*`, `suite-marsh*`).
Every suite exited 0, with 27,687 confirmed reports and **0 live holders**.
Holder mix: 47,138 large structs, 4,240 large tuples, 2,430 slab arrays (page
age 2, unreachable) and 1 fiber (counts over all report lines). `pruned` was 0
in every report, which matches the generational skip being inert
(docs/internals/gc-generational-minor-skip-design.md). The default
(non-OLD_HOLDERS) verifier is therefore already precise on this code base.

### Why garbage holders with freed referents are harmless here

A minor frees young blocks that only garbage refers to. The old garbage
holder stays listed until the next major, which does not traverse it (it is
unreachable) and then frees it. The struct, tuple and array deinit paths do
not read their elements, and fiber deinit (gc_sweep.c:103-) touches
`ev_state`, channel registrations and its heap lists, never `env`. The
verifier does not inspect abstract types. A future abstract whose
finalizer *reads* a referent would be the one shape where an old garbage
holder could touch a slot freed by a minor; none of the reported holders is
such a type.

### ASan

The HEAD build used `-O1 -g -fsanitize=address -mllvm -asan-stack=0` (the
`tools/asan-arena.sh` recipe). It ran the 7 suites plus
suite-gc-strict-slot-reuse, -queued-fiber-mark and -shallow-mark-order, in
three modes: default, `BENDER_GC_ARENA=1` (slab poisoning of free slots) and
arena + `BENDER_GC_VERIFY=1`. All 30 runs exited 0 with no ASan report. No
crashing or corrupting repro could be built, because no edge of a *live*
holder is missed.

## History and the recent commits

| Failure | Since | Cause in history | Recent commit involvement |
|---|---|---|---|
| 1 | `5a40757ad` (2026-11-09) made the default verifier precise and kept the old check behind `BENDER_GC_VERIFY_OLD_HOLDERS`; with that flag set, the old false positives have existed since then. At `6025f386a` env-queue, minor, owner0-barrier, proc-chain-depth and verify-large-holder already fail the same way. | the mode itself | **suite-gc-barrier-pages** was added by `8a69eed96` (it fails at that commit under OLD_HOLDERS, the same `run-context` struct). **suite-proc** begins failing at **`9038e2fb7`** (bisected: `3c5b8de50` and `8a69eed96` pass three of three; `9038e2fb7` and `7b2708b18` fail three of three). The fix changed recycled-slot placement for strict procs, so a dead proc fiber now sits on an old mixed page and enters the old-holder check. The holder is still garbage: a layout change, not a correctness regression. `3c5b8de50`, `7b2708b18` and `7dd86e0fb` add no failure. |
| 2 | test added in `f82d06426` (2026-10-28); `native_possible` (state.h) predates it (`0178fd1f3`, 2026-10-21) | it has always required a `NATIVE_EXECUTORS=1` library, as its own header comment says; it fails on a default library at `6025f386a` too | none |
| 3 | `21a2667c2` (2026-11-09) introduced `BENDER_GC_SCOPED_MODE=global` after the test (`31c09607c`) was written | test premise | none; fails identically at `6025f386a` |
| 4 | the heap verifier has run after owned sweeps since P3.5b Slice A; the suite (`8f9a7feb7`, `0c1cbd5f6`, `0f07dfb3c`) never accounted for it | debug-mode cost inside a timed window | none |

## Proposed fixes in detail

1. **Verifier (gc_verify.c).** Replace the `check_old` fallback's
   hard abort with a confirmation pass. On a report from an *unstamped*
   holder, record it. After the walk, set `gc_minor_phase = 0` and call
   `bender_mark_roots()` (plus the collecting fiber) in the same epoch.
   Abort only if a recorded holder is now stamped. For a *stamped* holder,
   keep the immediate abort, which is the real missed-edge signal.
   Marking more is safe for the following sweep. This makes the
   `pruned > 0` path precise as well, which matters if the minor skip is
   ever made active (see the generational-skip design's barrier-bypass
   inventory). Add a C or Bender test that a dropped large struct is not
   reported under `BENDER_GC_VERIFY_OLD_HOLDERS=1`.
2. **Suite env hygiene.** Child launch lines that already unset
   `BENDER_GC_VERIFY` (suite-gc-proc-chain-depth.ben:60,
   -verify-large-holder.ben:58, -queued-fiber-mark.ben:99,
   -deep-compile-overflow.ben:83) should also unset
   `BENDER_GC_VERIFY_OLD_HOLDERS`. suite-gc-profile-scoped.ben:59 should
   unset `BENDER_HEAP_VERIFY` and the verifier flags.
3. **test-gc-proc-minor-no-candidates.** Compile against the amalgamation
   (`-DBENDER_NATIVE_EXECUTORS -include build/c/bender.c`, verified passing
   on a default tree) or a dedicated `NATIVE_EXECUTORS=1` archive, and add a
   make target. Never link a `-DBENDER_NATIVE_EXECUTORS` test object
   against a library built without it: `BenderVM` layout differs.
4. **test-gc-scoped-stale-stamp.** Skip in global mode; bound the inner
   loop by attempts with a clear message instead of an assert.

## Appendix: triage instrumentation (scratch only, not committed)

Applied to `src/core/gc_verify.c` in a scratch copy. `TRI_LOG=<file>`
collects reports from child interpreters whose stderr the suites discard;
`TRI_NOABORT=1` continues when every report's holder is garbage.

```c
/* before bender_gc_verify_young_marked */
static BenderGCObject *tri_holder;             /* set to m at the top of each holder visit */
static BenderGCObject *tri_h[8192], *tri_y[8192]; static const char *tri_l[8192]; static int tri_n;
/* in the report branch: print holder type/stamp/page(age, owner, mixed) or LARGE,
 * referent type/page, bender_gc_minor_pruned; record (holder, young, label). */

/* end of bender_gc_verify_minor */
if (bad) {
    int saved_minor = bender_vm.gc_minor_phase;
    bender_vm.gc_minor_phase = 0;               /* no pruning */
    depth = BENDER_RECURSION_GUARD;
    bender_vm.gc_mark_phase = 1;
    bender_mark_roots();                        /* same epoch: union with the minor's marks */
    if (bender_vm.fiber) bender_mark(bender_wrap_fiber(bender_vm.fiber));
    bender_drain_env_queue();
    bender_vm.gc_mark_phase = 0;
    bender_vm.gc_minor_phase = saved_minor;
    int real = 0;
    for (int i = 0; i < tri_n; i++)
        if (bender_gc_reachable(tri_h[i])) real = 1;   /* REAL missed edge */
    tri_n = 0;
    if (!real && getenv("TRI_NOABORT")) return 0;
}
```
