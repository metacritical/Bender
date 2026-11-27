# Binary-trees gap: decomposition and design

**AI-authored design and measurement report** for track T4 of the
user-directed SBCL-parity campaign. The orchestrating agent wrote the scope;
no human wrote or reviewed this analysis. It is read-only analysis
of HEAD `940521506be5cca927407a6309cb64d21168c0a4` plus scratch-only
experiments under `/private/tmp/btree-gap.ZckohhPx`. No repository source file
was changed. All line references are to that HEAD; the working tree also holds
another agent's staged, uncommitted T2 poll-v2 work (`src/core/vm.c`,
`state.c`, and others), and its line numbers may differ.

Labels used throughout:

- **[M] measured.** A count, a timer, or a paired timing in this session.
- **[S] sampled.** The share of macOS `sample` stacks, converted to seconds by
  multiplying by wall time. This is non-additive and uncalibrated.
- **[E] estimated.** Derived from a stated model.
- **[D] derived.** Exact arithmetic from counts.

Host: Apple M2 Pro (12 cores), macOS 26.6.2, Apple clang. The host was not
idle: the 1-minute load average was 3.6–6.9 during every timing round, and
every round tripped the 15% foreign-CPU guard and was re-run once. Absolute
seconds are therefore caveated. Paired ratios with bootstrap CIs are the
trustworthy numbers.

## 0. Summary

- **No single component closes the gap.** Removing any one bucket entirely
  still leaves Bender at 13.8× to 17× SBCL-best.
- **Bender allocation is already a bump allocation here.** The large costs
  are elsewhere: interpretive dispatch, the call protocol, per-dead-object
  reclamation, and the out-of-line allocation chain with its separate
  `malloc` for the array backing store. Counts: 14,993,273 of 14,993,630 GC
  allocations took the bump route, and only 291 came from a free list [M].
- **GC costs about 100× SBCL's.** Bender spends 0.391 s in collections [M].
  SBCL spends 0.004 s of GC on the same 239.7 MB of consing [M].
- **Minors recycle nothing in this workload.** The sweep quarantine is
  drained only at majors; the cap-drain helper is dead code. Majors then trim
  the emptied pages back to the arena. A scratch ceiling that drains at
  minors cuts RSS by 55% but leaves speed unchanged within the CI [M].
- **The native arm is slower than the plain arm.** Plain/native is 0.947
  [0.938, 0.957] [M]. Almost all of that is the per-dispatch lazy-attach
  probe in `vm_native()`: removing it alone gives 0.958 [0.951, 0.965] [M].
  That probe removal is the recommended first commit (§4, C1).
- **The default scheduler quantum costs about 5% here.** It fires every 200
  polls. The run takes 376,531 interrupts [M], and `BENDER_TIMESLICE=0`
  gives 0.948 [0.925, 0.974] [M]. The in-flight T2 time-based slice already
  owns this.

## 1. Gap decomposition

### Workload counts

The workload has 14,985,902 nodes [D], made of 7,449,262 interior nodes and
7,536,640 leaves in 87,378 trees [D]. Both functions run once per node.

**Dispatches.** The static per-node model predicts 164,582,788 dispatches in
`bottom-up-tree` plus 119,625,082 in `item-check`, 284,207,870 in total [D].
The measured interpreted total is 284,846,149 [M] (work profile, native arm).
The 0.22% difference is `main`.

**Calls.** There are 29,971,806 interpreted Bender-function calls [M]
(4I + 2T = 29,971,804 [D]). There are 14,985,926 C-function calls [M] (the
`array/new-filled` call/tcall) and 29,884,426 `calli` container reads [D].

**Native and GC counts.** The native arm records 87,825 native entries,
612,224 native ops and 87,388 VM exits [M] (`main` only). The GC records
14,993,630 allocations, 480,144,200 requested bytes and 14,911,666 barrier
calls [M], plus 3 majors, 1 global minor and 7 scoped fiber minors [M].

### Time per component

Reference arm: native AOT (`--native --no-auto-pgo`, `BENDER_NO_PROFILE=1`),
N=16. It ran 2.31 s [M], the median over four 5–7-round sets
(2.258–2.368 s). SBCL-best ran 0.130 s in
[cross-language-results-2026-11-25.md](cross-language-results-2026-11-25.md)
and 0.11 s in this session (unpaired, 10 ms resolution, identical oracle
SHA-256) [M]. SBCL's own `(time ...)` reports 0.091 s of work: 0.004 s of GC,
0.087 s non-GC, 239,737,680 bytes consed [M].

The last column applies the 0.130 s SBCL figure and asks: if only this
component cost zero, how far would Bender still be from SBCL?

