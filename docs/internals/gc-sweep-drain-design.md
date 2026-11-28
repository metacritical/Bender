# GC sweep and drain: per-dead-object cost and reclamation design

**AI-authored design and measurement report.** An agent wrote this note and
ran every scratch experiment behind it, at the direction of the orchestrating
agent, which set the scope. No human wrote or reviewed this analysis. It is a
read-only analysis of HEAD `7b2708b18f67c9d62766e372db8648c5b2b85c30`. No
repository source file was changed. All experiments ran in throwaway
`git archive HEAD` copies under `/private/tmp/gcsweep.T6zYd6` (§6). Line
references are to that HEAD.

It follows [binary-trees-gap-design.md](binary-trees-gap-design.md) (row 7 and
option (e)) and [gc-generational-minor-skip-design.md](gc-generational-minor-skip-design.md),
which recommended spending the GC effort here. It does not reopen the options
rejected in
[binary-trees-coallocation-final-verdict.md](binary-trees-coallocation-final-verdict.md);
§3 (c) states exactly how the cell-pool idea differs from that candidate.

Labels:

- **[M] measured.** A counter or phase timer in an instrumented scratch build,
  or a wall/user time from `/usr/bin/time`, in this session.
- **[D] derived.** Arithmetic on [M] figures.
- **[E] estimated.** From a stated model; not measured.
- **[S] static.** Read from the source at the cited lines.

Host: Apple M2 Pro, macOS, Apple clang, `make -j10` default build (amalgamated,
`-O2`, arena on). The host was **loaded** (1-minute load average 4.6–7.5 over
the session). Phase timers are internal (`clock_gettime_nsec_np`, one read per
phase, never per object) and are far less load-sensitive than wall time. Wall
ratios below are **unpaired medians of 3–4 runs** and are indicative only; the
recommended commit must re-measure them with the guarded paired protocol of the
gap study (§4). Every run exited 0 and printed binary-trees output with MD5
`2f8c4208684231318d69289ebb44b9d0`, the same output HEAD prints.

Workload: `bench/benchmarksgame/binary-trees.ben 16`, interpreted
(`env -i BENDER_NO_PROFILE=1 LC_ALL=C`). The GC-heavy suite is
`test/suite-gc-arena-rss.ben`, which runs two processes of about 2 s each, plus
`test/suite-gc-stress.ben`.

## 0. Summary

- **Per dead object, binary-trees pays about 26 ns [D], and 79% of GC time is
  per-dead-object work [D]** (the gap study's sampled 65% was low). The single
  largest step is **`free()` of the array's separately `malloc`'d 16-byte
  backing store: 11.2 ns per object, 114 ms, 30% of all GC time [M]**. Next come
  the sweep's heap-list visit (6.0 ns per dead object [D]) and the release to the
  free list (3.7 ns [M]). The cache is not the problem: walking the cold
  quarantine costs only 1.3 ns per object [M], and freeing the objects while
  they are still hot from the sweep saves only 2.3 ns per object [M].
- **Page lookups are still 1.6–2.7 ns per object** in both the fiber-minor sweep
  filter and the drain's `bender_gc_release` [M]. Consecutive objects on a heap
  list share a page 99.2% of the time [M]. Reusing the previous object's page
  is exact, needs no change to GC policy, and cut GC time by **48 ms (−13%)** in
  scratch [M].
- **A VM-owned cell pool for small array backings** (the "slab-owned backing" of
  option (c)) cut GC time by 69 ms and mutator time by about 96 ms [M/D].
  binary-trees wall went from 1.840 s to 1.665 s (0.905) [M]. Combined with the
  page reuse it reached 1.580 s (0.859) [M]. It changes the default-build
  contract of the public `BenderArray.data` field, so **it needs user approval**.
- **Batch `free()`** (`malloc_zone_batch_free`) saves 26 ms of drain [M]. That
  is a quarter of the cell pool's GC gain, it is macOS-specific, and on Linux it
  reduces to a loop.
- **Page-granular reclamation (a), page sweeping (d) and lazy sweeping (b)** are
  either a redesign or reach almost nothing on binary-trees as it is written:
  every dead array still needs its backing freed, so no page can be reclaimed
  without visiting its objects. (a) depends on (d), and (d) replaces the
  intrusive heap lists, which today encode scoped-sweep ownership, fiber-death
  migration and the finalizer order at exit.
- **Recommended first commit (§4):** `perf(gc): reuse the previous object's page
  in the sweep filter and drain`. It is exact and needs no approval. Hypothesis:
  page lookups in sweep and drain drop from about 21M to 0.2M, GC time falls
  about 13%, and binary-trees wall is 0.975–0.985.

## 1. What happens to one dead object today

### 1.1 The path, step by step [S]

binary-trees runs 3 majors, 1 global minor and 7 fiber-scoped minors [M]. It
allocates about 15M two-slot arrays. Each array is a 32-byte slab slot
(`BenderArray`, [bender.h](../../src/include/bender.h):1192–1197; classes at
[gc_internal.h](../../src/core/gc_internal.h):177–178) plus a 16-byte backing
from `malloc` (`bender_array_impl`, [array.c](../../src/core/array.c):60–72 →
`array_allocate`, [util.c](../../src/core/util.c):1218–1222). An object that
dies goes through the following steps.

0. **Birth leaves it on a list.** The inline bump path files it at the head of
   the running fiber's `heap_lists[kind]` (intrusive `data.next`,
   [gc_alloc_fast.h](../../src/core/gc_alloc_fast.h):144). The slow path does
   the same ([gc_barrier.c](../../src/core/gc_barrier.c):361–410). Either path
   bumps `page->live` (`gc_alloc_fast.h`:116;
   [gc_alloc.c](../../src/core/gc_alloc.c):248). Lists are in prepend order, so
   a sweep walks pages in descending allocation order.
