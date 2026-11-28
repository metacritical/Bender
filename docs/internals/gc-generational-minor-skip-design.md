# Generational minor skip: inert today, and what it would take

**AI-authored.** An agent wrote this design note and ran the scratch
experiments behind it, at the direction of the orchestrating agent. That
agent passed on the finding from two earlier independent agent reviews and set
the scope. No repository source was changed. All experiments ran in throwaway
`git archive HEAD` copies under `/tmp` (HEAD = `8a69eed96`). The
instrumentation patch is described in §1.3. It was kept outside the
repository, at `/tmp/gcskip-scratch.patch`.

Evidence labels: **[S]** static reading of the source at the cited lines,
**[M]** measured in this session, **[D]** derived arithmetically from [M]/[S],
**[E]** estimate.

## Summary

- **The finding is confirmed, with one correction that makes things worse.**
  The invariant *age ≥ OLD ⇒ dirty = 1* holds at every point a minor can
  observe [S]. None of the 10.8M gate consultations in the default-arm runs
  of §1.3 was taken, and every old array it met was dirty [M]. So `bender_gc_minor_skip` never prunes, and the
  barrier's dirty store (`gc_barrier.c`:149) never changes any state. In
  binary-trees no page is ever old at all: 0 of 186,000 page observations,
  over 8 minors [M].
- **The correction: the gate is unsound as designed, not just inert.** No
  minor treats dirty pages as roots. A dirty page only stops pruning *at
  itself*. Pruning a clean old array therefore hides every dirty old object
  that is reachable only through it. A scratch build that clears dirty bits
  when no young pointer remains reproduces this. `BENDER_GC_VERIFY` aborts with
  `young unmarked … via table-value` (§2.2). Inertness is currently what keeps
  minors correct.
- **Barrier bypasses exist.** Two stores into reused, possibly old *arrays*
  skip the barrier: `JOP_MAKE_SCRATCH_TUPLE` and the native `mkscr` emission.
  Arrays are exactly the type the gate prunes. Other bypasses write into
  non-array holders: upvalue set, environment detach, fiber stacks, abstract
  payloads, and large immutables that are old from birth. The FFI alias
  rewrite cannot create a GC edge under its validated cfunction-only
  contract (§2.4).
  See §2.4.
- **The stake on binary-trees is small.** Minor collections are 138 ms of
  1.88 s (7.3%) [M]. About half of that is marking (68 ms) [M]. The emulation
  that does make the gate effective pruned 19 arrays and cut the one global
  minor's marking by 80%, from 9.4 ms to 1.9 ms. It left the 7 fiber minors
  unchanged, because majors reset every page to young between them [M]. The
  realistic gain is ≤ 7 ms (≈0.4%) [E], and the ceiling is ≈ 25 ms (≈1.3%)
  [E]. The 0.21 s of majors and the 77 ms of minor sweeping are untouched.
- **Recommendation: NO-GO** on making the gate effective. **GO** on three small
  commits: fix the vacuous tests, add a shadow remembered-set audit under
  `BENDER_GC_VERIFY`, and correct the stale comments (§5).

## 1. Confirming the finding

### 1.1 Every write and read of `age` and `dirty`

`BenderSlabPage.age` and `.dirty` are declared at
[gc_internal.h](../../src/core/gc_internal.h):122–129, and
`BENDER_SLAB_OLD_AGE` = 2 is at `gc_internal.h`:98 [S].

**Writes**

| Site | Effect | When |
|---|---|---|
| [gc_alloc.c](../../src/core/gc_alloc.c):179–180 | `age = 0; dirty = 0` | page claim (fresh page) |
| [gc_trim.c](../../src/core/gc_trim.c):187–188 | `age = 0; dirty = 0` on every page | `bender_slab_major_reset`, after every major |
| [gc_collect.c](../../src/core/gc_collect.c):230–231 | `age++` on every page with `age < OLD` | end of a **global** minor only |
| `gc_collect.c`:239 | `dirty = 1` when `age` reaches OLD | same loop: the promotion barrier |
| [gc_barrier.c](../../src/core/gc_barrier.c):149 | `dirty = 1` if container page is old | every barrier on a slab container |
| [gc_census.c](../../src/core/gc_census.c):178 | `dirty = 1` if old | `bender_gc_touch` (`bender_table_put_raw`) |
| [gc_sweep_heaps.c](../../src/core/gc_sweep_heaps.c):265, 292, 317 | `dirty` borrowed as a recount, then left 0 | `bender_slab_live_verify`, `BENDER_HEAP_VERIFY` only, called from `gc_trim.c`:191 *after* the ages were reset to 0 |