| # | Component | Bender s | Share | Label and basis | Ratio if zero |
|---|---|---:|---:|---|---:|
| 1 | Interpretive dispatch: 284.8M decodes, jumps and inline op bodies, including the 29.9M `calli` container reads | 0.52 | 22% | [E] 284.8M × 1.82 ns; the simple-op rate is from `spin`/`alloc none` [M] | 13.8× |
| 2 | Native-arm dispatch gate: lazy-attach probe 0.10 s plus the residual `native_possible`/`native_code` test 0.02 s | 0.12 | 5% | [M] ceiling 0.958 [0.951, 0.965]; plain 0.947 [0.938, 0.957] | 16.8× |
| 3 | Bender call and return, 29.97M pairs: poll, push, frame push and nil fill, arity, header, `maybe_collect`, popframe, restore | 0.43 | 19% | [E] `calls` microbenchmark: 0.834 s − 224.4M × 1.82 ns = 14.2 ns per call. Of this, `bender_fiber_funcframe` alone is 0.14 s [S] | 14.5× |
| 4 | C-function call protocol for `array/new-filled`, 15.0M calls: VM branch, cframe, popframe, `bender_arity`, `bender_getnat` | 0.11 | 5% | [M] `@[nil nil]` variant 0.954 [0.937, 0.975]; this variant also shifts the GC schedule | 16.9× |
| 5 | Allocation fast path: GC header path 0.20 s plus backing `malloc(16)` 0.13 s | 0.33 | 14% | [S] 163 and 101 of 1,850 main-thread samples; 13.6 and 8.4 ns per node [E] | 15.2× |
| 6 | Write barrier, 14.9M full calls with two page lookups each | 0.13 | 5.5% | [S] 102 samples; 8.5 ns per call [E] | 16.8× |
| 7 | GC collections: majors 0.220 s (3), global minor 0.013 s (1), fiber minors 0.159 s (7) | 0.39 | 17% | [M] lane-probe clocks (`proc/lanes-stats`). By phase [S]: sweep plus drain (per dead object) about 65%, mark about 15%, epoch clear about 4% | 14.8× |
| 8 | Scheduler quantum: 376,531 interrupts, about 0.32 µs each | 0.12 | 5% | [M] `BENDER_TIMESLICE=0` 0.948 [0.925, 0.974]; `:tasks-run` count | 16.8× |
| 9 | Other: first-touch page faults (sys 0.11 s, 28,130 reclaims [M]), `bender_putindex` body, startup | 0.16 | 7% | [D] residual | 16.5× |
| | **Total** | **2.31** | | | 17.8× (16.7× in the published table) |

**Cross-checks.**

- *Sample against model.* `run_vm` self time is 820 samples ≈ 1.02 s [S].
  Rows 1 and 2, plus row 3 without `funcframe`, plus part of row 4 give
  ≈ 0.98 s [E].
- *GC timers against sample.* The sample's GC bucket is 317 of 1,850 samples
  (17%) [S], which matches row 7.
- *Per-object allocation and GC cost.* In an isolated loop, one short-lived
  2-slot object costs 63.8 ns (`@[nil i]`), 66.8 ns (`array/new-filled 2 i`)
  or 65.8 ns (`[nil i]`) [M]. About 33 ns of that is GC: 0.654 s of
  collections for 20M dead arrays [M]. SBCL's nursery spends about 0.3 ns of
  GC per cons here (0.004 s / 15M) [D].

**What the shares mean for planning.** Rows 1 and 3 together (0.95 s, 41%)
are the interpreter and call protocol. The native recursive tier (§3)
targets them. Rows 5–7 together (0.85 s, 37%) are allocation and GC (§2).
Rows 2 and 8 (0.24 s, 10%) are scheduling and dispatch gating, which are
cheap and already understood. The 17× ratio is the sum of all of these.
SBCL's 0.087 s of non-GC time is about 5.8 ns per node in total [D], below
any single Bender component's per-node cost.

## 2. The allocation path

### 2.1 What the allocator actually is

Bender's collector is a **non-moving, page-generational mark-sweep collector
over a segregated-fit slab allocator**:

- **Size classes and pages.** Objects up to 512 B use 8 size classes of 32,
  64, 96, 128, 192, 256, 384 and 512 B
  ([gc_internal.h](../../src/core/gc_internal.h):177–178). Each class
  carves 4 KiB slab pages (`gc_internal.h`:95–98). Larger objects go to
  `malloc` and always count as old.
- **Page source and lookup.** Pages come from a per-VM reserved arena on
  macOS (G1a), or from `posix_memalign` with an open-addressed page directory
  ([gc_slab.c](../../src/core/gc_slab.c):77–87, 118–135). Pointer-to-page
  goes through `bender_slab_page_for`: a mask, the arena range and
  pool/free-bitmap checks, then magic, class, bump and bounds checks
  (`gc_slab.c`:242–276).
- **Allocation state per class.** Each class has three cursor kinds: per
  fiber (`nursery_cur`), shared (`cur`) and the hybrid "shy" cursor
  (`shy_cur`). It also has three LIFO free lists: young, old and strict
  (`gc_internal.h`:217–229).