1. **Major pre-clear (majors only).** `bender_clear_all_reachable_bits`
   ([gc_sweep_heaps.c](../../src/core/gc_sweep_heaps.c):134–156) zeroes the
   epoch stamp of every listed block, dead or alive
   ([gc_collect.c](../../src/core/gc_collect.c):275). This erases stamps that
   scoped collections left on lists they did not sweep.
2. **Mark.** Only survivors are stamped (`bender_gc_stamp`,
   `gc_internal.h`:378–381). A partial collection also logs each stamp
   ([gc.c](../../src/core/gc.c):124–171) and zeroes it after the sweep (186–204).
   That cost is per survivor, not per dead object.
3. **Weak drop (majors only).** `bender_sweep_weak_drop`
   (`gc_sweep_heaps.c`:49–67) judges weak entries against intact headers. It is
   a no-op in minors (line 54). binary-trees has **0 weak containers** at every
   minor start [M].
4. **Sweep visit.** `bender_sweep_list`
   ([gc_sweep.c](../../src/core/gc_sweep.c):258–340) walks the intrusive list.
   For each block it:
   - reads `next` (263);
   - runs the heap-kind assert, which reads the type (264–272);
   - tests `BENDER_MEM_DISABLED` (274);
   - tests the epoch reachability (276);
   - otherwise runs the free filter `bender_slab_obj_sweepable`
     ([gc_owner.c](../../src/core/gc_owner.c):103–111). The filter performs
     **one `bender_slab_page_for`** in every minor and scoped sweep, for the
     page's age, `mixed` and `owner`, and none at a global major (line 104);
   - excludes fibers in minors (283).
   On free, it:
   - decrements `block_count` and unlinks the block (284–289);
   - frees strings immediately, because interning forbids quarantine (302–304);
   - otherwise zeroes the epoch and **pushes the block onto
     `gc_quarantine[kind]`** (316–319).
   A survivor has its epoch zeroed (280). An unmarked block that is kept
   floats with its epoch zeroed (321–337).

   The walk is `bender_sweep_kind` over every census fiber plus the globals at
   majors (`gc_sweep_heaps.c`:158–187), or the fiber's own three lists at a
   scoped minor (`bender_sweep_proc_owned`, 472–479; `bender_sweep_fiber_owned`
   delegates to it, 425–452). Dying fibers park their lists for
   `bender_sweep_drain_pending` (387–409; deinit at `gc_sweep.c`:118–137).
5. **Quarantine wait.** Blocks quarantined at a minor wait for the next major.
   The cap drain `bender_quarantine_maybe_drain` (`gc_sweep.c`:368–379) has no
   caller. Quarantine exists for weak soundness (290–301): a recycled slot must
   not alias a weak referent before the next weak drop.
6. **Drain (majors).** `bender_quarantine_drain` (`gc_sweep.c`:348–361) runs
   after the threaded-abstract pass (386–443; `bender_sweep` at 447). For each
   block:
   - **deinit** (`bender_deinit_block`, 82–205): a type switch. For an array it
     is `bender_free(data)` (90–96), which is **`free()` of the 16-byte
     backing**; tables free `data` (97–102); abstracts run finalizers
     (`bender_deinit_abstract`, 51–79); fibers release stacks and leave the
     census (103–177);
   - **release** (`bender_gc_release`, `gc_alloc.c`:279–306):
     **one `bender_slab_page_for`** (282), `live--` (285), the ASan poison
     (286–288), then a push onto `strict_free`, `young_free` or `old_free` by
     page age and strictness (289–301). Large objects call `free` (305).
7. **Major reset and trim** (`bender_slab_major_reset`,
   [gc_trim.c](../../src/core/gc_trim.c):182–210):
   - an O(pages) loop resets age and dirty (185–190);
   - `merge_free` (`gc_alloc.c`:377–390) merges `old_free` back;
   - `bender_slab_trim_pages` (`gc_trim.c`:90–134) runs:
     - it scans every page for `live == 0 && !cursor` (95–110);
     - **`bender_slab_purge_list` walks every free slot** on the three free
       lists and drops those on emptied pages (68–79, 112–116). Each dead
       object is touched once more here;
     - it hands pages back to the arena (117–123) and trims to the OS beyond a
       hot reserve (125–133).
   Every page with no live slot goes back to the arena, so the next allocations
   bump-claim and page-fault fresh pages again.
8. **Global minor (age pass).** Beyond its sweep, the one global minor ages
   every page (`gc_collect.c`:224–244), another O(pages) pass.

### 1.2 Per-step cost on binary-trees

The instrumented build (`patch_sws.py`, §6) adds local counters in the sweep
loop and phase timers around each step. Timers are read once per phase, never
per object. It also adds env-selected experiment arms. Instrumentation
overhead: the instrumented default arm ran 1.77–1.88 s against 1.77–1.89 s for
the clean build [M].

**Counts [M]:**

- **Fiber minors:** 13,258,745 visits; 10,960,186 quarantined; 2,298,549
  survivors.