**Reads of `age`**

| Site | Use |
|---|---|
| `gc_alloc.c`:77 | young-freelist pop: a slot on an old page is re-filed to `old_free` |
| `gc_alloc.c`:169 | a bump cursor on an old page is abandoned for a fresh page |
| `gc_alloc.c`:261 | a release goes to `old_free` for old pages |
| [gc_owner.c](../../src/core/gc_owner.c):50–54 | `bender_slab_obj_old`; NULL page (large) counts as old |
| `gc_owner.c`:101–110 | `bender_slab_obj_sweepable`: minors never free old blocks |
| `gc_owner.c`:236–243 | `bender_gc_page_info` (`debug/page-info :old`) |
| `gc_census.c`:169 | `bender_gc_scoped_immune` (P2 mailbox, `proc.c`:2772) |
| `gc_census.c`:209 | the minor gate |
| `gc_barrier.c`:228 | shared container plus old value: no bucket entry |
| [gc_collect_scoped.c](../../src/core/gc_collect_scoped.c):145, 668 | proc-minor candidate test, proc verifier |
| [gc_verify.c](../../src/core/gc_verify.c):92, 137 | the minor verifier |

**Reads of `dirty`**

- `gc_census.c`:210, the gate. This is the only production reader.
- `gc_sweep_heaps.c`:312, the verify recount.

Nothing else reads `dirty` [S]. In particular, **no minor iterates dirty pages
as roots.**

**Proof of the invariant [S].** A page becomes old only at
`gc_collect.c`:231. The same statement block sets `dirty = 1` at the exact
1 → 2 transition (`gc_collect.c`:239). `dirty` returns to 0 only together
with `age = 0`: on claim, at the major reset, and in the verify recount,
which runs after that reset and so only ever sees young pages. Therefore
*age ≥ 2 ⇒ dirty = 1* at every instant a minor can observe. The gate's
`if (page->dirty) return 0` (`gc_census.c`:210) is always taken for old
pages. The barrier's store at `gc_barrier.c`:149 writes 1 over 1.

**The gate is narrower than its comments say [S].** `gc_census.c`:202–206
keeps a `#if 0 /* TEMPORARY 2b-iii bisect: tables always traverse */`. Only
`BENDER_MEMORY_ARRAY` is ever a candidate. The gate also refuses while any
compilation is active (`gc_census.c`:198). The comments at `gc_collect.c`:48–53
("old-clean tables/arrays prune … dirty flags clear") and at
`gc_roots.c`:85–87 describe a design that is not the code.

### 1.2 How each minor uses them

- **Global minor.** `gc_collect.c`:193–245 marks the full root set with
  `gc_minor_phase = 1`, so the gate is consulted. It then sweeps with
  `bender_sweep_heaps(0)` (`gc_collect.c`:218), which walks **only the global
  lists** (`gc_sweep_heaps.c`:170–186). Finally it ages *every* page,
  including fiber-owned pages whose young garbage it never swept.
- **Scoped fiber minor.** `bender_collect_fiber_minor`
  (`gc_collect_scoped.c`:231–437) marks the full root set by default
  (`gc_collect_scoped.c`:291) with `gc_minor_phase = 1`. It sweeps the
  fiber's own lists, and **never ages** a page. An earlier attempt to age at
  this point was reverted: it made a 20,000-process chain 58× slower
  ([proc-spawn-scaling.md](proc-spawn-scaling.md), "Second failed attempt").
- **Strict per-proc collection.** `bender_collect_process`
  (`gc_collect_scoped.c`:579–683): "No aging … (minor rules)"
  (`gc_collect_scoped.c`:573).
- **Trigger order.** The current fiber's scoped minor is tested first. The
  global minor runs only if no scoped minor ran (`mcf_scoped_`,
  [vm_gc_gate_impl.h](../../src/core/vm_gc_gate_impl.h):57–68). Proc fibers
  never add to `gc_young_bytes` (`gc_alloc.c`:227–242). So a program that runs
  in procs ages pages only through fallbacks, and a plain-fiber program ages
  them only as often as the global counter fires.