- **Generations are page-granular.** A page's `age` counts the minors it
  survived; age ≥ 2 is old (`gc_internal.h`:75–80, 98). The barrier sets
  `dirty` on old pages.
- **Every object is linked on an intrusive per-fiber, per-kind heap list**
  (`data.next`). The sweep walks these lists
  ([gc_barrier.c](../../src/core/gc_barrier.c):331–390;
  [gc_sweep.c](../../src/core/gc_sweep.c):258–341).
- **Dead blocks are quarantined, not freed.** This is for weak-reference
  soundness. The quarantine is drained only by a major or teardown
  (`gc_sweep.c`:291–321, 349–362, 448).
- **Majors trim.** A major merges `old_free` into `young_free`, then hands
  every empty non-cursor page back to the arena, purges those slots from the
  free lists, and trims beyond a hot reserve to the OS
  ([gc_trim.c](../../src/core/gc_trim.c):90–136, 182–193).
- **Lanes and threads.** G1c "lane pages" are raw arena page runs for fiber
  stacks (`gc_slab.c`:280–345). They are never object pages. The threaded
  runtime has one heap per VM (lane thread). Values cross VMs by marshal
  copy, and threaded abstracts are refcounted (`gc_sweep.c`:383–447).

**It is a bump allocator in this workload.** 14,993,273 bumps against 291
free-list pops [M]. The run claimed 119,101 pages (≈ 488 MB of 4 KiB pages)
[M] with 459 MB (459,505,664 B) peak RSS [M]. Freed slots never feed the bump route here, for
three reasons:

1. Minors quarantine dead young blocks but never drain them.
   `bender_quarantine_maybe_drain` (`gc_sweep.c`:369–380) has no caller, and
   the compiler warns `-Wunused-function` in the build log. Commit
   `53542114c` introduced it without a call site.
2. The minor weak-drop is a no-op (`gc_sweep_heaps.c`:49–55), so draining at
   a minor is not sound as written (§2.3 b).
3. At a major, the drain releases 10.15M slots [M]. Because trees die
   wholesale, their pages become empty, so `bender_slab_trim_pages` removes
   them and purges their slots. The next allocations bump-claim arena pages
   again, and each 16 KiB OS page is touched fresh: 28,130 page reclaims and
   0.11 s of sys time [M].

### 2.2 One node allocation today

Each step lists its location.

1. **VM call into a C function.** Interior nodes use
   [vm.c](../../src/core/vm.c):2958–3065 (`JOP_CALL`, the C-function branch
   at 3043–3051). Leaves use `JOP_TAILCALL` at 3108–3130. The steps:
   - poll, overflow check and `maxstack` test (2959–2965);
   - type tests (2966–3043);
   - `vm_commit`;
   - `bender_fiber_cframe` ([fiber.c](../../src/core/fiber.c):1122–1148);
   - the indirect C call;
   - `bender_fiber_popframe` (`fiber.c`:1151–1162, which calls
     `bender_env_detach(NULL)` out of line, 978–1006);
   - `vm_checkgc_pcnext`, the full `maybe_collect` gate
     ([vm_gc_gate_impl.h](../../src/core/vm_gc_gate_impl.h):6–58).
2. **`cfun_array_new_filled`** ([array.c](../../src/core/array.c):212–225):
   `bender_arity`, `bender_getnat`, `bender_array(2)`, a 2-element fill loop
   and the count store. This step is 30 samples [S].
3. **`bender_array`** (`array.c`:75–79), which calls `bender_gcalloc` and
   then `bender_array_impl` (`array.c`:60–72). The latter adds 16 to
   `next_collection` and calls `array_allocate`, which is
   `bender_malloc(16)` ([util.c](../../src/core/util.c):1218–1222). That
   `malloc` is the second allocator request, 101 samples [S]. Its `free`
   happens at drain (`gc_sweep.c`:90–96).
4. **`bender_gcalloc`** (`gc_barrier.c`:281–394), 163 samples [S] including
   step 5:
   - assert;
   - `bender_slab_class_for`, a linear scan of 8 classes
     (`gc_slab.c`:111–116);
   - `bender_slab_alloc`;
   - work counters;
   - the `flags` store;
   - **a second `bender_slab_page_for(mem)`**, only to copy the page's
     isolated bit (318–322);
   - `next_collection += size` (344);
   - choosing the filing fiber `gc_alloc_ctx ?: fiber` and the heap kind
     (345–360);
   - prepending to `eff->heap_lists[kind]` (388–389);
   - `block_count++` (391).
5. **`bender_slab_alloc`** ([gc_alloc.c](../../src/core/gc_alloc.c):49–240):
   - `bender_slab_state()` (TLS, `gc_slab.c`:89–108);
   - requester and strictness (57–64);
   - the free-list probe loop, which always finds the list empty here
     (68–95);
   - cursor routing among construction, shy and private (120–162);
   - page validity and capacity checks (163–165);
   - on a page boundary, a page claim with header init (166–211), one per
     126 objects;
   - the bump itself (212–215);
   - nursery and total byte counters (216–219);
   - the global young-bytes rule (227–238).