- **Majors:** 3,993,470 visits; 3,108,390 quarantined; 15 strings freed
  immediately.
- **Drain:** 10,161,097 blocks, of which 10,160,940 are arrays and 10,160,958
  have a non-null backing.
- **Trim:** purge walked 10,161,213 slots; 80,640 pages were trimmed.
- **Never drained:** 3.9M objects quarantined by the fiber minors after the
  last major are never drained before exit, because 14.07M were swept and
  10.16M drained [D]. In a longer run they would cost the same drain again.

**GC time, default arm [M]** (median of 4 runs): 375.7 ms in total, made of
majors 230.9, global minor 12.6 and fiber minors 132.2.

| # | Step (location) | Total | Unit cost | Per dead object | Basis |
|---|---|---:|---:|---:|---|
| 1 | Fiber-minor sweep visit (`gc_sweep.c`:258–340) | 75.2 ms | 5.7 ns/visit | | [M] timer / visit count |
| 1a | — list pointer chase and header read | | 1.7 ns/visit | | [M] dry-walk arm: 29.2 ms / 17.26M visits |
| 1b | — page lookup in the free filter (`gc_owner.c`:105) | | 1.6 ns/visit | | [M] page-cache arm delta: 20.7 ms / 13.26M |
| 1c | — reachability, kind assert, unlink, epoch zero, quarantine push | | 2.4 ns/visit | | [D] 1 − 1a − 1b |
| 2 | Major sweep visit (no page lookup at a global major) | 9.2 ms | 2.3 ns/visit | | [M] |
| | **Sweep, per dead object** (1+2) | | | **6.0 ns** | [D] 84.4 ms / 14.07M |
| 3 | Drain (`gc_sweep.c`:348–361) | 160.5 ms | | **15.8 ns** | [M] / 10.16M |
| 3a | — quarantine walk and header read | 12.9 ms | | 1.3 ns | [M] touch arm |
| 3b | — **`free()` of the array backing** (`gc_sweep.c`:95) | 114.3 ms | | **11.2 ns** | [M] no-free arm: drain 164.3 → 50.0 ms (same 3-run set) |
| 3c | — `bender_gc_release` (`gc_alloc.c`:279–306) | 38.0 ms | | 3.7 ns | [M] split arm, release pass alone |
| 3c′ | — of which its page lookup (`gc_alloc.c`:282) | 27.3 ms | | 2.7 ns | [M] page-cache arm delta |
| 4 | Trim purge of free lists (`gc_trim.c`:68–79) | 14.7 ms | 1.4 ns/slot | 1.4 ns | [M] / 10.16M slots |
| 5 | Major pre-clear (`gc_sweep_heaps.c`:134–156) | 13.5 ms | 3.4 ns/listed | 1.0 ns | [M]; [D] charged over 14.07M |
| 6 | O(pages) passes: age reset 10.3, trim scan 1.9, page put 3.5, arena trim 6.0, global-minor aging 2.8 | 24.5 ms | ≈ 280 ns/trimmed page | 1.7 ns | [M]; [D] |
| | **Per dead object, total** | 297.6 ms | | **≈ 26 ns** | [D] |
| 7 | Marking (survivors): majors 9.5, fiber minors ≈ 55, global minor ≈ 9.7, stamp-log zeroing 2.0 | ≈ 76 ms | | — | [M]/[D] by subtraction |

The per-dead-object steps total 297.6 ms, **79% of GC** [D]. The drain alone
is 43%, and the backing `free()` alone is 30%.

**The mutator-side companion.** The backing `malloc(16)` at birth costs about
6.4 ns per allocation [D]. The cell-pool arm cut user time by 0.165 s, and its
GC phases account for 69 ms of that, leaving about 96 ms over 15M allocations.
The gap study sampled 8.4 ns [S there].

**What the splits rule out [M]:**

- *Cold-cache drain.* Walking the cold quarantine costs only 1.3 ns per object
  (3a); the prefetcher handles the address-ordered list.
- *Quarantine as the problem.* Arm `immed1` frees eligible types (array,
  table, tuple, struct, buffer, function) during the major sweep. The weak
  drop of the same collection has already run by then. The major sweep grew
  by 43 ms and the drain shrank by 46 ms, for 3.1M objects. Freeing while hot
  costs 13.9 ns per object against 16.2 ns cold, saving only 2.3 ns.

### 1.3 Other workloads