### 1.3 Scratch counters

The scratch patch adds the following, all in a `/tmp` copy only:

- counters at each branch of `bender_gc_minor_skip`;
- a page census at the start of every minor (pages total / age 0 / age 1 /
  old / dirty / old-and-clean);
- a stamp counter during minors, split by old page, young page and large;
- minor sweep visits and frees;
- after every global minor, a precise rescan that counts old pages holding no
  pointer to a young page. These would be "clearable".

Run with `BENDER_GCSKIP_STATS=1` on the default (unmodified-behavior) arm [M]:

| Workload | Minors (global / fiber) | Gate consults | Array candidates | On old page | Old & dirty | **Taken** | Minor stamps on old pages | Old pages seen at minor starts (dirty) |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| binary-trees N=16 | 1 / 7 | 2,786,269 | 2,779,181 | 0 | 0 | **0** | 0 of 2,940,101 | 0 of 185,665 (0) |
| suite-gc-minor | 0 / 9 | 8,688 | 292 | 0 | 0 | **0** | 0 of 206,717 | 0 of 7,655 (0) |
| suite-gc-stress | 1 / 6 | 6,559 | 119 | 0 | 0 | **0** | 0 of 143,494 | 0 of 5,029 (0) |
| suite-gc-barrier-pages, `generational` child (`SCOPED_MODE=global`) | 5 / 0 | 4,516 | 61 | 35 | 35 | **0** | 60,592 of 101,327 | 570 of 954 (570) |
| suite-gc-arena-rss (two processes, both alike) | 0 / 8 | 4,008,378 | 80 | 0 | 0 | **0** | 0 of 4,163,010 | 0 of 64,907 (0) |

Barrier counters across all of these runs:

- The barrier's dirty store set a clean old page **0 times**.
- It hit an already-dirty old page 2 times in barrier-pages and 202 times in
  suite-gc-minor under `SCOPED_MODE=global`.
- It hit an old page 0 times in binary-trees, across 14.9M barrier calls.

The post-minor rescan found **761 of 762** old pages (barrier-pages) and
**4,860 of 4,875** (suite-gc-minor, global mode) holding no young pointer at
all [M]. Each of them is dirty only because the promotion mark is sticky.

**Verdict: confirmed.** The gate is consulted millions of times and taken 0
times. Every old page is dirty, and in the default configuration most
workloads never form an old page at all.

### 1.4 The aging tests are vacuous

[test/suite-gc-minor.ben](../../test/suite-gc-minor.ben) churns to "age the
table old (survives several minors)" (lines 31–41, 45, 56). The script runs
on the root fiber, which owns its pages, so all 9 of its minors are *scoped*
and nothing ages. Every page observed at every minor start is age 0, and 0
old arrays are consulted [M]. The suite passes whether or not any
generational logic exists.

[test/suite-gc-barrier-pages.ben](../../test/suite-gc-barrier-pages.ben) is
the exception. It knows the rule ("page ages advance only at global minors",
lines 132–135), runs its case 4 in a child under
`BENDER_GC_SCOPED_MODE=global`, and asserts `:old` (line 251). It does create
old containers, but because the gate is inert it cannot distinguish a working
barrier from a missing one.

## 2. What the scheme intended, and why the "minimal fix" is not minimal

### 2.1 The intent

[phase2b-gc-design.md](phase2b-gc-design.md) (lines 16–21) and the code
comments state the Phase 2b-iii policy:

- Minors mark from the full root set but **do not trace through old, clean
  containers**.
- They sweep young blocks only.
- The barrier dirties an old container's page on every store, so "minors still
  find the edge" (`gc_barrier.c`:51–57).
- The promotion mark covers edges written while the container was still young
  (`gc_collect.c`:232–239).

The remembered set is meant to be the set of dirty pages. Its guarantee should
be: *every old object holding a pointer to a young object lies on a dirty
page.* Call this **invariant R**.

### 2.2 The missing half: dirty pages are never roots

Invariant R is necessary but not sufficient. The gate prunes at the clean
array A and stops there. Take an old table T reachable only through A. T is
never visited, whether or not T's page is dirty. A young value stored into T
is barriered and dirties T's page, yet it is still unmarked and is swept
(quarantined) by the minor.