**Lookup and TLS counts.** `bender_slab_page_for` runs 79,573,153 times per
run [M], 5.3 per node [D]: 2 per barrier, 1 per allocation, 1 per release,
and more from the sweep filter and the minor gate. It is the largest non-VM
symbol: 137 self samples [S]. `_tlv_get_addr` (Darwin TLS for `bender_vm`)
takes 78 self samples [S] spread over these out-of-line calls.

**Per-node cost [S/E]:** about 13.6 ns for the GC header, 8.4 ns for the
backing `malloc`, and about 2 ns for the C-function body. Then, per dead
object, the collector pays:

- the list visit in the sweep, with 1–2 page lookups (`gc_sweep.c`:282–283;
  [gc_owner.c](../../src/core/gc_owner.c):50–54, 90);
- the quarantine push;
- the drain: deinit switch, `free(backing)`, and `bender_gc_release`, which
  does a page lookup and a free-list push (`gc_alloc.c`:245–272);
- the trim purge;
- the epoch-bit clear in `bender_clear_all_reachable_bits`
  ([gc_sweep_heaps.c](../../src/core/gc_sweep_heaps.c):134–156).

A tuple node is one allocation instead of two. `bender_tuple_begin`
allocates a 32-byte head plus 16 bytes of elements in the 64-byte class, and
`bender_tuple_end` computes the hash eagerly
([tuple.c](../../src/core/tuple.c):34–54). There is no backing `malloc`, no
`free` at drain and no barrier, because the children exist before the
parent.

### 2.3 Options, ranked by expected gain over risk

**(d) Avoid allocation work by representation. Rank 1 for gain/risk; needs
user approval.**

- **Tuple nodes.** Leaves `[nil depth]`, interior nodes built bottom-up with
  `[(l) (r)]`. This is the SBCL cons shape. Measured 0.918 [0.906, 0.933]
  and 0.908 [0.892, 0.926] against the array version [M], with
  byte-identical output.
- **`@[nil nil]` instead of `array/new-filled`.** Measured 0.954
  [0.937, 0.975] [M].
- **Semantics.** Tuples are immutable and compare structurally. The hash is
  computed eagerly at construction. Leaves need a non-constant element:
  `[nil nil]` compiles to a shared `ldc` constant, which would break
  one-allocation-per-node. Arrays are fine.
- **GC and mode constraints.** None. This uses existing paths only.
- **Approval.** This changes the benchmark program and its fairness-table
  row in `bench/benchmarksgame/README.md`, so it needs user approval.
- **Small runtime follow-up.** `vm_superop_call` has an array-only in-range
  fast path ([vm_superops.h](../../src/core/vm_superops.h):87–92), so tuple
  `calli` goes through `bender_in`. Adding a tuple arm is exact-semantics and
  low risk. Gate: `test/suite-*` superop tests plus an out-of-range
  tuple-index error test.
- **Likely share:** 8–10% of the run.

**(a) Inline bump fast path in the existing arena and lane pages, no moving
collector. Rank 2.**

- **Design.** A header-inline `bender_gc_alloc_small(fiber, cls, type,
  size)` serves the common case directly from `fiber->nursery_cur[cls]`. The
  common case: no `gc_alloc_ctx`, a non-strict fiber that has "earned a
  page" (`gc_total_bytes >= PAGE_SIZE`), an empty `young_free[cls]`, a young
  page with room, and a strong type (heap kind 0, not weak, not a fiber, not
  an abstract). The path:
  - reads the page's `isolated` bit directly, with no second lookup;
  - bumps the cursor and increments `live`;
  - updates nursery, total and young bytes with the same rule as
    `gc_alloc.c`:216–238;
  - files the object on `heap_lists[0]` and increments `block_count` and
    `next_collection`;
  - takes the `class_for` index as a compile-time constant.

  Everything else falls back to `bender_gcalloc` unchanged.
- **Ownership constraints.** It must preserve pure-owned private pages, the
  shy and construction routing (`gc_alloc.c`:96–162), and strict and
  isolated pages.
- **Other constraints.** Under `BENDER_ARENA_ASAN` it must unpoison, or the
  fast path is disabled. `BENDER_HEAP_VERIFY` live counts must stay exact.
  Allocation never collects (`gc_barrier.c`:340–343), so no safe-point
  change is involved. Marshal and unmarshal keep the generic path.
  Finalizers, weak types and abstracts are excluded by type. Lanes are
  unaffected because the state is per VM and per fiber. Native code can call
  it later as a runtime helper (§3).
