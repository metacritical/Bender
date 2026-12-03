# Goose-derived memory design (merged with lane phase P3)

> Note (AI-authored): the `file:line` references below name `bytecode.c`, `compile.c`, `specials.c` and `tools/callgraph.ben` as they were when this was written; those files have since been split into modules, so the line numbers no longer match. See [bytecode-module-map.md](bytecode-module-map.md), [compiler-module-map.md](compiler-module-map.md) to find the current location.

Status: memory track in progress (see "Implementation status" at the end).
For the shipped allocator versus proposed user-facing containers, see
[Goose-style memory ideas: what Bender actually provides](goose-memory-status.md).
Written against `fb62f304` (all `file:line` references are at that commit)
and ranked by the allocation census in
[`bench/results/alloc-census-fb62f304/`](../../bench/results/alloc-census-fb62f304/README.md).
Sources:

- Goose, `tmp/goose`:
  - `docs/implementation.md` §5 (bounds-check elimination), §6.5
    (destinations), §6.10 (cached tops), §7 (runtime: data stacks, trimming,
    stack budget), §9.7 (scratch);
  - `src/runtime/runtime_impl.h:566-721` (`gs_os_reserve`,
    `gs_reserve_region`, `gs_trim_memory`).
- The user's summary, [goose-programming-language.md](../goose-programming-language.md).
- Lane design: [gmp-scheduler-design.md](gmp-scheduler-design.md) §3, §4, §11
  P3, §13, §14, §16 and the resolved decisions.

What Goose actually does, reduced to what can transfer to a dynamic,
GC-managed, M:N-scheduled VM:

1. **Reserve big, commit by touch, release by watermark.** Goose maps each
   data stack as one `PROT_READ|WRITE` + `MAP_NORESERVE` region, 2 GB by
   default, with a `PROT_NONE` gap behind it. Growth needs no signal handler
   on POSIX; Windows commits from a vectored handler. If the platform refuses
   a reservation, the size is halved, in whole pages, down to 1 MB, and later
   reservations start at that smaller size. Freeing is a write of the top
   pointer.
2. **Trim is explicit and platform-specific.**
   - Linux: `MADV_DONTNEED`.
   - macOS: `MADV_DONTNEED` "reclaims nothing reliably", so the unused suffix
     is *replaced* with a fresh `MAP_FIXED` anonymous mapping.
   - Windows: `MEM_DECOMMIT`.
3. **Address-space budget is planned, not discovered.** A 32 TB budget caps
   `hardware_threads()` so a full worker pool cannot exhaust it.
4. **Static lifetime analysis puts every growable value on a stack whose
   watermark dies with its scope** (§9.7). This needs static types and
   ownership. Bender gets only the parts an escape analysis can prove,
   always with the GC as the fallback.
5. **Codegen:**
   - difference-constraint bounds-check elimination (§5);
   - destination passing, where the callee builds its result in the caller's
     storage (§6.5);
   - stack tops cached in locals and flushed only where they can be observed
     (§6.10);
   - failures as a direct non-returning path, not unwinding.

What does **not** transfer: Goose has no GC, no first-class fibers and no
`eval`, and every reference's owner is known at compile time. Bender's
escape vectors (§16.2 of the lane design) mean a region can be freed
wholesale only where the runtime already enforces copy semantics (strict
procs, G4) or where the compiler proves non-escape (G3).

---

## 0. What the census says (ranking input)

The full tables are in the census README. The facts that decide priority:

| fact | evidence | consequence |
|---|---|---|
| Frame loops are overwhelmingly short-lived | ttfx decrypt: 95% of objects die before surviving a global collection; scattered 66%; compile-boot 90%; strings 86% | Placing short-lived objects off-heap is the biggest throughput lever. G3a has real work available |
| The frame-loop allocations are constructor opcodes | decrypt: `MAKE_ARRAY` 96.2% of allocations (96% short), each with a second malloc for its data. scattered: `MAKE_TUPLE`/`MAKE_BRACKET_TUPLE` 47.4% (74% short) plus `MAKE_ARRAY` 26.1%. compile-boot: ctor tuples 14.6% (98% short) | G3a must include **arrays** (bounded capacity), not only tuples and structs |
| Scratch GC buffers in C string builders | `bender_buffer(0)` in `string`/`symbol`/`keyword`/`describe`/`string/format`: **18.5%** of allocations in string-heavy code, 18.7% across the non-lazy test suites | G0a is a few-line change with a measured payoff |
| Compiler and marshal scratch | compile-boot: 51% of payload blocks are malloc/free pairs with no collection between (`bender_smalloc`/`srealloc`, bytecode passes). Routed spawn: 756K `bender_smalloc` + 686K buffer inits per 100K spawns | G0b: per-compile and per-marshal watermark arenas |
| Closures dominate closure-heavy code | suite-lazy: function + funcenv 80%; `bender_env_detach` copies are the top payload site in the tests (1.2M) | G3c (flat immutable captures) beats G3a there |
| Global minors almost never run | 0-5 global minors vs 2-112 majors per workload; fiber nursery pressure goes to scoped minors | The young generation does little for single-fiber programs. Arena/page work must be judged at **majors** and **scoped minors** |
| The wave is spawn objects, not per-hop garbage | live at exit: 100% (lanes0), 64% (lanes4) | P3 footprint and pools matter for the wave. G3 does not |
| Lane-off wave is O(N²) in completion-minor marking | 412.8M reallocs at 100K from `bender_drain_env_queue` (gc.c:468, the exact-size realloc at gc.c:488) under `bender_collect_fiber_minor` (ev.c:2825); 58.6 s vs 0.57 s with 4 lanes | P3a removes the walk. Make queue growth geometric regardless (§9 item 0) |
| Large objects are few but heavy | decrypt: 1,685 >512 B allocations, 32.9 MB | G1's page-run class matters for bytes and RSS, not allocation rate |

---

## 1. One substrate: the per-lane reservation (G1 + G2 + P3 + G4 + G3a-v2)

Five items want the same thing: **cheap "which page/zone is this pointer
in" plus pages and stack blocks that can be handed out and trimmed without
libc.** A single per-lane address-space reservation provides all of it.
P3's pools refill from it, G2's stacks are carved from it, G4's regions are
runs inside it, and G3a-v2's fiber arenas are a zone of it. This is the
answer to "two rewrites": there is **one** reservation with zones, and every
item is a client of it.

```
BenderLaneArena (one per BenderVM, i.e. per lane thread)
  base ───────────────────────────────────────────────────────── base+R
  │ zone S: slab pages (4 KiB) │ zone K: stack blocks │ zone L: large runs │ gap │
  │ page_meta[] side table     │ size-classed, pooled │ page-run allocator │ NONE│
```

- **R** (reservation size) defaults to 64 GiB per lane: S 32 GiB, K 16 GiB,
  L 16 GiB. With 64 lanes that is 4 TiB, against 128 TiB of user address
  space on arm64 macOS and x86-64 Linux.