A card-marking collector avoids this by scanning dirty cards as **roots**.
This collector has no such scan [S, §1.1].

Sound pruning needs two things:

- **R**, which is maintained by the barriers, the promotion mark and a precise
  clear;
- **S**, a minor-start scan that traces the contents of every old object on a
  dirty page (and of every large ref-holding object) as roots.

*Proof sketch.* Take any young Y reachable from a root along a path that
passes through a pruned array. Let O be the last old object on that path
before the first young object Y₁ after the pruned array. By R, O is on a
dirty page. By S, O's children are traced. So Y₁ is marked, the young suffix
of the path is traced as usual, and induction on later pruned arrays finishes
the argument. Old garbage on dirty pages becomes floating garbage for one
minor, which is sound.

**Reproduced [M].** The scratch arm `BENDER_GCSKIP_EXP=1` adds three things:

- after each minor, a precise clear of dirty pages that hold no young
  pointer;
- aging of its own pages at scoped minors;
- the S scan.

`/tmp/gcskip-hole.ben` builds 2,000 arrays `@[@{…}]` held by a table. It ages
them old under `SCOPED_MODE=global` (2,000/2,000 report `:old`), stores a
young string into each inner table, and runs a minor.

- With S, 5,935 prunes are taken and `BENDER_GC_VERIFY=1` is silent.
- With S disabled (`BENDER_GCSKIP_NOROOTS=1`), the same prunes make the
  verifier abort with `gc-verify: young unmarked 0x70001b24b8 via table-value`
  (repeated). The verifier sees this because it checks every old holder
  whenever `bender_gc_minor_pruned > 0` (`gc_verify.c`:117, 137).
- Without the verifier the values happened to read back intact (`bad=0`). The
  use-after-free is latent: the quarantine kept the dead strings' bytes.

So the "minimal change" proposed in the request was: clear dirty at the end
of each minor for old pages that hold no young pointers. On its own, that
change **converts an inert gate into a use-after-free**. The minimal sound
change is **clear + S + closing every bypass in §2.4**.

### 2.3 Options and their soundness arguments

**Option A: clear dirty after each minor (needs S and R).** After aging,
rescan each dirty old page. If no live object on it points to a young page,
clear `dirty`.

- *Sound* if R holds afterwards: a later store into the page goes through the
  barrier (§2.4), and pointees only age, never get younger, until a major
  resets everything to young, when R holds vacuously.
- *Requires* the page scan to know which slots are live. Released slots keep
  their stale headers (`bender_gc_release`, `gc_alloc.c`:251–275, writes only
  `data.next`). Quarantined blocks are dead but intact. So the scan needs a
  "free" marker on release, for example storing `BENDER_MEMORY_NONE` into
  `flags`, or a per-page allocation bitmap. Without it, S would trace freed
  arrays whose `data` was already `free()`d.
- *Cost* is O(dirty old pages × slots) per minor, plus S. That is O(dirty) and
  not O(heap) only if both scans walk pages, not the heap lists. The scratch
  arm walked the lists, which is why it does not measure time.

**Option B: age at scoped minors.** This was already tried and reverted
([proc-spawn-scaling.md](proc-spawn-scaling.md)). Pages promoted by a scoped
minor can never be reclaimed by later scoped minors, so garbage accumulates
until a forced major. That made the chain 58× slower. On soundness it is
neutral:

- the promotion mark covers the page's outgoing edges;
- old pages receive no new allocations (`gc_alloc.c`:77, 169).

Its cost is what blocks it. Any revival must age only pages the fiber
exclusively owns, in O(own pages); a per-owner page list does not exist
today, and the scratch arm's walk of all pages is what broke the O(1)
assertion in `suite-gc-profile-scoped`. It must also come with a tenuring
policy that does not tenure floating garbage. In binary-trees it would not
help anyway: 132,964 scoped page agings produced 0 old pages at any fiber
minor start, because the three majors reset ages between them [M].

**Option C: tables as candidates (flip the `#if 0`).** The table store paths
are barriered (`table.c`:402–428, 463–479, 606–619, native `table.c`:296–339,
`native_spec.c`:115–116), and `bender_table_put_raw` dirties through
`bender_gc_touch` (`table.c`:436–460). This option is only as sound as A + S,
and it is only useful together with them. In arena-rss, 99.998% of the 4.0M
consultations are tables [M], so this is where any gain in table-heavy code
would come from.