- **Tests:** `make test`; the GC suites (`suite-gc-*`,
  `suite-process-heaps`, `suite-proc` including the P3.3 export tests);
  `test/c/test-gc-proc-minor-no-candidates.c` (A3 ownership); `make
  asan-arena`; `BENDER_HEAP_VERIFY=1` runs; a scratch route counter showing
  the fast path takes at least 99% of the bumps on binary-trees.
- **Likely share:** removes most of the 13.6 ns header path, so 4–6% of
  binary-trees [E] and more on allocation-heavy loops. It does not touch the
  backing `malloc` (arrays) or reclamation.
- **Low-risk precursors (§4, C2):** drop the redundant page lookups, namely
  the gcalloc isolated-bit re-lookup and the double lookup in the sweep
  filter.

**(b) Size-class free lists with an inline fast path. Rank 3. Mainly a memory
win.**

- **What exists.** The free lists already exist; the problem is that they
  are starved (§2.1). The fix is reclamation at minors: after the minor
  mark, run a **minor-valid weak drop**, then drain the quarantine. The weak
  drop must clear weak-container entries whose referent is a young,
  unmarked, in-scope block, using exactly the free predicate of
  `gc_sweep.c`:282–284. It must visit *all* weak containers, including old
  and unmarked ones, because minors do not traverse clean old containers.
  Then add an inline pop (head, a page-age check, the memset).
- **Measured ceiling.** The scratch drain-at-minor patch is deliberately
  unsafe for weak refs. Results [M]:

  | Workload | Time ratio | RSS before | RSS after | Page reclaims |
  |---|---|---:|---:|---|
  | Arrays (binary-trees) | 0.987 [0.967, 1.004] | 459 MB | 208 MB | −54% |
  | Tuples | 0.963 (0.884/0.918) | 607 MB | 174 MB | |
  | Short-lived `@[]` loop | 0.955 | | | |

  Collection time does not fall: it moves from majors into minors.
- **Constraints.**
  - Weak tables and weak arrays: the alias hazard documented in
    `gc_sweep.c`:291–302.
  - Abstract finalizers would run at minors, earlier than today. This is a
    behavior change.
  - Threaded abstracts decref only at majors (`gc_sweep.c`:385–446). Keep
    them quarantined until a major.
  - Scoped fiber minors need the owner filter, and strict procs need
    `strict_free`.
- **Tests:** `suite-ev2` (weak count); weak-table suites; a new GC-stress
  test with weak keys and values to young objects across minors and scoped
  minors; `suite-process-heaps`; heap-verify; asan-arena.
- **Approval.** Needs user approval: it is a default-on change to GC policy
  and finalizer timing.
- **Likely share:** 0–4% of speed, about −50% of peak RSS.

**(c) Young generation with copying. Rank 4. Large; NO-GO this campaign.**
This is the only option that removes the per-dead-object cost: copy cost
scales with survivors. Prerequisites:

1. **Precise, updatable roots.** C functions hold raw pointers across calls
   that can reach a VM safe point. Abstract `gcmark` callbacks receive
   values, not slot addresses, so they cannot be forwarded. The public C API
   promises stable addresses.
2. **Identity-independent hashing.** Tables hash arrays, tables and buffers
   by address, so a move rehashes or breaks every identity-keyed table. That
   needs a header hash field, which is an ABI change.
3. **Barrier completeness (T5).** The barrier must become a precise
   old→young slot record (cards or slots, not page-dirty), and every store
   path — C extensions, `cfun_array_new_filled`'s unbarriered fill of young
   data, native `puti` — must be audited. Today a missed barrier is a
   premature free; with copying it becomes a dangling forward.
4. **Native code.** AOT executors keep raw `BenderArray *`, `data` and stack
   pointers in C locals across polls and calls. Every GC point would need
   a stack map or a reload discipline.
5. **Weak references and finalizers in the nursery.** They need forwarding
   and finalizable-object lists.
6. **Interaction with existing heap structure.** The per-fiber heap lists,
   scoped minors and owner pages, strict isolated procs, the marshal
   reference table and the lane and threaded runtime must all be
   redesigned around moving.

Likely share: up to about 0.3–0.4 s (rows 5–7) on this workload [E], at a
multi-month, ABI-breaking cost.

**(e) Reclamation per dead object, within mark-sweep. A precursor to
(a)/(b).** Per-object sweep and drain is about 65% of GC [S]. Cheap, exact
reductions:

- one page lookup per swept object instead of two;
- skip `bender_gc_release`'s page lookup when the sweep already has the page;
- batch `free(backing)`.

Each is behavior-preserving. Likely share: 1–3% [E].

## 3. The call path and a native tier for recursive functions

### 3.1 What a call costs today

The estimate is 14.2 ns per Bender call/return pair [E] (`calls` plain arm,
quantum off, minus 1.82 ns per dispatch). That is 0.43 s for 29.97M calls.

**Call side (`JOP_CALL_1`).**