- On refusal, R halves, Goose-style, down to 64 MiB; every later lane starts
  at the smaller size.
- If a zone fills, **the old path takes over**: `posix_memalign` pages plus
  the hash directory. The arena is an accelerator, never a correctness
  dependency.

### 1.1 G1 — slab pages from the reservation

**Goal:**
- O(1) range-and-shift page lookup for `bender_slab_page_for` and the write
  barrier;
- page acquisition without libc;
- actual RSS return of empty pages.

**Sites (HEAD):**
- Page source: `bender_slab_page_alloc`/`free` (gc.c:1374-1392, `posix_memalign`).
- Hash directory: `bender_slab_dir_*` (gc.c:1394-1487).
- `bender_slab_page_for` (gc.c:1489).
- Two lookups per heap store in `bender_gc_barrier` (gc.c:2474, the container
  page at :2559 and the value page at :2620).
- `bender_slab_obj_owner` (gc.c:1547), `bender_gc_scoped_immune` (gc.c:2410),
  `bender_gc_touch`.
- Pages are freed only at clear: `bender_slab_free_pages` (gc.c:1865).
- Majors reset ages: `bender_slab_major_reset`.

**Data structures:**
- `BenderLaneArena { char *base; size_t reserve, s_lo, s_hi, s_top; uint8_t *page_state; uint32_t *page_live; free_page_list; uint64_t committed, trimmed; }`
  hung off `BenderVM` next to `slab_state`.
- `page_state[i]`: 0 never used, 1 live slab page, 2 empty and trimmable,
  3 trimmed.
- The page header stays in-page (`BenderSlabPage` keeps `magic`, `owner`,
  `mixed`, `isolated`, `age`, `dirty`, `bump`, so every reader is unchanged).
  Only *membership* moves to address arithmetic:

  ```c
  if ((uintptr_t)(p - a->base) < a->s_hi - a->s_lo) {
      size_t i = (p - a->base) >> 12;
      if (a->page_state[i] == 1) return (BenderSlabPage *)(a->base + (i << 12));
  }
  return fallback_dir_lookup(p);   /* old path; empty in the common case */
  ```

**Per-page live counts:**
- `page_live[i]++` on every slab handout: bump at gc.c:1808, freelist pop at
  gc.c:1681. `page_live[i]--` in `bender_gc_release` (gc.c:1838).
- After the sweep of a **major** (not a minor; minors leave old garbage on
  purpose), pages with `live == 0` become empty:
  1. Walk the class freelists once (O(free slots)) and drop slots that lie on
     empty pages. This is the cost a trim has to pay.
  2. Unlink the page from `ss->pages[cls]` and clear any `cur[]`,
     `shy_cur[]` or `nursery_cur[]` that points at it. Every fiber's
     `nursery_cur` is reached through the census array (`ss->fibers`).
  3. Push the page onto `free_page_list`.
- Trim policy, a user decision (§10):
  - default: keep `max(64, live_pages/8)` empty pages hot and trim the rest
    at that major;
  - Linux: `MADV_DONTNEED`;
  - macOS: `MADV_FREE_REUSABLE`, or the Goose `MAP_FIXED` replace;
  - Windows: `MEM_DECOMMIT` (the arena reserves with `MEM_RESERVE` and
    commits per 64 KiB chunk).

**Commit:**
- POSIX: reserve RW + `MAP_NORESERVE`, with a `PROT_NONE` gap only at zone
  ends. This is Goose's choice: the kernel commits by touch and no SIGSEGV
  path is involved. Bender's existing grow-on-fault handler (fiber.c:140)
  stays for native stacks only.
- Windows: reserve plus explicit `VirtualAlloc(MEM_COMMIT)` in 64 KiB steps
  at page acquisition, not on fault.

**Shy cursor and mixed pages:**
- Unchanged. `35befbb2` decides *which cursor* a fiber bumps (shy_cur, cur,
  nursery_cur at gc.c:1755-1768); G1 only changes *where a fresh page comes
  from*.
- Shy pages stay stamped owner 0 / mixed, and construction pages keep A3's
  stamping. The rule from §14, "do not undo the hybrid shy cursor by giving
  every small proc a private page", is preserved by construction: G1 never
  creates per-proc pages.
- Mixed pages read owner 0 as before.

**Invariants:**
- **Epoch stamps** (`e7f16ca3`):
  - `bender_clear_all_reachable_bits` (gc.c:2032, called at :3777) walks
    *listed* blocks.
  - Trimming touches only pages with `live == 0`, so no listed block is
    affected.
  - A trimmed page reads back zero-filled. `page_state != 1` must guarantee
    no lookup ever reports it as a slab page, which is why page_state is
    checked before the magic.
- **Owner-0 barrier rule** (`0f9e4264`, gc.c:2624): the barrier still reads
  `page->mixed`/`owner` from the header. Faster lookup does not change the
  rule.
- **Strict export rule** (gc.c:2493-2557): header bits only, untouched.
- **Code-cache pinned pages** (`bender_gc_pin_funcdef_shared`, gc.c:1638):
  - Pinned objects are live, so `live > 0` and their pages are never empty.
  - A pinned page whose objects all die is an ordinary empty page.
- **Lane isolation:**
  - The arena is per-VM. A pointer from another lane's arena fails the range
    check and falls to the directory, exactly as today's per-VM directory
    returns NULL for foreign pages.
  - Debug builds gain an assertion: a global table of lane arenas maps an
    address to its lane id, and `BENDER_PROC_VERIFY` reports a foreign-lane
    dereference.
- **Marshal:** unaffected. It copies values.

**Failure modes:**
1. A stale `cur`/`nursery_cur` on a recycled page leads to double handout.
   Mitigation: unlink and clear at step 2, plus a `page_state` assertion in
   the bump path.
2. A freelist slot left on a trimmed page leads to a write into zeroed
   memory, then corruption.
3. Strict overcommit (`vm.overcommit_memory=2`) charges `MAP_NORESERVE`. The
   halving path and the fallback cover it.
4. `RLIMIT_AS` in containers. Same mitigation.
5. ASan: arena memory is invisible to ASan. Keep `BENDER_GC_ARENA=0` the
   default under ASan builds, as fiber.c already does for growstack.

**Tests (failing first):**
1. **RSS-return:** allocate 200 MB of small tables, drop them, run 2 majors.
   RSS must fall by ≥ 60%. This fails today, because pages are never
   returned.
2. **Barrier/page_for equivalence:** under `BENDER_GC_VERIFY=1`, every lookup
   answers identically through the arena and the directory (a shadow lookup
   in debug builds).
3. **Trim under churn:** suite-gc-stress, suite-gc-slab-pages and
   suite-process-heaps (:108, :139) with `BENDER_GC_ARENA_TRIM=always`.
4. **Refusal path:** `ulimit -v` set below R starts with a halved arena and
   passes suite-gc-minor. With R forced to 1 page, the arena fills
   immediately and the fallback path passes the whole suite.
