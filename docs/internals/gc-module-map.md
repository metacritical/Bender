# Garbage collector module map

AI-authored note for the agent-implemented split of the former 5,193-line
`src/core/gc.c` (branch `agent/split-gc-5815b147`, based on master 5815b147).
The user directed the split under the AGENTS.md "Code organization" rule (aim
for 500 lines or fewer per file, 1,000 at most). It follows the method of the
bytecode and compiler splits (`docs/internals/bytecode-module-map.md`,
`docs/internals/compiler-module-map.md`). The code moved verbatim, and the
original code keeps its authorship and license header. No behavior, ABI or
exported symbol changed.

| File | Lines | Contents |
|---|---:|---|
| `src/core/gc.c` | 226 | the lazily attached GC policy, the pressure hint, the phase 1.1 collection epoch, the stamp log, and `bender_gc_epoch_next` |
| `src/core/gc_internal.h` | 494 | private interface between these modules (see Linkage), the slab storage types, the shared macros |
| `src/core/gc_mark.c` | 688 | `bender_mark` and its recursion budget, the per-type markers, the bunch markers, the iterative closure-environment work list and its drain, funcdef and function marking, compiler root marking, the fiber marker and the shallow fiber mark |
| `src/core/gc_sweep.c` | 453 | abstract finalizers, `bender_deinit_block`, the liveref check, `bender_sweep_list` with its generational and owner filters, the quarantine drain and its cap, `bender_sweep` |
| `src/core/gc_slab.c` | 351 | the size-class lookup, the owner-bucket teardown, the arena switch, the per-VM slab state, the page allocator, the page directory, the hot page-for-pointer probe, the G1c lane pages |
| `src/core/gc_stack.c` | 284 | the fiber stack pool over the lane pages, the dispatch to the window tier, and the pool and window accounting check |
| `src/core/gc_owner.c` | 232 | object age and owning-fiber queries, the P-lanes code-cache pinning family, the arena statistics, `bender_gc_page_info`, the pinning test hook |
| `src/core/gc_alloc.c` | 356 | `bender_slab_alloc` with its bump, shy and recycled routes, `bender_gc_release`, a dying fiber's cursors, page teardown, the old-list merge |
| `src/core/gc_trim.c` | 210 | the G1b trim mode, the freelist purge, the trim pass and its check, the major reset |
| `src/core/gc_sweep_heaps.c` | 483 | the weak-drop walk, the stale reachable-bit clear, the per-kind sweep driver, the page-table and heap verifiers, the parked-fiber drain, the global and owned sweeps |
| `src/core/gc_census.c` | 213 | the per-owner page-count introspection table, census insertion and swap removal, the scoped-immunity query, `bender_gc_touch`, the minor reachability gate |
| `src/core/gc_barrier.c` | 394 | the generational write barrier and its owner-bucket append, the remembered-set cap, `bender_gcalloc` |
| `src/core/gc_roots.c` | 144 | scratch teardown and lookup, the deferred-value drain, `bender_mark_roots` |
| `src/core/gc_verify.c` | 209 | the young-edge verifier and the minor verifier (development only, env-gated) |
| `src/core/gc_collect_scoped.c` | 676 | the cross-fiber remembered set's owner buckets, the per-fiber minor reset and no-candidate short circuits, the scoped-mode switch, the retire lists, `bender_collect_fiber_minor`, the per-proc shared roots, the proc verifier, `bender_collect_process` |
| `src/core/gc_collect.c` | 296 | the per-lane probe clock, the probed entry points, the major-census log, `bender_collect`, the minor and full collect bodies |
| `src/core/gc_teardown.c` | 373 | the root array and identity comparison, the shadow roots, unrooting, the census splice, the process-exit finalizers, `bender_clear_memory`, the GC suspend primitives |
| `src/core/gc_scratch.c` | 118 | the scratch memory API |
| `src/core/gc_alloc_fast.h` | 163 | C4 (AI-authored, added after the split): `bender_gcalloc_fast`, the inline bump fast path for small objects on a fiber's own nursery cursor, and `bender_gcalloc_inline`, which the array, tuple and table constructors call; everything it declines goes to `bender_gcalloc_slow` in `gc_barrier.c`. Listed after `gc_internal.h` in the amalgamation headers |