1. `vm_superop_call` (`vm_superops.h`:76–103) runs the overflow flag test,
   the poll (atomic `auto_suspend` load plus quantum decrement, `vm.c`:272–273,
   601–609), the container type test, and `bender_fiber_push`. It then jumps
   into `JOP_CALL` (`vm.c`:2958–3042).
2. `JOP_CALL` checks `stacktop > maxstack`, the keyword and function types,
   the FFI-alias flag, captures the call edge, increments
   `native_interp_calls` and checks the trace flag.
3. It commits the PC and calls `bender_fiber_funcframe` (`fiber.c`:915–974):
   - min and max arity checks;
   - a capacity check;
   - the **nil fill** of `slotcount − argc + BENDER_FRAME_SIZE` slots;
   - five header stores;
   - the vararg flag test.
4. It tests `profile_table`, reloads `stack` and `pc`, runs `maybe_collect`,
   and dispatches.

**Return side (`JOP_RETURN`,** `vm.c`:2553–2567**).** Loads `retval`, the
entrance flag and `func`; runs `bender_fiber_popframe`, which includes an
out-of-line `bender_env_detach(NULL)`; tests `profile_table`; restores three
registers; stores the result; runs `maybe_collect`.

**Measured parts.** `bender_fiber_funcframe` is 112 samples, about 0.14 s
[S]. The quantum's share is in row 8. The earlier frame-fill omission ceiling
found no speedup
([binary-trees-ceiling-attribution.md](binary-trees-ceiling-attribution.md):23–39).
The cost is the protocol's breadth, not one loop.

### 3.2 Native tier for non-loop recursive functions

Current refusals:

- `lds` is absent from the emitter's allowed ops (`tools/loop-executor.ben`:165–176)
  and from the registry switch ([native_registry.c](../../src/core/native_registry.c):132–180).
- Loop eligibility needs a backward branch (`tools/loop-executor.ben`:178–183).
- The straight-line leaf tier is PGO-gated: `leaf-min-calls` defaults to
  infinity (`tools/callgraph-executors.ben`:120–144).
- C-function callees exit to the VM (`tools/loop-executor-call.ben`:188–203).
- Bender callees chain only at profile-selected PCs
  (`tools/loop-executor-call.ben`:297–330).
- In the pure-numeric `calls` variant, the typed-kernel path also reports
  `bottom-up-tree unhandled op lds` [M].

Per piece:

1. **`lds` admission — GO.** Lower it to `s[D] = bender_wrap_function(
   bender_stack_frame(s)->func)`. That is the current *function object*,
   exactly `vm.c`:2856–2858, not a cached definition. Add it to both
   allowlists with no change to selection. Tests: an admission-positive
   descriptor; closure identity (two closures of one definition, each
   returning `lds`, compared with `=` and identity); a differential against
   the interpreter. Expected timing: 1.00, since nothing is selected yet.
2. **Straight-line recursive selection without PGO — GO opt-in; default-on
   needs user approval.** Select a straight-line definition with a region
   entry at PC 0 whose body contains a self-call: a call whose callee slot is
   defined by `lds` with no intervening write. Put it behind an explicit
   flag. Default-on changes codegen for every program, and a native body
   pays entry and exit costs.
3. **Self-recursive calls — GO-WITH-CONDITIONS.**
   - *Mechanism.* Emit the existing all-or-nothing `bender_native_call_enter`
     (`vm.c`:435–519) at `lds`-proven self-call PCs instead of only at
     profile-selected `cont-pcs`. It already builds a real frame with
     `bender_fiber_funcframe`, polls once, refuses on trace, profile,
     overflow and arity, and runs `maybe_collect`. The trampoline chains
     down and up with a budget of 64 (`vm.c`:544–597).
   - *Conditions.* Stack overflow and `maxstack`, the poll count, epoch
     revalidation after collections (`native_epoch`), and the per-callee
     re-gate must stay intact.
   - *NO-GO: any frameless C-stack recursion.* It would break stack traces,
     the debugger, resumable interrupts at a call, fiber yields mid-recursion
     and VM-owned overflow errors.
   - *Expected:* `item-check` (pure reads and adds) loses about 9 of 11
     dispatches per node, keeping frames. Estimated 5–10% of the run [E].