**Tuple-node binary-trees** (`bt-tuple.ben`; it has the same SHA-256 as the gap
study's `var/tuple.ben`; 64-byte slots and no deinit) [M]:

- the drain costs 6.6 ns per object, which is the type switch plus release
  with no `free`. With page reuse it drops to 4.4 ns;
- the fiber-minor sweep costs 8.0 ns per visit (one cache line per object).
  With page reuse it drops to 4.5 ns;
- 159,983 pages were trimmed.

This is the per-dead-object floor of the current list-based design when there
is no backing store.

**suite-gc-arena-rss** (per process, both processes alike) [M]:

- GC ≈ 270 ms: majors 163 and fiber minors 107;
- majors: drain 68.4 ms for 4,128,861 dead **tables** (16.6 ns each, mostly
  `free(table->data)`), pre-clear 12.0, sweep 14.0, mark 42;
- fiber minors free only 17 objects and spend about 100 ms marking;
- per-dead-object work is ≈ 38% of GC here, and marking ≈ 52%.

With page reuse the drain fell 68.4 → 56.8 ms and GC fell by 11 ms (−4%). The
array-only cell arm had no effect.

**suite-gc-stress** has 12.6 ms of GC in total, too little to rank anything.
Page reuse took it to 8.9 ms (single run) [M].

## 2. Constraints every option must respect

These are the invariants the current list-and-quarantine design maintains;
§3 refers to them by letter.

- **W (weak soundness).** A slot must not be reused while a weak entry that the
  next weak drop would judge still points at it (`gc_sweep.c`:290–301). Weak
  drop runs only at majors (`gc_sweep_heaps.c`:54).
- **F (finalizers).** Abstract finalizers run at drain, which happens at majors
  or teardown, single-shot for threaded abstracts (`gc_sweep.c`:51–79).
  Process-exit teardown runs finalizers **in list order**
  ([gc_teardown.c](../../src/core/gc_teardown.c):196–247), with the quarantine
  finalized the same way (206–214). The `test-fast-exit` contract
  ([Makefile](../../Makefile):562–567) pins the order. Changing finalizer
  timing or order needs user approval.
- **T (threaded abstracts).** They are decref'd only at a home-VM major
  (`gc_sweep.c`:386–443). They are tombstoned at death (56–66).
- **O (ownership and scoped sweeps).** A scoped minor frees only young blocks
  on pages pure-owned by the fiber, walking only its own lists
  (`gc_owner.c`:103–111; `gc_sweep_heaps.c`:472–479). Mixed or shared pages
  read as owner 0 and float. The global minor sweeps only the global lists
  (`gc_sweep_heaps.c`:170–186) for O(procs) scaling.
- **S (strict isolation).** Released young slots on pure-strict pages go to
  `strict_free` (`gc_alloc.c`:291–293), and pops re-file foreign strict slots
  (93–98). Commit 9038e2fb7 fixed a bug here.
- **E (epoch invariant).** No listed block carries a stamp out of a
  collection (`gc.c`:112–121, 124–143); every sweep branch zeroes the stamp.
- **L (page live counts).** `live` is exact: every whole-object free goes
  through `bender_gc_release`. `bender_slab_live_verify` recounts it from the
  lists under `BENDER_HEAP_VERIFY` (`gc_sweep_heaps.c`:286–326). Trim relies on
  `live == 0` (`gc_trim.c`:99).
- **P (page identity).** `bender_slab_page_for` is exact in both arena modes
  ([gc_slab.c](../../src/core/gc_slab.c):242–276). Arena pages are found by
  address with pool and free bit checks; fallback pages go through the hash
  directory.
- **Lanes and threads.** Slab state is per VM (TLS `bender_vm`). Values cross
  VMs only by marshal copy. No object page is shared across threads.
- **Native code** keeps raw pointers to live, rooted objects (non-moving). Any
  option that keeps liveness verdicts identical is invisible to it.
- **Marshal** creates fresh objects through the normal constructors
  ([marsh.c](../../src/core/marsh.c):1751, 1795) and clears an unmarshalled
  fiber's lists (1293).
- **Public C ABI.** `BenderArray` is a public struct. Only experimental inline8
  builds forbid extensions from freeing, reallocating or replacing `data`
  (`bender.h`:1184–1191). Default builds make no such restriction.

## 3. Options, ranked by expected gain over risk

Shares are of binary-trees GC time (375.7 ms, default arm) unless stated.

### Rank 1 — (e1) Reuse the previous object's page in the sweep filter and the drain

**What.** In `bender_sweep_list`, keep `{base, page}` of the last non-NULL
lookup. When the next block has the same `ptr & BENDER_SLAB_PAGE_MASK`, reuse
the page and read `age`, `mixed` and `owner` from its header, live, as now. Do
the same in `bender_quarantine_drain`, through a page-taking release variant.
The same applies to the string heap's immediate release (`gc_sweep.c`:302–304).

**Measured [M]** (arm `BENDER_SWS_LASTPAGE=1`, 4 runs):

- 10,873,196 hits and 87,000 misses (99.2%);
- fiber-minor sweep 75.2 → 54.5 ms, drain 160.5 → 133.2 ms;
- **GC 375.7 → 327.3 ms (−48 ms, −13%)**;
- wall 1.840 → 1.800 s (0.978, unpaired);
- tuple variant: fiber-minor sweep 122 → 69 ms, drain 67 → 45 ms;
- arena-rss: −11 ms GC per process;
- arena off (`BENDER_GC_ARENA=0`, 2 runs): fiber-minor sweep 87–92 → 49–54 ms.

**Why it is exact [S].** The cache saves only the *pointer* that
`bender_slab_page_for` would return. It never saves field values. The
function's answer depends on:

- the base;
- the arena pool and free bits;
- the directory entry;
- the header's `magic`, `class_index` and `bump` range, plus the in-page bounds,
  which are always true for an object on the page.

During one sweep list or one drain, nothing clears `magic` or frees a page:
that happens only in trim, after the drain (`gc_sweep.c`:451 → `gc_trim.c`:193).
`bump` only grows, and only if a finalizer allocates; a larger `bump` keeps
every check true. A page base cannot be reissued while its page is listed.
NULL results (large objects) are not cached, and a malloc block can never lie
inside a 4 KiB slab page. The filing order and the free-list push order are
unchanged, because the same objects are released in the same order.

**Constraints.** It is neutral on W, F, T, E and every other invariant in §2.
S and L need the release logic to stay *one* function: split
`bender_gc_release` into a page-taking core and a looking-up wrapper rather
than copying the filing rule, as the scratch arm did. On Windows, a trimmed
page's header is unreadable (`gc_slab.c`:258–262), but no page is trimmed
during a sweep or drain.

**Tests.** See §4.

**Share: ≈ 13% of GC [M], ≈ 2% of wall [M, unpaired].** Risk: low.

### Rank 2 — (c) The backing store

**(c1) Batch `free()`.** Collect array and table `data` pointers into a buffer
of 1024 during the drain and release them with
`malloc_zone_batch_free(malloc_default_zone(), …)`.

- **Measured [M]:** drain 164.3 → 138.5 ms (−26 ms, −7% of GC; 3 runs).
- **Constraints.** It is platform-specific: glibc has no batch free, so the
  portable fallback is the current loop. The buffer must flush before
  `bender_quarantine_drain` returns, because a later major could otherwise see
  stale pointers, and before any finalizer that might inspect memory. Pointers
  must be collected only from types whose deinit is exactly `free(data)`.
- **Risk:** low.
- **Share:** ≈ 7% of GC, on macOS only. It saves none of the mutator's
  `malloc`.

**(c2) A VM-owned cell pool for small array backings** ("slab-owned backing").

- **Design.** Backings of at most 16, 32 or 64 bytes (capacity ≤ 2, 4 or 8)
  come from per-VM, per-size-class cells carved from a reserved range, with an
  intrusive free list. Ownership is decided by address range, like
  `BENDER_SLAB_IN_ARENA`, not by a header bit.
  - `bender_array_ensure` and `array/trim` move a cell backing out of the pool
    with `malloc`/`memcpy` instead of `realloc`, exactly where `realloc` would
    move it ([array.c](../../src/core/array.c):103–141, 445–474).
  - `bender_deinit_block` pushes the cell instead of calling `free`
    (`gc_sweep.c`:95).
- **Scratch ceiling** (`patch_cell.py`: one global pool, single thread,
  `BENDER_CELL=1`, 3 clean runs) [M]:
  - drain 160.5 → 89.3 ms; GC 375.7 → 307.2 ms;
  - user 1.710 → 1.545 s; wall 1.840 → 1.665 s (**0.905**);
  - with (e1) on top: GC 241.4 ms, wall **1.580 s (0.859)**.
  The remaining drain cost of a cell push is about 3.9 ns more than the
  no-free arm, because the push writes the cold cell.
- **How this differs from the rejected coallocation candidate.** The rejected
  prototype put the elements *inside the array's own GC slab slot*: inline2
  replaced inline8. That gave the array borrowed `data` and an ownership flag
  in `gc.flags`, plus spill paths. It deleted `bender_array_vm8` and broke the
  inline8 build. The cell pool changes none of that:
  - `BenderArray`'s layout, size class, slab slot, header flags, `live` counts,
    the VM `MAKE_ARRAY`/inline8 seam and the native emitters are untouched;
  - `data` is still a separate allocation that the deinit frees.
  Only *which allocator* serves `data` changes, which is equivalent to
  swapping `malloc` for a faster size-segregated allocator for those sizes.
  Lifetimes stay independent, so a spill is a plain move. The dead array is
  still visited, so the cell pool does **not** enable page-granular reclaim
  (option (a)).
- **Constraints.**
  - *Public contract.* An extension that `free`s or `realloc`s an array's
    `data` would corrupt the pool. Default builds allow that today
    (`bender.h`:1184–1191), so this is a C-ABI contract change. The
    alternative is to prove the unusual sizes are never handed out to
    extensions, which is not provable.
  - *Per VM.* The pool lives in `BenderSlabState`. Lanes are per-VM threads.
    A cell freed by the wrong VM is impossible because arrays never cross VMs.
  - *RSS.* Without page reclamation the pool ratchets RSS: binary-trees peak
    RSS was unchanged at 458 MB [M]. The pool needs per-cell-page live counts
    and a trim at majors, like `gc_trim.c`.
  - *ASan.* Cells must be poisoned in `asan-arena`, as slab slots are
    (`gc_internal.h`:302–309).
  - *Teardown.* The pool is freed with the slab state (`gc_alloc.c`:323–373).
  - *Accounting.* `next_collection` accounting is unchanged.
- **Tables.** The same treatment for small `BenderTable.data` would reach the
  arena-rss drain: 4.13M table frees per process, 68 ms. That is not measured
  here.
- **Tests:**
  - array suites, plus `test-array-ensure` and `test-callable-array`;
  - `array/trim`, `array/ensure` and spill-on-push across GC;
  - marshal round-trips of small arrays;
  - an extension-style C test that grows `data` through
    `bender_array_ensure` only;
  - `asan-arena` in both modes; `BENDER_HEAP_VERIFY`; the GC suites;
    benchmarksgame oracles;
  - a lane test that allocates and frees arrays on several VMs concurrently.
- **Approval:** **yes** (public struct contract and an allocator change).
- **Share:** 18% of GC plus about 96 ms of mutator time, ≈ 9–10% of wall [M,
  scratch ceiling]. Risk: medium.

### Rank 3 — (e2) Fewer O(heap) and O(pages) passes at a major

- **Fold the page loops.** Merge the age reset (`gc_trim.c`:185–190) with the
  trim scan (95–110), so one pass over the page lists does both. The verify
  hook at line 191 must still see the reset first. That saves one cold walk of
  about 88k page headers per major, about 3 ms per major [E from the 10.3 ms
  reset-ages timer]. Risk: low.
- **Skip the major pre-clear when the stamp log is intact.** Since the stamp
  log (`gc.c`:124–204), every partial collection zeroes its own stamps, so the
  pre-clear at `gc_collect.c`:275 should find nothing to clear. It stays
  necessary when `BENDER_GC_STAMP_LOG=0` or after a log overflow (`gc.c`:192–196),
  and for nested collections re-entered from marking.
  - **Ceiling:** 13.5 ms (3.6% of GC) [M].
  - **Risk:** medium. A missed stale stamp is a premature free via the
    15-value epoch wrap (`test/c/test-gc-scoped-stale-stamp.c`).
  - **Requirements:** a proof plus a `BENDER_GC_VERIFY` mode that checks for
    zero stamps at major start instead of clearing them. It needs no policy
    approval but does need a strong-tier review.
- **Share:** ≤ 6% of GC together [E].

### Rank 4 — (d) Sweep by page instead of by list

- **What.** Drop the intrusive heap lists. A major (or a scoped minor) iterates
  the slots of each page, `[SLOTS, SLOTS + bump)` at the class stride, and
  frees unmarked allocated slots.
- **What it needs:**
  - **a per-slot "allocated" marker.** Released slots keep stale headers
    (`gc_alloc.c`:279–306 writes only `data.next`), and quarantined blocks are
    intact. Release would have to write `BENDER_MEMORY_NONE` into `flags`, or
    keep an allocation bitmap. The minor-skip study needed the same thing
    (its §2.3 option A);
  - **per-owner page lists** to keep scoped minors O(own). They do not exist,
    and adding them is where the minor-skip study's option B broke
    `suite-gc-profile-scoped`;
  - **a separate list of large objects**, since they have no page;
  - **a weak-container list** for the weak drop, and **a fiber list** (the
    census already exists).
- **What it costs in semantics:**
  - **O:** the global minor sweeps only global lists today. With pages,
    "global" objects share pages with fiber objects (shared `cur`, shy pages),
    so a page sweep frees more, or must re-derive filing per object;
  - **F:** the exit finalizer order (list order) becomes page order, which
    needs approval or an explicit finalizable-object list;
  - **fiber death:** it no longer migrates lists (`gc_sweep.c`:118–137);
  - **verifiers and teardown:** `bender_heap_verify`, `bender_slab_live_verify`,
    `gc_verify.c`:100–128, teardown (`gc_teardown.c`:162–247, 342) and
    `debug.c`:64 all walk lists and must be rewritten.
- **Gain on its own [E]:**
  - the unlink and quarantine pushes (part of step 1c, about 2.4 ns per
    visit);
  - the allocation-side list prepend (about 1 ns per allocation);
  - the page lookup, but (e1) already removes that;
  - the stride scan replaces a pointer chase that is already cheap (1.7 ns),
    and it must also skip free slots.
  That is about 10–25 ms of GC plus about 15 ms of mutator time.
- **Risk:** high. It is a redesign of filing, scoped sweeps and teardown. It
  is the prerequisite of (a) and (b), not a win by itself.
- **Approval:** yes, if the finalizer order changes.
- **Tests:** everything in §4, plus:
  - `suite-gc-profile-scoped` (O(1) per minor);
  - `test/c/test-gc-proc-minor-no-candidates.c` (A3);
  - `suite-process-heaps`, `suite-proc` (P3.3 export);
  - `suite-gc-shallow-mark-order`, `test-fast-exit` (finalizer order);
  - `suite-ev2` (weak);
  - boot image generation byte-identity.
- **Share:** 3–7% of GC [E].

### Rank 5 — (a) Page-granular reclamation (all-dead pages without per-object work)

- **What.** Count marks per page, for example a per-page mark count stamped
  with the epoch. At sweep, a page with `marks == 0` (and nothing excluded) is
  reset whole to a fresh bump page: `bump = 0`, `live = 0`, owner, isolated
  and mixed re-stamped at the next claim (`gc_alloc.c`:204–229). None of its
  objects is visited.
- **Prerequisites:**
  1. **(d).** Today every dead object is on an intrusive list and must be
     unlinked. A page cannot drop its objects without visiting their
     predecessors on the list.
  2. **No per-object deinit on the page.** In binary-trees every dead array
     must `free` its backing (step 3b), so **an all-dead array page still needs
     a per-object visit**. Even with the cell pool (c2), each cell must still
     be pushed back. Only types whose deinit is empty qualify: tuple, struct,
     string (not symbol: `gc_sweep.c`:87–89), and function. A per-page
     "needs-deinit" bit, set at allocation, would route such pages to the
     per-object path, covering arrays, tables, buffers, symbols, fibers,
     abstracts, funcenvs and funcdefs.
  3. **A per-page weak and finalizer check (W, F, T).** Weak containers and
     finalizable abstracts set the needs-deinit bit. A wholesale reclaim at a
     minor still violates W unless the weak drop has run in this collection
     (majors), or no weak container exists (binary-trees: 0 [M]); otherwise
     the page waits, as quarantine does.
  4. **The mark-count cost.** It adds one page-header write per mark (≈ 2.3M
     per fiber minor). That is +15–30 ms [E], about 1 ns per mark, against a
     saving that exists only for qualifying pages.
- **Share on binary-trees as written:** ≈ 0. The arrays' backings block it.
- **With no-deinit nodes:** the tuple variant needs user approval for the
  benchmark change, per the gap study. Of its dead objects, 92% lie on pages
  that are wholly dead (80,640 of about 88k pages are trimmed [M]). The
  ceiling is then about (122 + 4.5 + 67 + 20) × 0.92 ≈ 196 ms of its GC, less
  the mark-count cost [E].
- **Note.** The rejected coallocation candidate is the only route that would
  make *arrays* qualify (inline elements, no backing). It stays closed here.
- **Risk:** high, in two pieces: (d), and the mark accounting.
- **Approval:** yes. Minor-time wholesale reclaim is a GC policy change, as
  under (b).

### Rank 6 — (b) Lazy sweeping

- **What.** After marking, defer each page's sweep until the allocator wants a
  slot from it. With (d) this is natural. With lists it is not: a list is not
  a page.
- **Measured relevance [M]:**
  - *Locality.* Lazy sweeping does not reduce work; it moves it next to reuse.
    The hot-versus-cold difference is only 2.3 ns per object (`immed1`, §1.2).
  - *Reuse at minors.* Arm `immed2` frees eligible types during every sweep.
    It is sound here only because binary-trees has 0 weak containers. Results:
    - RSS 459 → 205 MB;
    - page reclaims 28.3k → 12.8k;
    - sys time 0.12 → 0.05 s;
    - **user time +0.07 s and wall unchanged** (1.81–1.86 against
      1.76–1.85 s).

    The cause is that reused slots leave the inline bump path: it declines
    whenever `young_free` is non-empty (`gc_alloc_fast.h`:97–98). The slow pop
    does a page lookup and a `memset` (`gc_alloc.c`:73–118). This confirms the
    gap study's drain-at-minor ceiling.
- **Constraints:**
  - **E:** a page's mark verdict must be consumed before the next
    `bender_gc_epoch_next` (`gc.c`:206). Either finish the sweep debt at the
    start of every collection, or keep per-page mark bitmaps;
  - **W:** dead objects stay intact until swept, which is fine, but reuse must
    follow the weak drop;
  - **F/T:** finalizers run later and in allocation-demand order, which needs
    **approval**;
  - **trim:** needs swept pages, so majors still sweep eagerly;
  - **O and S:** the allocator may lazily sweep only pages it may pop from:
    own pure pages for strict fibers, same-owner pages for a scoped sweep;
  - **HEAP_VERIFY:** counts must treat unswept pages consistently.
- **Prerequisite for any reclamation at minors:** an inline free-list pop (or
  sweep-to-bump: an all-free page returned as a bump cursor), so that reuse
  does not cost the mutator what it saves in page faults.
- **Share:** 0–6% of GC throughput [E: at most 2.3 ns × 10M]. The real prize
  is about −55% RSS and fewer page faults [M]. Risk: high.
- **Approval:** yes.

### Measured and not recommended

**Freeing during the major sweep instead of quarantining** (`immed1`). The weak
drop of the same major has already run, so this is sound for no-finalizer types
whose deinit is just `free(data)`. Fibers must stay deferred: their deinit
swap-removes from the census that `bender_sweep_kind` is iterating
(`gc_sweep.c`:139). It saved about 9 ms of GC (2%) [M], because the cost is
`free()` itself, not cold memory. It does not justify a second free path.

## 4. Recommended first commit

**`perf(gc): reuse the previous object's page in the sweep filter and drain`**
(option (e1)). It is AI-authored, behavior-preserving, has one concern and
needs **no user approval**: no GC policy, finalizer timing or order, free-list
order or liveness verdict changes.

**Change (sketch):**

- `gc_owner.c`: add `bender_slab_page_sweepable(BenderSlabPage *page, int
  is_minor, uint32_t only_owner)`, the page half of
  `bender_slab_obj_sweepable` (103–111) with the page passed in.
  `bender_slab_obj_sweepable` becomes a wrapper over it.
- `gc_alloc.c`: split `bender_gc_release` (279–306) into
  `bender_gc_release_on(BenderSlabState *ss, BenderGCObject *mem,
  BenderSlabPage *page)` and the existing wrapper. The filing rule (strict,
  young, old) and the ASan poison stay in exactly one place.
- `gc_sweep.c`:
  - `bender_sweep_list` (258–340) keeps a local `{base, page}` and looks up
    only on a base change, never caching NULL, for the filter (282) and the
    string release (304);
  - `bender_quarantine_drain` (348–361) does the same per kind.
- A compile switch `BENDER_GC_SWEEP_PAGE_CACHE` (default 1; 0 forces the
  lookup every time) for the parity gate, following
  `BENDER_GC_ALLOC_FAST` (`Makefile`:540–560).
- A count switch, like `BENDER_ALLOC_COUNT`, reporting the page lookups made by
  sweep and drain.

**Hypothesis (binary-trees 16):**

| Metric | Expected | Basis |
|---|---|---|
| Sweep and drain page lookups | ≈ 21.1M → ≈ 0.2M | [M] hit rate 99.2% |
| GC time | −11% to −14% | [M] 375.7 → 327.3 ms |
| Native AOT and plain wall ratio | **0.975–0.985**, upper CI < 1.0 | [M] 0.978 unpaired |
| arena-rss GC per process | −3% to −5% | [M] −11 ms |

**Gates:**

1. **Correctness:**
   - `make test`;
   - every `test/suite-gc-*.ben`, `suite-process-heaps`, `suite-proc` (P3.3
     export), `suite-gc-strict-slot-reuse` (release filing), `suite-ev2`
     (weak), `suite-marsh`, `suite-array`, `suite-table`;
   - `test/c/test-gc-proc-minor-no-candidates.c` and
     `test-gc-scoped-stale-stamp`.
2. **GC stress:** `suite-gc-stress` and binary-trees N=16 under each of
   - `BENDER_GC_ARENA_TRIM=always`;
   - `BENDER_GC_SCOPED_MODE=global`;
   - `BENDER_GC_ARENA=0` (directory lookups are cached too).
3. **`BENDER_HEAP_VERIFY=1`** over the GC suites and binary-trees:
   `bender_slab_live_verify` recounts `live`, `bender_slab_trim_verify` checks
   that no free-list slot is on a returned page, and `bender_slab_dir_verify`
   runs. Note: `suite-gc-profile-scoped` already fails its 200 µs bound under
   `BENDER_HEAP_VERIFY` at HEAD, because the verifier is O(world) [M]. Run it
   without the verifier.
4. **`BENDER_GC_VERIFY=1` and `BENDER_GC_VERIFY_OLD_HOLDERS=1`** over the same
   set. A scratch smoke of the arm passed every listed suite under
   `HEAP_VERIFY` and `GC_VERIFY`, except the pre-existing `profile-scoped`
   timing failure [M].
5. **`make asan-arena`** in both arena modes: off (ASan's allocator), and
   `BENDER_GC_ARENA=1` with slot poisoning. This proves the poison on release
   still runs and that no cached page is read after it is returned.
6. **Parity:**
   - a new `test-gc-sweep-page-cache-parity` target, built from the
     amalgamation like `test-gc-alloc-fast-parity`, once with and once
     without the cache;
   - a C driver that allocates arrays, tables, strings and a strict proc's
     objects, runs minors, scoped minors and majors, and prints the per-class
     free-list order, every page's `live`, and `block_count`;
   - the two outputs must be byte-identical, also under `BENDER_HEAP_VERIFY=1`;
   - the count build must show lookups falling by at least 95% on a list of
     contiguous objects.
7. **Performance:** the gap study's guarded paired protocol: 7 rotating
   rounds, the 15% contamination guard, a bootstrap CI, and the `expected/perf`
   SHA-256 oracles for all 9 programs on the plain and native arms. Plus
   `make test-layout`.
8. **Review:** a strong-tier independent review of the exactness argument
   (§3 rank 1).

**Sequence after it:**

1. Batch free, (c1): small; macOS only.
2. Fold the major page loops, (e2a).
3. Bring the cell pool, (c2), **to the user for approval**, with the scratch
   ceiling (0.905 wall, 0.859 together with (e1)) as the case.
4. Rank the pre-clear skip (e2b) and any minor-time reclamation, (b) or (a),
   behind an inline free-list pop. They are policy changes and need
   **approval**.

## 5. What this does not claim

- Wall-time ratios are unpaired medians on a loaded host. Phase timers are the
  load-robust numbers.
- The cell-pool figures are a single-thread ceiling from a global pool with no
  page reclamation, no ASan poisoning and no per-VM state. A production design
  will be somewhat slower.
- The per-step costs in §1.2 come from ablation arms. The splits are
  consistent: 1.27 + 11.25 + 3.74 = 16.3 ns against the 16.2 ns fused drain in
  the same run set. But each arm perturbs the others slightly (the deinit and
  release passes in the split arm walk the list twice).
- Marking costs are obtained by subtraction, except at majors, where they are
  timed directly.

## 6. Reproducibility

Scratch root: `/private/tmp/gcsweep.T6zYd6` (ephemeral). It contains:

- `base/`: `git archive HEAD`, clean build;
- `i2/`: `patch_sws.py` applied (counters, phase timers, and the arms
  `BENDER_SWS_SPLIT=1|2|3`, `BENDER_SWS_BATCH`, `BENDER_SWS_DRY` and
  `BENDER_SWS_IMMED=1|2`);
- `i3/`: `patch_sws.py`, `patch_cell.py` (`BENDER_CELL=1`) and
  `patch_lastpage.py` (`BENDER_SWS_LASTPAGE=1`).

Every build used `make -j10`. Reports go to stderr at exit with `BENDER_SWS=1`.

| Artifact | SHA-256 (prefix) |
|---|---|
| patch_sws.py | `c7acfb53873b060b` |
| patch_cell.py | `6370d5f93a3755aa` |
| patch_lastpage.py | `4bcebed74fef4084` |
| bt-tuple.ben | `08a0cdeb9f024104` (identical to the gap study's `var/tuple.ben`) |
| sws-default.txt (first default report) | `8052cc6a1ceb61ea` |
| arms3/default.1.err | `33252e345af4db9c` |
| arms3/lp.1.err | `3e8e33c5dc915fa4` |
| arms3/cell.1.err | `7b5147d2287e14ab` |

Run with `env -i BENDER_NO_PROFILE=1 LC_ALL=C BENDER_SWS=1 [arm env]
./build/bender bench/benchmarksgame/binary-trees.ben 16`. The first `cell` run
(3.34 s wall, 1.62 s user) was a load outlier; the medians use runs 2–4.