| `src/core/gc_stats.c` | 165 | AI-authored, added after the split: collection counts and times per kind, the pause histogram, promoted bytes and the `gcstats` core function (header `gc_stats.h`) |
| `src/core/gc_minor_reclaim.c` | 239 | AI-authored, added after the split: the weak-container registry and the minor weak clear, immediate release in minor sweeps, the minor page trim pacing, and promotion pacing (header `gc_minor_reclaim.h`); see [gc-promotion-policy.md](gc-promotion-policy.md) |
| `src/core/gc_stack_shrink.c` | 137 | AI-authored, added after the split: the parked value-stack shrink at the end of each major; see [fiber-stack-shrink.md](fiber-stack-shrink.md) |
| `src/core/gc_stack_window.c` | 283 | AI-authored, added after the split: 1 MiB value-stack windows, the large tier of `gc_stack.c` (header `gc_stack_window.h`); see [fiber-stack-shrink.md](fiber-stack-shrink.md) |

The later modules are appended at the very end of the amalgamation source
list, so no earlier code moves.

`gc_mark.c` (688) and `gc_collect_scoped.c` (676) are above the 500-line
preference and well under the 1,000-line ceiling. Each is one cohesive family:
marking, and the scoped/per-owner collections. The compiler split kept two
modules above the preference for the same reason (`specials_def.c`,
`specials_ctlcond.c`). The totals are larger than a plain line shuffle because
every module carries the project license header, the AI-authored module note
and its own include block.

## Linkage

Two macros in `gc_internal.h` carry the split, both modelled on
`BENDERC_PRIVATE`:

- `BENDERGC_PRIVATE` is `static` under `BENDER_AMALG` and empty otherwise.
  Every helper this header declares was `static` before the split. In the
  amalgamation — one translation unit, which builds the shipped runtime — it
  stays `static`, so the generated code and its layout are unchanged. Compiled
  file by file (the bootstrap compiler, meson, `BENDER_NO_AMALG`) it gets
  external linkage, so the split modules can call each other.
- `BENDERGC_EXTERN` is the companion for file-scope variables: `static` under
  the amalgamation, so the one definition the owning module keeps serves the
  whole unit; `extern` otherwise, so the definition lives in exactly one
  object.

The variables that had to be shared this way are the four debug switch slots,
`bender_gc_minor_pruned`, `depth` (the mark recursion budget), the
`BENDER_GC_COUNT` counters, `bender_gc_epoch`, `bender_stamp_log_depth`, the
four closure-environment work-list fields and `bender_gc_pin_flipped_pages`.

The shared macros are the epoch stamp and reachability pair (moved verbatim,
`bender_gc_stamp` included as a header-local `static inline`, the same
treatment the bytecode split gave its bitset helpers), the
`BENDER_ROOT_TRACE_ON` / `BENDER_PROC_VERIFY_ON` / `BENDER_GC_VERIFY_ON` /
`BENDER_GC_VERIFY_OLD_HOLDERS_ON` switch macros, `BENDER_GC_WORK_TICK`, the
optional `BENDER_NATIVE_TELEMETRY` default, `BENDER_XFB_MAX`, `BENDER_SLAB_IN_ARENA`
and the ASan poison pair.

Types moved verbatim into the header because more than one module needs them:
the slab size and age constants, `BenderSlabPage`, `BenderStackPoolPage`,
`BenderLaneRun`, `BenderSlabState`, the xfb bucket node, the inline8 alignment
asserts, and the size-class ceiling table (the class count is in
`gc_slab_classes.h`). The table is `static const` in the
header under both build modes, which is sound because each module that uses it
only ever reads it and the amalgamation has exactly one copy.

Every helper that was `static` and is used by only one module stayed `static`
in that module. The ones with no caller outside their module but which belong
to a family whose siblings the header declares were spelled `BENDERGC_PRIVATE`
rather than `static`, so all helpers of a module share one linkage rule.

## Build lists

The modules are listed in the Makefile (`BENDER_CORE_SOURCES`, and the header in
`BENDER_LOCAL_HEADERS`), in `meson.build` (`core_src`, `core_headers`) and in
the amalgamation lists in `src/boot/boot.ben`. `build_win.bat` and `plan9.mk`
glob `src/core/*.c`.

In the amalgamation the new modules come directly after `gc.c`, in the order of
the table above, which is the order the code had in the original file. The
translation unit therefore holds the same code in the same order, so every
function outside that block keeps its address. That matters because a 36-byte
shift before `run_vm` was measured to move whole-program time by about 4%
(`docs/internals/bytecode-module-map.md`). `gc_internal.h` is listed after
`compile.h`, because it refers to `BenderCompiler`.