4. **Allocation inside native code — GO-WITH-CONDITIONS.** Without it,
   `bottom-up-tree` exits to the VM at every node: an exit and re-entry per
   `array/new-filled`. That is likely slower than the interpreter.
   - *Lowering.* Lower exactly `array/new-filled` with argc 2 (plus `mkarr`
     and `mktup` of ≤ 2 items) to the same runtime constructor
     (`bender_array` or `bender_tuple_n`).
   - *Identity guard.* The constant must be the exact `cfun_array_new_filled`
     pointer, checked at run time. Descriptor keys treat non-primitive
     constants as `:opaque`.
   - *Error order.* Bad arity, a non-natural count or a non-int count exit at
     the call PC before any effect.
   - *Pressure accounting.* Identical, because the constructor is the same.
   - *Safe-point rule.* `bender_gcalloc` never collects, so the allocation
     itself is not a safe point. The next `maybe_collect` (the VM's
     post-call `vm_checkgc_pcnext`, here `call_enter`'s or `ret_pop`'s) must
     see every live value in a frame slot `s[]`, not only in a C local.
     Bender is non-moving, so raw pointers stay valid once rooted. Reload
     `s = f->data + f->frame` after any frame push (stack growth), not after
     GC. Native `puti` must keep the full barrier (`value.c`:729–748
     semantics).
   - *Expected (estimate):* with (3), `bottom-up-tree` loses about 12 of 14
     dispatches per interior node and the C-call protocol (row 4).
     Combined (3)+(4): 10–20% of the run [E].
5. **Polls — GO only with unchanged semantics.** One `bender_native_poll(1)`
   per call edge, exactly where `JOP_CALL` polls, including the C-function
   call. Do not interleave with T2: sequence this after T2's trampoline
   migration or keep v1 poll calls.
6. **Fannkuch PC20 continuation stays closed.** Only the generic `call_enter`
   ABI and generic admission are used. No PC20 exact-thunk region admission,
   and no reuse of the stopped continuation experiment.

## 4. Recommended commit sequence

Each step is independently measurable. Every timed step uses the guarded
paired protocol: 7 rotating rounds, the 15% contamination guard, a deterministic
bootstrap CI, and the `expected/perf` SHA-256 oracle. Count-only steps need
no timing guard.

| Step | Change | Hypothesis (expected ratio) | Gate | Approval |
|---|---|---|---|---|
| **C1** | **VM: move the lazy native-attach probe (`vm.c`:260–263) off the per-dispatch path**, to function entry after a frame push, return after `vm_restore`, backward branches and run_vm entry. Keep the per-dispatch native-entry branch for definitions that have `native_code`. | Native-arm binary-trees 0.96 with upper CI < 0.975 (ceiling 0.958 / 0.951 [M]); `calls` 0.92 (ceiling medians 0.881/0.958 = 0.920 [D]); plain arm 1.00; fasta and k-nucleotide native arms improve (both were 1.16–1.21× plain in the fast-path results). | The `expected/perf` oracles for all 9 programs on both arms. Identical work-profile vector. `make test`, `make test-executors`, the native-registry publication tests (late publication inside a loop, from a C callback, a fiber parked at a backward jump). `make test-layout` (hot text, `run_vm` offset), callgraph golden. Strong-tier independent review. | No (behavior-preserving; attach timing only) |
| C2 | GC: one page lookup per object. `bender_slab_alloc` hands its page to `bender_gcalloc` (drop `gc_barrier.c`:318–322); the sweep filter computes the page once (`gc_sweep.c`:282–283). | `page_for` calls 79.6M → about 55M [count]; time 0.98–0.99 | Scratch counter delta; `make test`; GC suites; asan-arena; heap-verify | No |
| C3 | Barrier: same-page early exit after the age/dirty step. Same page implies same owner and mixed state. | Barrier lookups −X% (count the same-page share first); time 0.98–0.99 | GC suites, `suite-gc-owner0-barrier`, `suite-process-heaps:139` | No |
| C4 | Allocation: inline bump fast path, option (a) | Header path −60%; binary-trees 0.95; `alloc array` loop 0.85 | Route counters (≥ 99% fast); A3 ownership; P3.3 export; asan-arena; heap-verify | No |
| C5 | Scheduler: T2 time-based slice (in flight) | About 376K → about 2.3K interrupts; 0.95 (ceiling 0.948 [M]) | The T2 plan's own gates | Already approved (time slice and poll API) |
| C6a | Native: `lds` admission only | No timing change, 1.00 | Admission-positive and admission-negative tests, closure identity, differential | No |
| C6b | Native: opt-in self-recursive straight-line selection plus `call_enter` at `lds` call PCs | With the flag: about 15M chained calls; `item-check` dispatches −~67M; 0.92–0.95 | Differential, deep recursion and overflow, trace and profile refusal, interrupts mid-recursion, GC stress | Opt-in no; default-on **yes** |
| C6c | Native: guarded native `array/new-filled 2`, `mkarr` and `mktup` | With the flag: VM exits per node → 0; 0.85–0.90 cumulative | Error-order fallback tests, GC stress across native allocation, barrier tests | Default-on **yes** |
| C7 | GC: minor-time reclamation, option (b) | RSS −50%; time 0.97–1.00 | Weak suites, new weak-young stress test, finalizer-timing tests | **Yes** (GC policy, finalizer timing) |
| C8 | Benchmark: tuple nodes, option (d) | 0.91 | Exact oracle; fairness-table update | **Yes** (benchmark program) |
| — | Copying nursery, option (c) | — | Prerequisites in §2.3 (c) | **Yes** (ABI); not scheduled |