5. **64 lanes:** `BENDER_LANES=64` wave 100K reports reservations ≤ budget
   and is correct.

**Benchmarks:**
- A new `bench/gc-barrier.ben`: old-table store loop, ns/store. Target ≥ 20%
  faster.
- ttfx scattered/decrypt fps; game loop fps (manual).
- wave 100K/500K/1M at lanes 0/4/11.
- `proc-footprint parked` 100K/300K (must not regress).
- A new rss-flat churn test.
- Census rerun to confirm allocation counts are unchanged.

**Kill switch:** `BENDER_GC_ARENA=0` (use the directory),
`BENDER_GC_ARENA_TRIM=0|major|always`, compile-time `BENDER_NO_GC_ARENA`
(32-bit, iOS).

**Risk:** medium. The page lifecycle is the UAF-history subsystem, and the
free-page recycle is new.

**Rollback:** `git revert` of the G1 commits. The kill switch keeps the
directory path live in every build, so a field rollback is the environment
variable.

### 1.2 G2 — value stacks carved from zone K

**Goal:**
- no malloc per fiber stack;
- no realloc *move* for stacks that grow;
- shrink parked stacks;
- never one mmap per fiber.

**Sites:**
- Allocation: `array_allocate` (fiber.c:544).
- Growth: `bender_fiber_setcapacity` (fiber.c:697-707) via push/funcframe
  (fiber.c:716-760, 772-790, 912-990).
- Free in deinit: gc.c:853 `bender_free(f->data)`.
- Proc and ev fibers request 16 and 64 slots (proc.c:3283; ev.c:4853),
  clamped to ≥ 32.

**Census input:**
- Value-stack growth traffic is small: about one `funcframe_tail` realloc
  per proc in the wave and none in the frame loops.
- The value of G2 is therefore **footprint and malloc avoidance for P3**,
  not "never move".

**Design (two tiers, the shy-cursor idea applied to stacks):**

1. **Small tier, pooled.** Classes of 32/64/128/256 slots (256 B to 2 KiB)
   are carved from zone-K pages, 16 × 256 B per page for class 32. They are
   recycled through P3's per-lane pool (§2) and grow by **copy into the next
   class**, the same semantics as today's realloc: every reference into the
   stack is an index (gmp §2.2).
2. **Large tier, reserved slot.** A fiber whose stack outgrows 2 KiB "earns a
   slot": a fixed 1 MiB virtual window in zone K. Growth inside the window is
   in place, a bump of capacity with no copy, so slot addresses are stable.
   Beyond 1 MiB it falls back to malloc+copy, today's behavior.
   - Windows are handed out from a free list.
   - 16 GiB / 1 MiB = 16K concurrent large stacks per lane. On exhaustion,
     malloc.
3. **Shrink while parked** (gmp §2.3 rule): only when
   `suspend_mode == 0 && shared_stack && status pending`.
   - Small tier: copy down a class at the owner's major when
     `capacity > 4 × max(stacktop, 32)`.
   - Large tier: `MADV_DONTNEED`/`MADV_FREE_REUSABLE` on the window above
     the top page. This is the Goose trim, applied per window.

**VMA limits:** zone K is one mapping. There is no per-fiber mmap or
mprotect, so Linux `vm.max_map_count` (65,530) is never approached.
`madvise` does not split VMAs on Linux. The macOS `MAP_FIXED` replace does
create map entries, so on macOS shrink uses `MADV_FREE_REUSABLE`.

**Invariants:**
- gmp §13 invariant 5 (shrink only with no C frames).
- Invariant 4 (a pooled G holds `data == NULL` or a pool-class buffer).
- The C-argv rule (an argv into `fiber->data` dies on growth) is unchanged,
  because the small tier still moves.
- Marshal (marsh.c:215) reads `fiber->data` by index and is unaffected.
- `debug/stack` reads slots (debug.c:343) and is unaffected.
- Native executors cache `s = f->data + f->frame` and re-derive it after
  calls, unchanged.

**Failure modes:**
1. Freeing a stack into the wrong class.
2. Shrinking a fiber with a live C frame. Assert on `suspend_mode`.
3. An env still attached (`offset > 0`) to a recycled stack. Recycle only on
   DEAD, where every env is detached (gmp §4.3); errored or killed fibers
   keep their stack until sweep.

**Tests:**
1. 300K parked `(fn [] (proc/recv))`: marginal B/proc drops by the malloc
   header and slack. Expect ~16-32 B.
2. A deep-recursion fiber (10K frames) promotes to a window; stack addresses
   are stable across growth (debug hook); capacity grows with zero copies
   (counter).
3. A parked proc after a deep excursion shrinks at the next major (fails
   today: no shrink).
4. suite-native-fiber, suite-fiber-capture, suite-marsh, suite-debug.

**Benchmarks:** `proc-footprint parked`, `spawn-exit-scaling` (pool hit
rate > 90%), wave, a deep-recursion microbench.

**Kill switch:** `BENDER_STACK_POOL=0` (malloc as today),
`BENDER_STACK_WINDOWS=0`.

**Risk:** low-medium. **Rollback:** revert; the kill switch.

---

## 2. Lane P3, expressed on the substrate

P3 as already designed (gmp §3.3, §4.3, §11 P3, §16):

- the ~1.1 KB target per live parked proc;
- lazy `:down`;
- `BenderFiberGC` side struct, P3a/P3b;
- G/proc/stack pools with batch refill, trim at GC, and safe reset;
- eager stack release on DEAD.

The substrate changes only *where pool refills come from*.