**Option D: sticky mark bits.** An object-granular old bit would be set in the
header for major survivors. Recycled slots on the same page would be born
young. The barrier would test the container's header, the remembered set
would be a log of old objects, and old survivors would move to separate lists
so minors stop sweeping them. This is the real generational design for a
non-moving collector. It also avoids the major reset that currently undoes
all tenuring. It is a redesign, not a fix, and its §3 bound is small for
binary-trees.

### 2.4 Barrier coverage: stores that bypass the barrier

**Method.** Grep `bender_gc_barrier`/`bender_gc_touch` call sites (27 in
`src/`, [S]). Then cross-check them against every store of a `Bender` value
into an existing heap object:

- `->data[…] =`;
- `memcpy`/`memmove` into `->data`;
- `as.values[…]`, `constants[…]`, `->proto`, `->env`, `->envs[…]`, `->def`;
- the AOT/native emitters under `tools/`.

Stores into objects allocated in the same C call need no barrier, because
`bender_gcalloc` never collects (`gc_barrier.c`:352) and those objects are
young until a later minor ages them, where the promotion mark covers them.
That covers `array/new-filled`, slices, the parser, the assembler, unmarshal,
closure creation and tuple or struct construction.

**Barriered (complete for their type)**

- `bender_array_push` (`array.c`:158–168).
- The `array/push` bulk path (`array.c`:270–284).
- `array/fill` (`array.c`:236–240) and `array/insert` (`array.c`:400–410).
- `array/concat` through `bender_array_push`.
- `bender_put`/`bender_putindex` (`value.c`:744–748, 797–801).
- The native array fast put (`value.c`:870–890, through
  `bender_gc_barrier_value`).
- `bender_table_put` and `bender_table_put_no_overwrite`, and merges through
  `bender_table_put`.
- `table/setproto` and the native table put.
- The PGO profile arrays (`vm.c`:1457–1458, 1549–1550, 1581–1582,
  1755–1756).
- The ev handle fields (`ev.c`:5318, 5326).
- `bender_table_put_raw` is dirtied but has no xfb record (`table.c`:436–460).
  It is used for identity maps; `st->seen` in marsh is stack-embedded, so it
  has no page.

**Bypasses into ARRAYS** (would break the gate as soon as it prunes)

1. **`JOP_MAKE_SCRATCH_TUPLE` reuse** (`vm.c`:3314–3327). It copies the
   argument window into a frame-slot array that survives across iterations
   and can therefore be old, then resets `stacktop`. The copied values are
   then reachable only through that array. The scratch build had to add a
   barrier loop here.
2. **Native `mkscr` emission** ([tools/loop-executor.ben](../../tools/loop-executor.ben):800–810,
   `nxa_->data[nxi_] = …`). This is the same store, in generated C.
3. **C extensions writing `BenderArray.data` directly.** The struct is public
   (`bender.h`), but `bender_gc_barrier` is declared only in the private
   [gc.h](../../src/core/gc.h):109, so an extension *cannot* barrier a raw
   store. Through the public mutators the stores are covered.

**Bypasses into non-array holders** (matter once pruning hides them, §2.2)

4. **`JOP_SET_UPVALUE`** (`vm.c`:2879–2892), both the on-stack and the
   detached-environment branch.
5. **`bender_env_detach`** ([fiber.c](../../src/core/fiber.c):977–1006). An old
   `FUNCENV` receives a fresh `values` array copied from the stack, which can
   hold young values.
6. **FFI alias rewrite**: `d->constants[0] = wrapper` into an existing,
   possibly old `FUNCDEF` ([ffi.c](../../src/core/ffi.c)). Correction at
   HEAD `cd0b201c`: `bender_ffi_alias_install` rejects any `wrapper` not of
   type `BENDER_CFUNCTION` before the store. Cfunctions are immediate for
   GC purposes (`bender_gc_barrier` returns for that type), so this store
   cannot create an old → young GC edge. A barrier here would be a no-op; a
   meaningful old → young mutation test cannot be constructed without
   changing or bypassing the API contract.
7. **Fiber stacks and fields**: every VM register write, push, `fiber->env`
   (`fiber.c`:1198, 1238), `child`, `last_value`. This is by design; fibers
   are never gate candidates.