**First commit: C1.** It is the only measured, behavior-preserving change
that removes about 4–5% of binary-trees with no GC or ABI exposure. It also
makes the native arm stop losing to the plain arm on interpreted-hot
programs. The per-dispatch saving is consistent across two workloads: 0.38
ns per dispatch on binary-trees and 0.34 ns on `calls` [D]. That argues
against a layout artifact, but C1 must still pass `make test-layout`
(`docs/internals/bytecode-module-map.md` records a 4% layout effect). Making
the hint load relaxed instead was tested and is not the cause: 1.005
[0.987, 1.017] [M]. The probe's cost is its loads and branch, not the
acquire ordering.

## 5. Reproducibility

Scratch root: `/private/tmp/btree-gap.ZckohhPx` (ephemeral). It contains:

- `src-base`: `git archive HEAD`, built with `make -j8 NATIVE_EXECUTORS=1`.
- `src-count`: scratch counters.
- `src-drain` and `src-drain-count`: the unsafe minor-drain ceiling.
- `src-gate`: the attach-probe ceiling.
- `src-relaxed`: the relaxed hint load.
- `var/*.ben`: the variants.
- `img/`: the AOT images, built with `--aot … [--native --no-auto-pgo]`
  under `CC=cc`, `BENDER_TOOLS`, `BENDER_NATIVE_EXECUTORS=1` and a scratch
  `XDG_CACHE_HOME`.
- `rounds.py`: the timing harness.
- `sampletree.py` and `split_alloc.py`: the sample parsers.

Runs used `env -i` with `BENDER_NO_PROFILE=1` and `LC_ALL=C`. Every timed
and counted run exited 0 and matched its oracle.

The first two untimed runs omitted `BENDER_NO_PROFILE` and wrote auto-PGO
files `plain.jdn` and `native.jdn` into `~/.cache/bender/pgo`. They were
moved into `pgo-side-effect/` in the scratch root.

| Artifact | SHA-256 |
|---|---|
| var/base.ben (the benchmark) | `96434d1a4bea57a3d37d71416f8fac355f584400bb2f2fdbeb48e7491f9692e5` |
| var/tuple.ben | `08a0cdeb9f024104ed545e83d15a232affdb578bdb2b57e95392caba28c0837a` |
| var/mkarr.ben | `6119a9391927c461b0a3b592e01771a88050d22d7fbbb72486825a1e49daca3a` |
| var/calls.ben | `186b528a4d1ccf32d7ed83449fa6e54eea0352c199592ee865b30435355882f5` |
| var/spin.ben | `5d06a6f949e7b9d3bf87d814374a640f68c8319217bfdc844e7fc29ea81d4387` |
| var/alloc.ben | `ae994ae9df5a2b78fb551dc0ff8ef8bddc6370c2c1fed0f0d05e23284724f37a` |
| rounds.py | `17f56466c7a1d62691e11a132cec73fe5bf8f5f7cc826f57bdb57f589a87096d` |
| patch_counters.py | `b20c3190624d4d30c6e60fb171263d10686babafb9560c4d3668ced8a3655e18` |
| patch_drain.py | `4dd81fe5a1748a4c43f7007155279213a5699ba028320230773d4e974c0622c1` |
| patch_gate.py | `95a0cbb8295b9e296b307831d0028bd779a61813dc355eb4008e0d5143583e58` |
| rounds-1-result.json (variants, quantum) | `6361b6cc481f8b5814f3b08f21a3fbfd86e72f7bbb49cda16e3c1cfa12308da5` |
| rounds-2-result.json (microbenchmarks) | `53a894678a1a95381cde407fd0e0dc0d166a83a9fd33789202bf293e60121612` |
| rounds-3-result.json (drain, trim) | `3347bb8910a5be84cad7ad90892b0806f1d10200c92b636841e4f97ab66787dc` |
| rounds-4-result.json (gate ceiling) | `6258134e26cf5b24408493fed9e56a2e12d800cabf763abf9c8fc3874204d529` |
| rounds-5-result.json (relaxed hint) | `03769ca4f2d52e6f964eff38d6cd61b7e63bd2afd1a85bf2a6037ae302f6a909` |
| work-native.json | `53380044b8e2b9b99af7d02895670e6e39994962c476d4918427e06f939140cb` |
| sample-native.txt | `ec4102dcbbffbe3b08b7f510e989c697fedb8a1c04f8890c082c6b2cc7480d4f` |

**Limitations.**

- The host was loaded. Medians are not isolated-machine numbers.
- Sample shares are asynchronous stack captures over an amalgamated build,
  and some symbols are mis-attributed. For example, `bender_mark` appears as
  the fiber-stack root.
- Model estimates assume a uniform 1.82 ns per simple dispatch, but real ops
  differ.
- Variant arms change the GC schedule as well as the targeted cost.
- SBCL timings are unpaired.