Keep this ordering when adding or renaming modules here.

## Hot text

Six functions carry `BENDER_HOT`, and each kept its marker on its function as
it moved (C4 later added a seventh, `bender_gcalloc_slow` in `gc_barrier.c`): `bender_mark` (`gc_mark.c`), `bender_sweep_list` (`gc_sweep.c`),
`bender_slab_state` and `bender_slab_page_for` (`gc_slab.c`),
`bender_gc_barrier` and `bender_gcalloc` (`gc_barrier.c`).
`make test-layout` reports 36 of 38 hot functions checked with `run_vm` at
page offset 0 (after C4; 35 of 37 before it).

## Collection callback reentrancy

AI-authored robustness fix: active global major/minor and scoped collections
hold a distinct VM-wide `gc_active` counter across marking, sweep, and finalizer
phases. Unlike caller-managed `gc_suspend`, this counter is not exchanged on
fiber switches. `bender_collect` / `gccollect` requests during that interval are
no-ops; there is no immediate retry or pending-request loop. The next collection
happens when later pressure crosses its threshold (major exit resets pressure,
including allocations made by finalizers). Plain allocation never starts a
collection, and this guard adds no allocation or interpreter hot-path work.
Each lane/thread owns a separate VM, so this is a local exclusion, not a
cross-thread collector lock. Scoped fallback paths enter the guarded collector
they delegate to.

Callbacks must not signal or raise across the collection frame: partial marking
or sweeping cannot be unwound safely. Collection entry records the current
signal handler; `bender_signalv` aborts with a clear fatal message if that outer
handler would be targeted. Errors caught by a callback's own inner `bender_try`
remain supported, as do signals contained in a resumed fiber. The normal
well-nested try/restore contract means any outward propagation encounters the
recorded boundary before an older handler. The public VM save/load contract
(`bender.h`) requires a quiescent boundary; swapping VM snapshots during a
collection callback is unsupported.

Collection callbacks (source locations are call sites):

- `gc_mark.c:248,258`: abstract `gcmark`, threaded and ordinary respectively.
  Marking is in progress, with epochs, deferred roots and registry visit stamps
  owned by the outer collection.
- `gc_mark.c:652`: fiber `ev_callback(BENDER_ASYNC_EVENT_MARK)`, during traversal
  of a live fiber's roots/stack.
- `gc_sweep.c:91,94`: abstract `gcperthread` and `gc`, normally while draining
  a detached quarantine chain. Those blocks are no longer listed, but their
  slab live counts include them until their callbacks return and storage frees.
- `gc_sweep.c:455`: threaded registry `gcperthread`, while iterating cached
  table storage before decrementing the claim and tombstoning the slot.
- `value.c:358,253`: abstract `hash` and `compare`, indirectly through
  threaded-registry table lookups/insertion/tombstoning during mark or sweep.
  `compare` is needed only for distinct colliding keys of the same type.
  These run with the outer mark/sweep traversal and registry state active.

These are the collector's dispatches; extension callbacks can of course invoke
other application callbacks transitively. All are covered by the same active
collection suspension.

Before the guard, any of these extension callbacks could explicitly call
`bender_collect` (or a minor entry) and corrupt the outer collection's state.
The AI-authored `test/c/test-gc-reentrant.c` proves both finalizer entry paths
cannot advance the collection cycle recursively and that later collection
still runs. With heap verification enabled, the pre-fix ordinary-finalizer
case aborts with `slab-live(major): ... live 2, listed 1`.

Scratch finalizers (`gc_roots.c:52`) and shutdown callbacks
(`gc_teardown.c:283,317`; inline/home teardown in `abstract.c`) are distinct
non-collection teardown paths, not additional normal collection dispatches.
Threaded refcount-zero sweep posts a home teardown callback; the event loop
executes it later rather than reentrantly inside collection.

## Observable differences

`bender_assert` failure messages report the new file names and line numbers,
and so do the `__FILE__`-derived strings and the cold assertion paths they
carry. Nothing else is observable: the bytecode, the collections and the
exports are identical, which the suites and the callgraph golden comparison
verify.

The development probe patches under `tools/` (`gc-spawn-probe.patch`,
`alloc-census-probe.patch`, `slab-page-probe.patch`,
`alloc-census-general.patch`) were written against the single file and no
longer apply as-is; each now carries a note naming the module its hunks belong
to.