| P3 piece | today's plan (gmp) | on the substrate |
|---|---|---|
| **P3a**: skip the completion minor for unattached procs (ev.c:2825) | one condition | unchanged, and now also the fix for the census's lane-off O(N²) (the `bender_drain_env_queue` walk) |
| **P3b**: `BenderFiberGC { gc_owner, nursery_cur[8], gc_nursery_bytes, gc_minor_blocks, heap_lists[3] }`, global filing until 4 KiB, global young accounting | gmp §16.3 option C | `BenderFiberGC` comes from a zone-S page carved into 128 B records (the pool's own class), not the 512-class slab. The fiber shrinks 400 → ~264 B (384 class), −128 B |
| cold fiber ext (native-stack, `saved_*`, ev fields) | lazy `BenderFiberExt` | same, from the pool |
| G pool, batch 32 | 32 G structs from fresh 384-class slab pages | a batch is one fresh zone-S page run, so G structs of one batch sit together and the page is reclaimable whole when the batch dies (G1 live counts) |
| stack pool | "one 8 KiB chunk carved into 32 × 256 B stacks" | exactly G2's small tier, a zone-K page run |
| trim at GC | `max(0, n − max(batch, g_hi/4))` at each lane major | the same rule. Released entries go back to the arena, and empty pages are trimmed by G1 in the same major. One trim pass, not two |
| mailbox embedded in the proc | 192 class | unchanged (slab) |
| lazy sup (`:down` from `exit_reason`) | P3 | unchanged. It is also G4's prerequisite: the sup event is the largest unbarriered fiber escape |

**Reset on reuse:** gmp §4.3's field list stands. The substrate adds:
1. A pooled G's `BenderFiberGC` is returned **after** the `heap_lists` splice
   (gc.c:801-820). Its `gc_owner` is fresh at the next attach (gmp §13
   invariant 3).
2. A pooled G must be **unlinked from the P2 park list** (proc.c:2698-2722,
   `bender_parked_head`) before reuse. A DEAD proc is never parked, so assert
   `park_prev == park_next == NULL`.
3. A pooled stack carries no env (DEAD only).

**Footprint arithmetic** (gmp §3.2 → §3.3) is unchanged. G2 removes the
malloc header and slack of the value stack and the `pending-reader` node;
P3b removes 128 B from the fiber. The ~1.1-1.2 KB estimate stands.

**Tests:** gmp §11 P3 and §16.7 as written, plus G1 test 1 (RSS-return) run
on proc churn: after 1M spawn/exit and 2 majors, RSS is back within 10% of
the post-boot baseline. This fails today.

**Kill switch:** `BENDER_GC_LAZY_ATTACH=0|minor-only`, `BENDER_PROC_POOL=0`,
`BENDER_SUP_EAGER=1` (as designed) plus the G1/G2 switches.

**Order inside P3:** P3a → P3b → pools (on plain slab) → move refills onto
the arena once G1 lands. Pools must not wait for G1. They are written
against a `bender_lane_page_get()` interface whose first implementation is
`posix_memalign`.

---

## 3. G0 — watermark scratch in C core functions

**Goal:** stop allocating GC objects and mallocs that a C function uses only
as scratch.

**G0a: temp GC buffers** (census: 18.5% of string-heavy allocations).

- **Sites:**
  - `bender_core_describe`, `bender_core_string`, `bender_core_symbol`
    (`bender_buffer(0)` at corelib.c:325, 336, 347), `keyword` and
    `expand-path` (same pattern);
  - `cfun_string_format` (string.c:582).
- **Fix:** each builds into a GC `BenderBuffer`, then copies it into a
  string. Use a C-stack `BenderBuffer` with `bender_buffer_init` /
  `bender_buffer_deinit`, exactly as `JOP_MAKE_STRING` already does
  (vm.c:3137).
- **Failure mode:** `bender_to_string_b` can call a user `tostring` method
  (abstract types), which can panic or collect.
  - A collection is harmless: the stack buffer is invisible to the GC and
    holds bytes, not values.
  - A panic leaks the buffer's malloc'd data, which is today's
    `JOP_MAKE_STRING` behavior.
  - To avoid even that leak, route the data through a **scratch watermark**
    (G0b) so panic recovery frees it.

**G0b: a per-VM scratch arena with watermarks** (census: compiler payload
51% transient; routed spawn smalloc/srealloc 1.1M per 100K spawns).

- **Sites:**
  - `bender_smalloc`/`srealloc`/`sfree` (gc.c:4044 on), used by the compiler
    (`benderc_*`, the `bender_bytecode_*` passes) and by marshal
    (`bender_proc_spawn_routed`, `unmarshal_one_*`);
  - `bender_v_*` vectors in the compiler.
- **Data:** `BenderScratchArena { char *base, *top, *limit; }` per VM. A
  watermark is `char *`.
- **API:**
  - `bender_scratch_mark()` / `bender_scratch_reset(mark)`, called at
    compile entry/exit (`bender_compile_lint`, compile.c:1548) and at
    marshal/unmarshal entry/exit;
  - panic recovery (`bender_try` landing) resets to the mark saved in the
    try frame.
- **Storage:** chunks from zone L when G1 exists, malloc chunks before.
- **Invariant:**
  - Scratch never holds the only reference to a GC value. The existing rule
    is the one Phase 2a fixed by pinning ("scratch lifetimes belong to their
    C scopes", gc.c note in `bender_collect_body`).
  - The arena is not scanned. Any Bender value stored in scratch must also
    be rooted (`benderc_pin`), as today.
- **Failure modes:**
  - A `srealloc` of an old block in the middle of the arena. Fall back to
    malloc for non-top reallocs; the census shows `srealloc` dominates
    compile, so measure the top-hit rate first.
  - A nested compile (macro bodies compile inside compile). Watermarks nest
    LIFO naturally.

**Tests:**
1. A `string`/`describe`/`format` loop: GC allocations per call drop from
   2 to 1, counted with the census patch.
2. A panic inside a `tostring` method in a loop of 1M: RSS flat (G0b).
3. suite-string, suite-compile, suite-marsh, suite-pp; compile-boot output
   identical.
4. The routed-spawn suite under `BENDER_GC_VERIFY`.

**Benchmarks:** census workloads (strings, compile-boot, wave lanes4), ttfx
fps, compile time of boot (`make` bootstrap time).

**Kill switch:** G0a needs none (a pure refactor; revert to roll back). G0b:
`BENDER_SCRATCH_ARENA=0`.

**Risk:** G0a low; G0b medium (panic paths).

---

## 4. G4 — regions for strict (spawn-isolated) procs

**Why ordinary procs cannot** (gmp §16.2): their objects escape through
unbarriered C sinks:

- the sup event → fiber → `last_value`;
- monitors, `proc/register`;
- plain `ev/chan` (shared by reference);
- resume values, `exit_reason`, shared env chains;
- owner-0 container stores (now recorded by `0f9e4264`, but recorded is not
  forbidden).

No mechanism proves "nothing escaped". Region option A was rejected for slab
pages (§16.3).

**Why strict procs can:**
- The export rule panics on any strict→shared table or array store
  (gc.c:2493-2557) and on strict values pushed into non-copying channels
  (ev.c `bender_channel_push_with_lock`).
- Messages and spawn entries copy.
- They already own pure private pages (exempt from the shy cursor,
  gc.c:1755) and have a per-proc major (`bender_collect_process`, gc.c:3461).

What remains at death is a short, closed list:
1. `last_value`;
2. `exit_reason`;
3. the sup event, which lazy `:down` removes (the resolved decision);
4. stack traces / `debug/stack` of an errored fiber;
5. ev-queue entries, timers and the named registry. These hold the fiber or
   proc, which are global objects, not region objects.

**Design:**
- A strict proc's pages come from a **region**: a chain of zone-S page runs,
  64 KiB chunks, owned by the proc. They are still ordinary slab pages, with
  owner = the proc's gc_owner and isolated = 1, so every existing reader is
  unchanged.
- **GC only past a budget:** while the region is below
  `BENDER_STRICT_REGION_BUDGET` (default 256 KiB), the proc's nursery
  pressure triggers nothing. Above it, `bender_collect_process` runs as
  today.
- **At death:**
  1. Copy `last_value` and `exit_reason` out of the region by marshal-copy
     into the lane's shared heap. This is a semantics change: they become
     copies (§10).
  2. Under `BENDER_GC_VERIFY`, mark from all roots and assert that no region
     object is reached.
  3. Free the region wholesale: no per-object sweep. Finalizers are run by
     walking the proc's `heap_lists` for abstract types only, because
     abstracts with finalizers can live there.
  4. The fiber object itself is global (fibers file globally) and dies
     normally.

**Invariants:**
- The export rule must stay complete. A new C sink that stores strict
  values unbarriered is a UAF.
- Epoch stamps: region objects are on the proc's `heap_lists`, and a
  wholesale free drops the lists with the pages, so nothing stale remains
  listed.
- The code cache: defs are pinned shared and are never region objects (def
  installation never allocates under a proc's `gc_alloc_ctx`, §16.4 rule).
- P2 park list: unlink at death.
- Lane isolation: a region belongs to one lane, and strict procs do not
  migrate (P6 excludes them).

**Failure modes:**
1. An unaudited sink: `debug/stack` tables built from a dead fiber's slots.
   Copy, or refuse for strict fibers after death.
2. Abstract finalizers in the region (they must still run).
3. `fiber/current` captured by a non-strict fiber, then
   `(fiber/last-value f)` read after death. Covered by the copy-out.

**Tests:**
1. Spawn-isolated 100K procs, each allocating 100 KiB and exiting: zero
   per-proc sweeps (counter), RSS flat. Fails today: sweeps run.
2. An escape-attempt matrix (each §16.2 row), done from a strict proc,
   either panics (export rule) or survives death (copy-out) under
   `BENDER_GC_VERIFY=1` and ASan.
3. suite-proc's P3.3 export tests, suite-process-heaps.

**Benchmarks:** strict-proc spawn/exit churn (new); agents-lanes with
`:isolated`.

**Kill switch:** `BENDER_STRICT_REGION=0` (today's per-proc major).

**Risk:** medium-high (the soundness rests on the export rule).

**Census note:** none of the measured workloads uses strict procs. G4's
benefit is unmeasured and depends on adoption. It is ranked last in the
memory track.

---

## 5. G3 — compiler escape analysis

### 5.1 G3-pre: a report-only pass (do first)

The census gives the short-lived fraction (necessary), not the
**provably non-escaping** fraction (what the compiler can use).

- Add the analysis as a lint-mode pass in
  `bender_bytecode_optimize_for_analysis` (bytecode.c:1754, after
  `movopt_full`/`dead_code`) that only *counts* candidate `MAKE_*` sites by
  verdict.
- Run it on ttfx, boot.ben and the suites.
- **STOP GATE:** if fewer than ~30% of the short-lived constructor
  allocations in ttfx are provable, G3a-v1 drops to low priority and G3c
  goes first.

### 5.2 G3a — non-escaping `MAKE_TUPLE`/`MAKE_STRUCT`/`MAKE_ARRAY`

**Goal:** avoid heap allocation for constructor results that provably die
with the frame or iteration.

**Sites:**
- VM arms `JOP_MAKE_ARRAY` (vm.c:3064), `MAKE_TUPLE`/`BRACKET` (vm.c:3072),
  `MAKE_STRUCT` (vm.c:3122), `MAKE_TABLE` (vm.c:3107).
- Precedent `JOP_MAKE_SCRATCH_TUPLE` (vm.c:3085; compiler
  `benderc_tuple_scratch`, compile.c:996-1040; commit `3e2abcc1`).
- Constant folding in `benderc_maker` (compile.c:900).

**Escape rule (intra-procedural, per FuncDef, over bytecode):** a
constructor's destination slot (and its `movn`/`movf` copies) may only be
read by:
- `get`/`geti`/`in`/`length`/`next`;
- comparisons;
- `push` into a call whose callee is a *summarized non-retaining* function
  for that argument position (G3b);
- `pusha` (spread copies the elements) into the same.

Every other read is an escape:
- `ret`, `put`/`puti` as a *value*;
- `set-upvalue`, capture by `CLOSURE` (the slot is in `closure_bitset`);
- `signal`/`yield`/`resume`/`propagate` operands;
- error values;
- a push to an unknown callee.

Loops: a site that re-executes while its previous result is still live (the
slot is live at the back edge) is reused only if it is dead at re-entry.
This needs slot liveness, which `movopt_full` already computes per block.

**Two lowerings:**
- **v1, per-site reuse:** generalize `MAKE_SCRATCH_TUPLE` into
  `MAKE_SCRATCH_{TUPLE,STRUCT,ARRAY} dst, scratch`. Each site owns a reserved
  register above `ra.max`, holding a mutable backing object reused across
  executions in one activation.
  - Tuples need a *mutable* backing because tuples are immutable to user
    code. Today's scratch tuple is an array handed only to FFI aliases. A
    reusable tuple must be a real tuple object that user code reads as a
    tuple, so v1 reuses a **tuple of the same length** and rewrites its
    elements.
  - That is sound only because nothing else holds it (the escape proof) and
    because tuple hashes are cached in the header: reset the cached
    hash/sourcemap on reuse.
  - Arrays reuse capacity, as `MAKE_SCRATCH_TUPLE` does.
  - Cost: one heap object per site *per activation* instead of per
    execution. That is a win for loops inside one function, none for callees
    invoked per element.
- **v2, fiber arena:** a per-fiber bump arena in zone K (G1/G2 substrate).
  - Entry saves the top into a reserved slot (`JOP_ARENA_MARK s`). Every
    return path and tail call resets it (`JOP_ARENA_RESET s`). A
    `bender_try` landing resets to the catching frame's saved mark.
  - Constructors allocate there. That covers callees invoked per element
    and needs no frame-header change (`BENDER_FRAME_SIZE` stays 4).

**The epoch-stamp trap (must design around):**
- Marking stamps the header with a 4-bit epoch (gc.c:191-200) and sweeps
  zero the stamps of *listed* survivors (gc.c:985, 1022, 1041). Majors
  pre-clear listed blocks (gc.c:3777, `e7f16ca3`).
- An arena object is on **no list**. Its stamp is never cleared, so after
  15 collections a stale stamp equals the current epoch.
- `bender_mark` then early-returns ("already marked") and the object's heap
  children are not traversed. They are freed while reachable: UAF.

Two sound fixes:
1. **Never stamp arena objects.** `bender_mark` checks "in a fiber-arena
   zone" with the G1 range test and *always traverses* them without
   stamping. This is sound for tuples and structs, which cannot form cycles
   through themselves, being immutable and built from existing values.
   Arrays can (`(put a 0 a)`), so arrays need option 2, or the escape rule
   must forbid storing an array into itself, which it does: a put of the
   array as a value is an escape. Option 1 is then sound for all three.
   The traversal cost is bounded by the live arena.
2. **List the arena:** keep a per-fiber list of arena objects that the sweep
   walks, zeroing survivors' stamps and dropping the list at reset. Simpler
   to reason about, costs a link per object.

**Choose 1.** It needs G1's range check, which is the reason v2 is ordered
after G1. v1 is stamped like any heap object (it *is* a heap object), so it
has no trap.

**Other invariants:**
- **Barrier:** a put into a local array calls `bender_gc_barrier`, and
  `bender_slab_page_for` answers NULL for arena memory, so the barrier
  returns early. That is sound because arena objects are always traversed.
- **Owner-0 rule:** unaffected (no slab page).
- **Strict export:** arena objects carry no `ISOLATED` bit and cannot escape
  by construction.
- **Marshal:** marshal of a local is a push to `marshal`, a non-retaining
  cfunction (it copies). The arena object is read only.
- **Debugger:** `debug/stack :slots` (debug.c:343) copies frame values into a
  heap array, which is an escape at runtime the compiler cannot see.
  Disable G3a under optimize level 0, under breakpoints and under
  `debug/step`, or make `debug/stack` deep-copy arena values.
- **Native executors and AOT tools:** they must learn the new opcodes:
  - the verifier `bender_verify` (bytecode.c:1807);
  - asm/disasm;
  - the `native_structure_matches` allowlist;
  - `tools/infer.ben`/`callgraph.ben`/`loop-executor.ben` opcode tables.

**Failure modes:**
- A missed escape edge, which means UAF. Mitigation: a `BENDER_GC_VERIFY`
  mode that reruns the escape verdict at runtime by poisoning arena objects
  at reset.
- Debugger interplay; tail-call resets; coroutine yield mid-frame. A yield
  is a call to `yield` with values: the frame stays live, so the arena stays
  live too, because it is the fiber's.

**Tests:**
1. A ttfx-like loop building `[x y]` per iteration and passing it to `get`
   and `+`: zero GC allocations per iteration (census counter). This is
   expected to fail before.
2. The escape matrix: each escape vector above must keep heap allocation
   (a disasm assertion).
3. 16+ collections (epoch wrap) with arena tuples holding young heap
   children under `BENDER_GC_VERIFY=1`. This must fail if v2 option 1 is
   disabled (proves the trap is real).
4. Error unwinding through frames with arena objects.
5. suite-compile, suite-callgraph, suite-native-*, executor build mode.

**Benchmarks:** ttfx decrypt/scattered fps, compile-boot time, census
workloads (expected: scattered −30-45% allocations, decrypt up to −90% if
`@[...]` sites prove local), and the barrier bench (unchanged).

**Kill switch:** `(setdyn *escape* false)` or optimize level < 2 disables
the pass at compile time; `BENDER_ESCAPE=0` at runtime makes the new
opcodes allocate on the heap (same semantics).

**Risk:** medium (v1), high (v2).

### 5.3 G3b — per-FuncDef parameter escape masks and core summaries

**Data:** `uint32_t param_retains` on `BenderFuncDef`. Bit i set means
param i may be retained (stored, returned, captured, or passed to a
retaining position). Params ≥ 32 and varargs are always "retains".

**Computation:** the same pass as G3-pre/G3a, run per FuncDef. A fixpoint
over `def`-bound constant callees is possible inside one compilation unit
(callees are compiled first; forward references fail compilation anyway).

**Marshal:**
- **Never trust a marshaled mask.** Marshal input is untrusted, and a forged
  "non-retaining" bit is a UAF.
- Options: (a) do not marshal the mask, and recompute it at unmarshal in a
  verifier-like pass over the bytecode, which is linear; or (b) treat
  unmarshaled defs as all-retaining.
- Take (b) first and (a) later. The mask is a private optimization field,
  so the marshal format does not change.

**Verifier:** `bender_verify` checks only that the field is consistent with
the arity (bits above arity are clear).

**Redefinition:** with `*redef*`, defs resolve as REF slots (compile.c:383-393)
and no summary is used. Without it, callee constants are fixed. A later
`def` of the same name makes a new FuncDef and does not change existing
call sites.

**Audited non-retaining cfunctions** (for the argument container itself;
returning or storing its *elements* is fine, because elements are heap
values). This is an initial list; each entry needs a code read and a pin
test:

- `length`, `get`, `in`, `=`, `<`/`>`/compare family, arithmetic;
- `string`/`describe`/`string/format`/`print`/`printf`/`eprint`, which read
  only;
- `buffer/push-string`, `buffer/push` (copies bytes);
- `apply` (spreads elements; the container is not retained);
- `tuple/slice`/`array/slice` (new container; elements copied);
- `marshal` (copies);
- `math/*`, `keys`/`values`/`pairs` (new array of elements).

**Excluded:** `put`, `array/push`, `table/setproto`, `ev/give`, `proc/send`
(copies cross-lane but *shares* same-VM: retaining), `setdyn`, `yield`,
`resume`, `error`, `fiber/new`.

The list lives as a flag in the cfunction registration table
(`bender_core_cfuns`), so the compiler reads it by pointer identity, as
string folding does (compile.c:770).

**Tests:** pin tests per summarized cfunction (a deliberately retaining
wrapper must not be summarized); marshal round-trip treats defs as
retaining.

**Kill switch:** shares G3a's.

**Risk:** medium. A wrong summary is a UAF, which is why every row needs a
test.

### 5.4 G3c — closure classification (flat immutable captures)

**Census:**
- suite-lazy: 80% of allocations are function + funcenv;
- `bender_env_detach` (fiber.c:835) is the top payload site in the tests,
  1.2M malloc'd frame copies;
- strings and compile-boot: closures 9-11%.

**Classes:**
1. **Flat:** every captured variable is immutable (`def`, never
   `set`/`var`). Copy the captured values into the `BenderFunction` at
   `CLOSURE` time (vm.c:2696). This means no `BenderFuncEnv`, no lazy env
   capture and no detach copy at frame pop.
   - New upvalue load: `JOP_LOAD_UPVALUE_FLAT A idx`.
   - `JOP_SET_UPVALUE` is impossible by construction.
2. **Local:** non-escaping (G3b-style) and called only within the frame.
   The closure and its env may use the G3a arena (v2), and frame pop skips
   the detach for its env.
3. **Shared/mutable:** today's `(fiber, offset)` env, unchanged.

**Sites:**
- `benderc_resolve` (compile.c:326-488) knows which symbols are captured
  (`pair->keep`) and whether they are mutable (`BENDER_SLOT_MUTABLE`).
- `benderc_fn` (specials.c:1252).
- `JOP_CLOSURE` (vm.c:2696).
- Marking of functions (`bender_mark_function`, gc.c:532; it must mark the
  inline values).
- Marshal of functions (new `LB_FUNCTION_FLAT` tag; this **is** a marshal
  format change, versioned).
- debug.c env display; `tools/infer.ben`/`callgraph.ben` (they resolve
  `ldu` by upvalue index, so they need the flat variant).

**Invariants:**
- Semantics are identical only for immutable captures.
- A closure capturing a `var` stays classic.
- The macro-time compiler (compiling inside a fiber) sees the same rules.

**Failure modes:**
- A missed mutation through `set` on a captured `def`. That is impossible:
  `set` on a def is a compile error.
- The debugger expecting `funcenv` objects.
- Marshal compatibility with older images (version tag).

**Tests:**
1. suite-lazy: allocations −40% (census), output identical.
2. A closure capturing a var still observes later sets.
3. Marshal round-trip of flat closures across lanes (spawn entry).
4. suite-debug env display.

**Benchmarks:** census `tests-lazy-only`, `strings`, `compile-boot`; spawn
µs (spawn marshals 3 functions + 3 funcenvs per proc in the spawn census:
flat closures shrink that too).

**Kill switch:** `(setdyn *flat-closures* false)`.

**Risk:** medium (it touches marshal format and the tools).

---

## 6. G5 — AOT techniques from Goose

These are independent of the memory track and matter only for `--aot
--native`.

1. **Difference-constraint bounds-check elimination** (Goose §5:
   `l <= r + c` facts over bases, Bellman-Ford over ≤ 200 facts, generations
   on kill).
   - Replaces the positional `for i 0 (len a)` proof in `tools/callgraph.ben`
     ("counted loops", aot-notes.md §3).
   - Removes the OOB `abort()` guards that are provably dead, and the `< 0`
     half kept as defense in depth.
   - Site: `tools/callgraph.ben` flow-check and emission (≈2108, `emit-fn-c`).
   - Gate: byte-identical parity, plus a soundness fuzzer.
   - Risk low, benefit modest.
2. **Top-pointer caching** (Goose §6.10).
   - Tier B executors already compute `s = f->data + f->frame` at entry.
   - Extend it to `stacktop` and the G3a arena top, and flush only before
     calls that can grow the stack (`bender_native_call_enter`,
     vm.c:510-590).
   - Needs a `SyncReach`-style rule: any call → flush.
3. **Destination passing** (Goose §6.5).
   - Kernels returning `:array` are refused today ("kernel-to-kernel calls
     refuse `:array` returns", ttfx README; aot-notes §3).
   - The caller passes a destination array (or a G3a arena slot) and the
     callee writes in place. This unlocks native chains such as ttfx's
     randbelow step+pack.
4. **Error flags instead of `abort`/longjmp in kernels.**
   - Tier A kernels abort on OOB and on PGO-domain exits (aot-notes §7
     divergences).
   - Return a status word (`BENDER_KERNEL_DEOPT`) and let the wrapper fall
     back to the boxed definition at the call. That turns two documented
     divergences (OOB abort, nonneg-domain abort) into exact boxed semantics.
   - Tier B already does this (`NX_EXIT`).

**Kill switches:** per-feature `--aot` flags. **Rollback:** tool-only commits.

---

## 7. Invariants checklist (every item, every commit)

| invariant | where | which items must re-check it |
|---|---|---|
| Epoch stamps: zeroed on survivors, floaters and quarantine; pre-cleared for listed blocks at majors (`e7f16ca3`) | gc.c:191-200, 985, 1022, 1041, 2032, 3777 | G1 (trim only `live == 0`), G3a-v2 (never-stamp or list), G4 (wholesale free drops lists) |
| Owner-0 barrier rule: a young owned value stored into an owner-0 container is recorded under the **value** owner's xfb bucket (`0f9e4264`) | gc.c:2624 | G1 (lookup equivalence), P3b (unattached = owner-0 filing) |
| Strict export rule: strict→shared stores panic; non-copying channel pushes panic | gc.c:2493-2557; ev.c channel push | G4 (soundness basis), G3a (arena objects carry no isolated bit) |
| P2 park list: parked procs on `bender_parked_head`, not `vm.roots` | proc.c:2698-2722, `bender_mb_park_reader` proc.c:2972 | P3 pools (unlink before reuse), G4 (unlink at death) |
| Code-cache pinned pages: cached defs pinned shared (pages flip mixed) | gc.c:1600-1640 (`bender_gc_pin_funcdef_shared`) | G1 (pinned objects keep pages non-empty), G4 (defs never region objects) |
| Lane isolation: only the owning lane thread dereferences its heap (gmp §13.1) | per-VM `slab_state`, TLS `bender_vm` | G1 (per-VM arena; foreign-lane assert), G2, G4 |
| Marshal copies; unmarshaled data is untrusted | marsh.c | G3b (never trust masks), G3c (versioned flat tag) |
| Shy cursor: small fibers share owner-0 pages (`35befbb2`); never give every small proc a private page (§14) | gc.c:1755-1768 | G1 (page source only), G4 (strict procs only) |
| Value stack shrink only when parked with no C frames | gmp §13.5 | G2, P3 |

---

## 8. Benchmarks (shared harness)

| bench | measures | items |
|---|---|---|
| `bench/cross-runtime/wave.ben` 100K/500K/1M at lanes 0/4/11, `wave-fenced.ben` | spawn µs, hop µs, RSS | P3, G1, G2 |
| `bench/proc-footprint.ben parked` 100K/300K | marginal B per live proc | P3, G2, G1 |
| rss-flat (new): 1M spawn/exit, then 2 majors; RSS vs post-boot | memory returned | G1, P3 |
| `bench/spawn-exit-scaling.ben`, `spawn-only-chain.ben` | spawn curve ≤ N^1.11, pool hit rate | P3, G2 |
| ttfx decrypt/scattered `--bench` (22×78, seed 42); game loop fps (manual, GUI) | frame throughput | G0, G3, G1 |
| `bench/gc-barrier.ben` (new): stores into old tables/arrays, ns/store | barrier and page_for cost | G1 |
| census rerun ([run-census.sh](../../bench/results/alloc-census-fb62f304/run-census.sh)) | allocation counts and short-lived share per workload | G0, G3 |
| compile-boot wall time; `make` bootstrap time | compiler scratch | G0b, G3 (pass cost) |

Method: the rules of proc-spawn-scaling.md:684-710. Use curves, not points;
attribute by collection kind and by collecting fiber; set
`BENDER_NO_PROFILE=1`; check swap; interleave paired runs.

---

## 9. Recommended order

**Memory track (P3 + G1 + G2 + G4):**

0. **Now, independent:** geometric growth in `bender_drain_env_queue`
   (gc.c:488). It is a one-line constant-factor fix for the census's top
   realloc site (lane-off wave, suite-lazy).
1. **P3a.** Skip the completion minor for unattached procs. This removes the
   lane-off O(N²).
2. **P3b.** `BenderFiberGC`, global filing below 4 KiB, global young
   accounting.
3. **P3 pools + lazy sup + cold ext**, written against
   `bender_lane_page_get()` with a malloc implementation. G2's small stack
   tier *is* the P3 stack pool. → ~1.1 KB per live proc.
4. **G1 arena.**
   - 4a: page source + range lookup. Measure barrier and page_for; this
     alone justifies or kills G1.
   - 4b: live counts + empty-page trim at majors (rss-flat).
   - 4c: pools refill from the arena.
5. **G2 large tier** (reserved windows) and parked shrink, *only if* a
   workload shows deep-stack or realloc cost. The census shows little
   (skippable).
6. **G4 strict regions**, *only after* lazy `:down` and only if a strict-proc
   workload exists. Unmeasured today (skippable).

**Compiler/C track (G0/G3/G5), independent of the memory track:**

1. **G0a temp buffers.** Small, measured 18.5% in string-heavy code.
2. **G3-pre report pass** with its stop gate.
3. **G3c flat closures** if closure-heavy code matters (suite-lazy 80%), or
   **G3a-v1 per-site reuse** if G3-pre shows ≥ 30% provable constructor
   sites in ttfx. Both may proceed; G3a-v1 is smaller.
4. **G3b masks + cfunction summaries.** They multiply G3a's and G3c's reach.
5. **G0b scratch arena** (compiler and marshal).
6. **G3a-v2 fiber arena.** It needs G1's range test for the never-stamp rule.
7. **G5**, by AOT need: destination passing and deopt flags first (they
   unblock ttfx kernels), then BCE, then top caching.

**What the census says can be skipped or deferred:**
- G2's large tier: value-stack growth traffic is ~1 realloc per proc.
- G4: no workload uses strict procs.
- G3 for the wave: zero constructor allocations there.
- G1's allocation-rate benefit (page acquisition is rare). G1 must be
  justified by barrier lookup cost and RSS return, so step 4a measures that
  first.

---

## 10. Decisions the user must make

1. **Arena budget and fallback.** 64 GiB per lane by default, halving on
   refusal down to 64 MiB, then the malloc-page fallback (recommended). The
   alternative is to fail hard when the reservation is refused. Is a compile
   option that removes the arena (32-bit, iOS) acceptable as the only
   behavior there?
2. **RSS trim policy.** Automatic at majors with a hot reserve (recommended,
   `max(64, live/8)` pages), or only through an explicit `(gc/trim)` API like
   Goose's `os.trim_memory`. On macOS, use `MADV_FREE_REUSABLE` (cheap, RSS
   accounting lags) or Goose's `MAP_FIXED` replace (exact, more expensive).
3. **G0a panic behavior.** Accept leaking the scratch bytes on a `tostring`
   panic (today's `JOP_MAKE_STRING` behavior), or wait for G0b's watermark.
4. **G3 default.** On at optimize ≥ 2 only (recommended) or at ≥ 1. Should
   `debug/stack :slots` deep-copy arena values (keeps G3a on under
   debugging), or should debug modes disable G3a?
5. **G3c marshal format.** A flat-closure tag changes the image format:
   accept a version bump, or keep flat closures lane-local and marshal them
   back as classic env closures (slower spawn, no format change).
6. **G4 semantics.** Should a dead strict proc's `last_value` and
   `exit_reason` become **copies** (needed for wholesale free)? Or skip G4.
7. **G2 promotion threshold.** Small pooled stacks up to 2 KiB, a reserved
   1 MiB window above that, or no large tier at all (the census suggests
   none).
8. **Order between tracks.** The recommended order runs G0a and G3-pre in
   parallel with P3a/P3b, since they touch different files (corelib/string
   and bytecode.c vs gc.c/ev.c). Is that acceptable given the one-agent-on-src
   rule?

### Resolved decisions

The user decided each question above:

1. **Arena:** 64 GiB per lane, halving on refusal down to 64 MiB, then the
   malloc-page fallback. 32-bit and iOS builds run without the arena.
2. **Trim:** automatic at majors, keeping a hot reserve. The macOS method
   (`MADV_FREE_REUSABLE` vs a `MAP_FIXED` replace) is chosen by benchmark.
3. **G0a:** accepted. A `tostring` panic leaks the scratch bytes, matching
   `JOP_MAKE_STRING` today.
4. **G3 under debugging:** debug modes and optimize level 0 disable G3a, so
   the debugger always sees ordinary heap objects. The default optimize level
   is still the recommended ≥ 2.
5. **G3c:** no format change. Flat closures stay lane-local and are converted
   back to classic env closures at the lane boundary.
6. **G4:** skipped for now. Revisit when real code uses strict procs.
7. **G2:** do the large tier. Stacks above 2 KiB are promoted into a reserved
   1 MiB window.
8. **Order:** strictly one implementing agent at a time. The two tracks run
   in sequence, not in parallel.

## Implementation status (memory track)

Baseline for every measurement: `30a6cc18`.

- **Step 0, GC_VERIFY "young unmarked via struct-key"** (test 0f838af4,
  fix 5a40757a). A verifier false positive, not a missed edge. Holders on
  the malloc large path (> 512 B) have no slab page and count as old from
  birth. The minor verifier checked every old holder, marked or not, because
  an old clean array the minor gate prunes is live yet unmarked. A dropped
  large struct of fresh keywords (`proc/lanes-stats` returns one, 46 keys)
  is garbage whose young keys the minor correctly frees, so the check fired.
  Proof: a kept large struct's keys are always marked; only the dropped one's
  are reported, and the marker stamps every object it reaches except arrays
  the gate prunes. The minor now counts pruned arrays; with none pruned
  (always, today: an old page stays dirty from promotion until the next
  major), an unmarked holder is unreached garbage. With some pruned, the old
  conservative check applies. `BENDER_GC_VERIFY_OLD_HOLDERS=1` restores it
  unconditionally. Tests: suite-gc-verify-large-holder, and
  suite-gc-proc-chain-depth's GC_VERIFY child now calls `proc/lanes-stats`.

- **Step 1, P3a: an unattached proc skips its completion minor** (tests
  a1046967 and a848a0fc, change 8dd6b6f7). A proc fiber that is not strict
  and has allocated less than `BENDER_GC_ATTACH_BYTES` (default 4096) runs
  no scoped minor at death; `proc/lanes-stats` counts it as `:cm-skipped`.
  `BENDER_GC_LAZY_ATTACH=0` restores the minor; `=minor-only` keeps only
  this part. Single-VM wave (`wave.ben`, `BENDER_LANES=0`, medians of 3,
  load1 4.8-5.9), total ms before → after: 10K 555 → 15, 20K 2,239 → 40,
  40K 8,999 → 58, 100K 57,880 → 146. Env absorbs per proc: 165 at 4K
  before, 0.7 / 1.1 at 10K / 40K after. Unchanged within noise: wave 1M at
  11 lanes (6,582 → 6,518 ms; peak footprint 2,097 → 2,098 MB), 1M density
  (10/10 fast, 6.0-10.7 s), rss-flat (23.4 MB flat at 100K-400K), lanes-comms,
  lanes-hop (0.186 / 2.81 vs 2.86 µs), ttfx, strings, compile-boot, suites.
  Deliberate test updates: suite-lane-probe counts `:cm-skipped`;
  suite-gc-profile-scoped measures with `BENDER_GC_LAZY_ATTACH=0`;
  suite-gc-env-queue marks the chain with one major.