8. **Abstract payloads**: channel queues (`ev.c`:362–386), parser and PEG
   state, process objects. These are marked through `gcmark` and never
   barriered.
9. **Large objects (> 512 B, malloc path).** They have no page, so the
   barrier returns at `gc_barrier.c`:148. They count as old from birth
   (`gc_owner.c`:52), and a large tuple or struct can be **born** holding
   young values: an old → young edge without any store.
   [suite-gc-verify-large-holder.ben](../../test/suite-gc-verify-large-holder.ben)
   documents the verifier's side of this.

**Covered by mechanism, not by the barrier**

- Marshal and unmarshal: fresh objects only, and the reverse-registry hits
  are pointees, not holders.
- Lanes and threads: per-VM heaps, values copied by marshal, threaded
  abstracts refcounted off-heap, code-cache pages pinned shared and marked by
  global collections.
- Finalizers: they run at drain (majors and teardown) and store through the
  barriered API if at all.
- The C-root containers (`top_dyns`, `profile_table`, `proc_registry`,
  `native_leaf_originals`) are marked explicitly as roots
  (`gc_roots.c`:94–110; `gc_collect_scoped.c`:311–330).

**For "clean" to be sound:**

- items 1, 2, 4 and 5 need barriers or an explicitly sound always-scan
  treatment; item 6 needs no barrier under the validated cfunction-only
  contract;
- 7 and 8 need their types treated as always-dirty (rescanned in S), as the
  scratch arm did;
- 9 needs a list of large ref-holding objects that S always scans;
- 3 needs either a public barrier or a documented rule that extensions use
  the mutators.

**N9 prerequisite, not implemented by N1:** the always-scan root scan S
described in §2.2 must explicitly enumerate fibers, abstracts and large
reference-holding objects. Current full reachability tracing is not such a
scan: it traverses only holders reached from roots, and dirty pages are not
independently enumerated as roots. N1 must not claim these holders are
covered for future pruning until S actually exists and is tested.

## 3. What is at stake

**binary-trees** (`binary-trees.ben 16`, interpreted, clean HEAD build, five
runs) [M]:

- wall time: 1.86–1.97 s;
- majors: 205–238 ms (3);
- global minor: 11.6–21.1 ms (1);
- scoped minors: 123.6–128.5 ms (7).

Minors total about 138 ms (7.3%). The gap study's AOT figures are
0.220/0.013/0.159 s ([binary-trees-gap-design.md](binary-trees-gap-design.md),
row 7).

Splitting the minors by phase (instrumented build, timing only, three runs)
[M]:

- global minor: mark 9.3–9.4 ms, sweep 0.02 ms. It sweeps no fiber list,
  §1.2.
- fiber minors: mark 57.7–61.2 ms, sweep 75.1–79.2 ms. The sweep visits 13.5M
  blocks and frees 11.1M.

| Scenario | Minor marking pruned | Saved | Share of wall |
|---|---|---:|---:|
| Today | 0 stamps on old pages [M] | 0 | 0 |
| Emulated A+B+S (scratch `EXP` arm) | 19 prunes. Global minor: 415,613 → 22,808 stamps, mark 9.4 → 1.9 ms. Fiber minors: no old pages, so unchanged [M] | ≈ 7 ms [D] | ≈ 0.4% [E] |
| Ceiling: every minor prunes the long-lived tree | 131,071 of ≈ 367k marks per minor ≈ 36% of 68 ms [D] | ≈ 25 ms | ≈ 1.3% [E] |

The ceiling assumes tenuring survives majors, which only option D provides.
The rescan and S costs come off every row.

Untouched in every row:

- the 0.21 s of majors, which reset ages and trace everything;
- the 77 ms of minor sweeping, which walks every listed block, old ones
  included (`gc_sweep.c`:258–341);
- the per-dead-object drain. That cost is where about 65% of GC time goes
  [binary-trees gap study, row 7].

SBCL's 0.004 s of GC comes from a copying nursery, whose cost scales with
survivors. Mark pruning does not touch it.

**GC-heavy suite (suite-gc-arena-rss, 4.0 s wall)** [M]:

- minor marking is ≈ 124 ms per child process;
- 0 old-page stamps by default, and 0.6–1.8% under `SCOPED_MODE=global`;
- 80 array candidates among 4.0M consultations.

The gain is ≈ 0 [E] until tables are candidates (option C), and even then it
is bounded by the old-page share.

In the small GC suites (gc-minor, gc-stress, barrier-pages, owner0-barrier),
23–60% of minor stamps fall on old pages once pages age, but their total minor
marking is about 2–6 ms per process [M]. That makes the ceiling ≤ 2–4 ms [E].

**Minor-collection share at stake: 7.3% of wall time on binary-trees, of which
the prunable marking is 0% today and ≤ 36% (≈ 1.3% of wall) in the ideal
case.**

## 4. Test plan

1. **Barrier-bypass audit: a shadow remembered set under `BENDER_GC_VERIFY`.**
   - Maintain independent verify-only per-holder (or per-slot) shadow
     coverage, fed by all barrier and `bender_gc_touch` paths. Rebuild it
     across minors without losing coverage of existing old-to-young edges.
   - At each minor, inspect old holders for young edges not covered by that
     holder's shadow record, and report holder, type and edge precisely.
     Audit `FUNCENV` stores rather than exempting them if they are barriered.
   - Production behavior does not change, because pruning never reads the
     shadow state. Each report identifies an uncovered edge. The shadow
     implementation and
     tests must distinguish barriered holders sharing a page, or isolate
     each tested holder on its own page; a page-wide mark can mask a missing
     barrier. This can catch bypasses 1, 2, 4 and 5 if their types are
     audited rather than exempted as always-scan. Item 6 cannot produce a
     GC edge under its current API contract.
2. **Old-to-young edges from every store path, each surviving a minor.** Run
   in a child under `BENDER_GC_SCOPED_MODE=global`, with `BENDER_GC_VERIFY=1`
   and `BENDER_GC_VERIFY_OLD_HOLDERS=1`.
   - **Old holders.** Age each holder with `debug/collect-fiber`, assert
     `(debug/page-info x) :old`, put the holder behind an old array, store a
     young value, run the minor, run `gccollect`, recycle slots, and compare.
     The stores to cover:
     - `put` on tables and arrays;
     - `array/push`, the bulk-push form of `array/push` (several values in
       one call), `array/insert`, `array/fill` and `array/concat`;
     - `table/setproto`;
     - the scratch tuple (a loop that builds `[a b]` through
       `JOP_MAKE_SCRATCH_TUPLE`), run under both the VM and `--native`;
     - an upvalue `set`;
     - a closure environment detached after its frame returns;
     - `ffi` alias rewrite: verify the cfunction-only guard instead of
       constructing an impossible GC edge;
     - a fiber resumed after it aged;
     - `ev` channel give and take;
     - the native table and array puts (`--native`);
     - a raw C API store through `bender_table_put`/`bender_array_push` in
       `test/c/`;
     - unmarshal into a fresh graph held by an old table.
   - **Born old.** A large tuple of young strings (> 512 B) held only by an
     old array.
   - Each barriered case should fail under a mutation that drops its barrier
     (the method `suite-gc-barrier-pages.ben` documents in lines 14–15).
     Root-scan cases instead require mutations to that scan when implemented;
     the FFI cfunction-only case has no edge and no barrier to mutate.
3. **`GC_VERIFY` cross-checks.**
   - Run the GC suites and `suite-ev`, `suite-marsh`, `suite-array` and
     `suite-table` with `BENDER_GC_VERIFY=1 BENDER_GC_VERIFY_OLD_HOLDERS=1`
     in both scoped modes.
   - Keep `/tmp/gcskip-hole.ben` as a regression test: with any future clear
     implementation it must pass, and with S disabled it must abort.
   - Add the invariant check *age ≥ OLD ⇒ dirty* to `bender_heap_verify`
     while the gate is inert. That documents the inert state; delete the
     check when A lands.
4. **Fix the vacuous aging tests.**
   - Move the body of `suite-gc-minor.ben` into a child process under
     `BENDER_GC_SCOPED_MODE=global`, following the pattern of
     `suite-gc-barrier-pages.ben`:132–145.
   - Replace `churn` aging with explicit `debug/collect-fiber` calls.
   - Assert `(debug/page-info holder) :old` before each young store, so the
     test fails loudly if it ever stops creating old objects.
   - Also add one gate-taken assertion once A lands, for example a debug
     counter of prunes > 0.

## 5. GO / NO-GO

**NO-GO: implementing options A, B or C for performance.** The prize is ≤ 0.4%
of binary-trees wall time realistically, ≤ 1.3% at the ceiling, and ≈ 0 on a
table-heavy GC suite. The work it needs is:

- a minor-start root scan with per-slot liveness;
- a large-object remembered list;
- barrier fixes or demonstrably sound always-scan handling for the actual
  bypasses, including the generated native code;
- an always-scan type class;
- a precise post-minor rescan.

Each of these is new GC-correctness surface. The gate is currently unsound in
design and only harmless because it is inert. Option B already failed
(58× slower). GC time on these workloads is per-dead-object sweep and drain,
which mark pruning cannot reach. Spend that effort on the gap study's option
(e) and its drain work instead.

**GO: a small hygiene sequence, behavior-preserving.** Each commit is atomic:

1. `test(gc): make suite-gc-minor age containers for real`. Run it as a
   child with `SCOPED_MODE=global`, use explicit minors, assert `:old` (§4.4).
2. `test(gc): pin the inert-gate invariant under BENDER_HEAP_VERIFY` (§4.3),
   plus `/tmp/gcskip-hole.ben` as a verify-only test that expects the abort.
   Keep this as an expected-failure check until S exists.
3. `test(gc): shadow remembered-set audit under BENDER_GC_VERIFY` (§4.1),
   with the per-store-path cases (§4.2). Commit the cases that currently
   report (scratch tuple, `mkscr`, upvalue set, environment detach)
   as known failures with their file:line; FFI alias is not a GC edge.
4. `docs(gc): describe the minor gate as inert and why`. Correct
   `gc_collect.c`:48–53, `gc_roots.c`:85–87, `gc_census.c`:181–189 and
   `gc_barrier.c`:51–57. Name the missing root scan, so nobody repeats the
   "clear dirty" change on its own.

Revisit as a separate, user-approved project only if a workload shows minor
*marking* of a large tenured set dominating: an old generation of 10⁵–10⁶
objects that survives many minors between majors. In that case option D
(sticky mark bits, old lists out of the minor sweep) is the design to
evaluate, with this note's bypass inventory as its prerequisite checklist.

## Appendix: scratch arms and reproduction

The instrumentation patch (in `/tmp` only) touches `gc.c`, `gc_barrier.c`,
`gc_census.c`, `gc_collect.c`, `gc_collect_scoped.c`, `gc_internal.h`,
`gc_sweep.c`, `gc_verify.c` and `vm.c`: 346 lines added, 3 removed. It is
controlled by these environment variables:

| Variable | Effect |
|---|---|
| `BENDER_GCSKIP_STATS=1` | the counters of §1.3 |
| `BENDER_GCSKIP_LOG=1` | a census line per minor |
| `BENDER_GCSKIP_TIME=1` | the mark/sweep clocks of §3 |
| `BENDER_GCSKIP_EXP=1` | own-page aging at scoped minors, the precise clear after every minor, and the S scan over dirty old pages and large holders (fiber, funcenv, funcdef, abstract and weak-array pages kept always-dirty); also enables a barrier loop on the `JOP_MAKE_SCRATCH_TUPLE` reuse path |
| `BENDER_GCSKIP_NOROOTS=1` | with `EXP`, disables S (the §2.2 repro) |

**Under `EXP` with `BENDER_GC_VERIFY=1` [M]:**

- binary-trees output is identical (MD5 `2f8c4208…` = expected), with 19
  prunes and the verifier silent.
- These suites pass in both scoped modes, with prunes taken in several of
  them and the verifier silent: all 17 `suite-gc-*.ben`, `suite-array`,
  `suite-table`, `suite-marsh`, `suite-ev` and `suite-boot`. The prunes were
  owner0-barrier 48,565, gc-minor 60, gc-stress 33, barrier-pages 27 and
  arena-rss 18.
- Three apparent failures were traced to the harness itself:
  - `suite-gc-profile-scoped` failed its 200 µs per-minor bound, because the
    scratch arm walks the whole heap per scoped minor. That is the O(own)
    requirement of option B.
  - `suite-ev` compared a subprocess's stderr, which carried the scratch
    report line. It passes once the line is suppressed.
  - `suite-gc-deep-compile-overflow` was killed once under
    `STATS` + `VERIFY` + `EXP` and passes when run alone in each mode.
