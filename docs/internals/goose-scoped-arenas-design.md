# Goose #7: scoped arenas

**AI-authored design note.** An agent wrote this note and ran the
measurements and scratch probes behind it, working for the coordinating
agent. The owner chose the item and its place in the Goose table
(`todos.md`, section 1). No human wrote or reviewed this note, and it
changes no runtime source.

- **Base.** `master` at `440ccde7e` (G1 Step 1 merged at `c5ced4c0c`).
  Branch `design/goose-7-8`, worktree `/private/tmp/bender-g78`.
- **Builds on:**
  - [gc-nursery-design.md](gc-nursery-design.md) §9, which sketches #7;
  - [goose-derived-design.md](goose-derived-design.md) §5.2–5.3 (the
    G3a-v2 epoch-stamp trap and the G3b escape masks);
  - [gc-generational-minor-skip-design.md](gc-generational-minor-skip-design.md)
    §2.4 (barrier bypasses, cited below by number);
  - [native-general-tier-design.md](native-general-tier-design.md) §2.5.
- **Companion:** [goose-narrow-index-links-design.md](goose-narrow-index-links-design.md)
  (#8). Its section 1.1 holds the shared profile.
- **Evidence labels:** **[M]** measured, **[S]** source, **[D]** derived,
  **[E]** estimate, **[H]** to be measured by a step.

---

## 0. Summary

1. **Idea.** The compiler marks an innermost loop body as a *scope*. On
   entry, the fiber checkpoints its young-page cursors. If nothing born in
   the scope is reachable at exit, the pages taken since the checkpoint are
   reset in O(pages) and their bytes are credited back to the GC triggers.
   Otherwise nothing happens, and the pages stay ordinary young pages.
2. **The proof is split.**
   - **Compile time:** an effects allowlist over the body and its callees
     rules out every edge the barrier cannot see (section 3.2). No alias
     analysis is needed.
   - **Runtime:** the barrier notes any store of a scope object into an
     older holder. The exit also checks the live-out registers, the GC cycle
     and a cancel flag.
   - Failure only *declines* the reset, so the runtime check cannot
     introduce unsafety.
3. **Automatic.** No syntax and no environment variable. A per-VM site
   table switches off sites that keep failing (lru).
4. **What it buys.** Collections and the allocator slow paths they cause
   are about 30% of binarytrees' *time* samples but only about 5% of its
   *instructions*: suppressing every collection saved 3.7% [M, 1.3].
   - Expected [E]: binarytrees −3 to −5% instructions and −10 to −20% time;
     merkletrees −2 to −4% instructions and −5 to −10% time; lru 0.
   - G1 Step 5 overlaps on marking, so land Step 5 first and re-measure
     (section 10).
   - **Kill** if, after Step 3, binarytrees gains less than 3% instructions
     *and* less than 8% quiet-machine time.
5. **Dependencies.** Steps 1–3 need only G1 Step 1 (merged) and one
   page-header field. Nothing in G1 depends on #7. G1 Step 5's barrier
   fixes let the allowlist admit more opcodes.

---

## 1. Evidence

Native AOT images (`--native --no-auto-pgo --no-jit`) at `440ccde7e`,
`BENDER_NO_PROFILE=1`. The machine was loaded (load average 10–18), so
instruction counts are the figure of record.

### 1.1 Shares of time [M]

From the companion note, section 1.1. Self samples from `/usr/bin/sample`:

| Row | Alloc | GC | Hashing | Barrier | Interp/native |
|---|---:|---:|---:|---:|---:|
| binarytrees 18 | 20.5% | 17.6% | 0 | 0 | 57.2% |
| merkletrees 18 | 11.4% | 9.1% | 0 | 0 | 75.9% |
| lru 1000 30M | 1.2% | 2.0% | 30.3% | 13.1% | 48.6% |

### 1.2 What the allocation share is made of [M]

On binarytrees, 121 of the 988 samples (12%) are in
`bender_gcalloc_slow_charge`, at the inlined `bender_slab_alloc_typed`
(`gc_barrier.c:317`), called from `array/new-filled`.

The fast path declines whenever `young_free[cls]` is non-empty
(`gc_alloc_fast.h:117`). That free list holds the dead slots of pages that
G1 *promoted in place*. Each pop costs a `bender_slab_page_for` probe and
touches a cold slot.

`gcstats` on binarytrees 16 (interpreter, same build):
- **Pages:** 17,807 young pages, of which 8,234 (46%) were promoted.
- **Collections:** 10 fiber minors (127 ms), 2 minors (18 ms) and 3 majors
  (26 ms). These times are under load.

A minor promotes every page of a tree that is half-built when it runs. A
depth-16 tree is about 1,560 pages. The long-lived and stretch trees are
promoted too. The promoted slots then feed the slow path.

A scope that resets its pages leaves nothing to promote, so the two costs
fall together.

### 1.3 Upper bound: binarytrees with minors suppressed [M]

A scratch build (a throwaway worktree, since removed; nothing committed)
raised `BENDER_PLAIN_FIBER_MINOR_BASE` from 8 MiB to 4 GiB, and the probe
added `(gcsetinterval 0x7fffffff)`. This approximates "every scope
succeeds", but it gives up page reuse: memory grows instead of being reset
warm.

Both arms build the same source with `gcstats` printed at the end; two runs
each:

| Row (N = 16) | Base instructions | No-minor instructions | Base cycles | No-minor cycles | No-minor RSS |
|---|---:|---:|---:|---:|---:|
| binarytrees | 24.56, 24.53 G | 23.64, 23.64 G (−3.7%) | 4.78, 4.65 G | 4.44, 4.46 G (−5%) | 731 MB |
| merkletrees | 27.31, 27.29 G | 26.40, 26.29 G (−3.5%) | 5.67, 5.57 G | 5.94, 5.68 G (+3%) | 983 MB |

The no-minor arm ran zero collections and allocated 720 MB (binarytrees) and
481 MB (merkletrees) of fresh memory. Its count includes first-touch costs
that a warm reset would not pay. In the C probe (1.4), fresh pages cost
about 0.34 G instructions per 700 MB.

Correcting for that, **collections plus the allocator slow paths are about
5% of binarytrees' instructions and about 4% of merkletrees'** [D].

Their share of *time* is far larger: 30% of binarytrees samples (1.1–1.2).
That work is cache-missing marking and cold free-slot pops, which retire few
instructions per cycle. **So #7 is a time item more than an instruction
item.** Section 8 sets its gates with that in mind.

### 1.4 Warm reset versus fresh pages: the C probe [M]

`/private/tmp/g78-probe/links.c` (see the companion note, section 1.3)
resets the bump region after every tree. In "keep" mode it never reuses
memory. On binarytrees 16 shapes:

| Layout | Reset per tree | Never reused |
|---|---:|---:|
| A48 (today's node) | 0.73 G instructions, 14 MB RSS | 1.07 G instructions, 346 MB RSS |
| R32 (record) | 0.60 G, 10 MB | 0.83 G, 189 MB |

Reuse of hot pages is worth about 30% even in C. The extra instructions are
page faults and first-touch costs. Scope reset keeps that reuse; suppressing
GC (1.3) does not.

---

## 2. Semantics

**What the user writes: nothing.** The compiler places scopes, and
behaviour is identical with or without them, apart from collection counts
and timing. There is no user flag. Verification uses the existing
`BENDER_GC_VERIFY` plus a test-only compile define (section 6).

**Where scopes go (compiler, Step 2).** Per function, at bytecode
finalization, in a new module `src/core/region_scope.c`:
- **Candidates.** Natural loops whose body is single-entry, whose only exit
  is the loop test, and which contains a call or a constructor. The
  *innermost* qualifying loop of each nest is chosen, so each iteration is
  one scope.
  - binarytrees: the body of `(for i 0 iterations ...)`, one tree per scope.
  - merkletrees: the body of the `for` in `main`.
- **Region-safe (section 3.2).** The body's opcodes and every callee are
  summarised region-safe.
- **Lowering.** `SCOPE_ENTER s, site` at the top of the body and
  `SCOPE_EXIT s, site, lo, hi` before the back edge.
  - `s` is a reserved slot that holds the mark.
  - `[lo, hi)` is the range of registers first written inside the body.
    The exit clears the dead ones to `nil` and checks the live-out ones.
- **New opcodes.** The two opcodes go in their own module
  (`vm_scope.h`, included by `vm.c`) per AGENTS.md. They are registered in
  `bender_verify`, asm and disasm, and the `tools/` opcode tables
  (`callgraph-*.ben`, `infer.ben`, `loop-executor*.ben`).

---

## 3. Mechanism

### 3.1 Runtime data

- **Page header** (64 B, `gc_internal.h:180–197`). `spare1` becomes
  `uint32_t scope_seq`. It is 0 on any page that does not belong to a scope.
  The header size and class capacities are unchanged.
- **Per fiber.** A scope stack, `BenderScopeMark marks[8]`, plus a depth.
  Each mark holds the entry sequence number `seq`, the saved cursor page
  per class, `gc_visit_cycle` at entry, the frame index, and the outer
  scope's saved escape low-water mark. Past depth 8, `SCOPE_ENTER` returns
  a null mark (a no-op scope).
- **Per VM.** `scope_seq_next` (a monotonic u32; on wrap, no new scopes
  start until every fiber's depth is 0), `scope_escape_min` (u32), and the
  256-entry site table (3.5).

### 3.2 Static summary: region-safe code

`BENDER_FUNCDEF_FLAG_REGION_SAFE` is computed when a funcdef is finalized.
It is stored in `flags`, so it is marshalled with images and boot code, and
re-derived by the verifier for untrusted bytecode instead of being trusted.

A body is region-safe if every instruction is allowlisted:
- arithmetic, comparison, moves, jumps, and constant loads;
- `GET`, `IN`, `LENGTH`, `PUT` and `PUT_INDEX` (barriered; abstract
  receivers are handled at runtime, see 3.4);
- the array, tuple and struct constructors and `MAKE_ARRAY`;
- `CALL` and `TAILCALL` to a register that is provably a constant funcdef
  that is region-safe (self-calls are assumed safe, so recursion reaches a
  fixpoint);
- calls to cfunctions in a short allowlist of non-retaining leaves with no
  callbacks: `array/new`, `array/new-filled`, `tuple/*` constructors, and
  pure math. The allowlist is a static table in `region_scope.c`, reviewed
  like G3b's core summaries.

Excluded, and why (the bypass numbers refer to minor-skip §2.4):
- `SET_UPVALUE` (bypass 4): it writes an older frame's slot or a detached
  environment, with no barrier.
- `MAKE_SCRATCH_TUPLE` and native `mkscr` (bypasses 1–2), until Step 5 of
  G1 barriers them.
- `SIGNAL`, `PROPAGATE`, `RESUME`, `CANCEL` and yields: the value leaves
  through a fiber field (bypass 7).
- `CLOSURE` (a FUNCENV is not young-eligible; it would cancel anyway).
- Any call through a non-constant register, any cfunction not on the
  allowlist, and `var`-bound callees.

This is the "minimal local version" of S5 that `todos.md` asks for. It
needs no points-to sets, only opcode and callee summaries, and both
binarytrees and merkletrees pass it [S: the opcodes of `bottom-up-tree`,
`item-check`, `make-tree`, `cal-hash`, `get-hash` and `check`].

### 3.3 Entry

`bender_scope_enter(fiber)` runs in O(classes), with no allocation:
1. Push a mark and take `seq = scope_seq_next++`.
2. Save the young cursors and set them to NULL. The first allocation per
   class in the scope then takes a reserve page on the slow path and stamps
   it `scope_seq = seq`.
3. Save and reset `scope_escape_min = UINT32_MAX`.
4. Record `gc_visit_cycle`.

Only plain fibers with young pages enabled get scopes. On proc and strict
fibers, and with `young_on` off, the enter returns a null mark until G1
Step 4.

### 3.4 Runtime escape detection

**Barrier (all early exits).** Write `pc` for the container page's
`scope_seq` and `pv` for the value page's `scope_seq`. If `pv != 0` and
`pc < pv`, set `scope_escape_min = min(scope_escape_min, pc)`.
- **Cost.** One compare of two header words. Both pages are already
  loaded on the cross-page path, and the same-page exit
  (`gc_barrier.c`, C3) is correct as it stands: same page, same scope.
- **Early exits before the value lookup** must run the test too. These are
  the large-container `NULL == page` return and the non-container
  `default:` return (`gc_barrier.c:148–175`). There they look up the
  value's page only when `scope_seq_next` has ever advanced, which is a
  predictable branch.
- **Typed barrier entries.** The typed entries
  (`bender_gc_barrier_array/_table/_record` in `gc_young_pages.c`) get the
  same test before their young fast exit. A young container on a page from
  before the scope is not in the scope.
- **Native code.** `bender_gc_barrier_value` reaches the same function.
  The native birth-store skip is sound: an object born in the scope is on a
  scope page.

**Cancel flag** (`fiber->scope_cancel = 1`). These hooks run only when the
fiber's scope depth is non-zero, so each costs a load and a branch:
- **Allocator.** A non-young (listed) or large allocation by the scoped
  fiber, in `bender_gcalloc_slow_charge` and the listed branch of the fast
  path. This closes bypass 9 and newborn listed holders such as tables.
- **Abstract dispatch.** `GET`, `PUT` or a call on an abstract whose type
  is not a record or tvec. This closes bypass 8: the vtable may keep the
  key or the value in C memory.
- **C roots.** `bender_gcroot` and the `top_dyns` and registry setters.
- **Fiber transfer.** Any signal, resume, error or `ev` suspend that leaves
  or enters the fiber. The marks above the catching frame are popped as
  abandoned.

### 3.5 Exit

`bender_scope_exit(fiber, mark, lo, hi)`. The scope succeeds only if all of
the following hold:
1. the mark is the top of the stack and belongs to this frame (otherwise
   the marks above it are popped as abandoned);
2. `gc_visit_cycle` is unchanged (dropped in Step 4);
3. `scope_escape_min >= mark.seq`;
4. `scope_cancel == 0`;
5. no register in `[lo, hi)` that is live out of the loop body holds a
   pointer onto a page with `scope_seq >= mark.seq`;
6. no register below `lo` was written inside the body. The compiler
   guarantees this by liveness, and it is checked in verify mode only.

**On success:**
- reset every page reachable from the current cursors through `owner_prev`
  down to the saved cursors (all of them carry `scope_seq >= mark.seq`);
- push them back to the young reserve (with its cap), set `scope_seq = 0`,
  and poison them under ASan;
- credit the bytes back to `gc_nursery_bytes`, `gc_young_bytes`,
  `gc_total_bytes`, `next_collection` and the pressure charge;
- restore the saved cursors and clear the dead registers in `[lo, hi)`.

**On failure:** restore nothing. The scope's pages simply stay in the
chain, and its `scope_seq` stamps stay. That is harmless: a later barrier
test can only see them as "newer", which at worst cancels an enclosing
scope. Clear the dead registers anyway.

In both cases, propagate `scope_escape_min = min(saved, current)` to the
outer scope and pop the mark.

**Site adaptivity.** A per-VM table, indexed by a hash of
`(funcdef, site)`, holds a 2-bit state and a back-off counter. After 16
consecutive failures, the site is off for 2^k entries (k at most 12), then
retried. An off site costs one table probe. Collisions cost only
optimisation. The table is per VM, so there are no atomics and no writes
to shared funcdefs.

### 3.6 Why the epoch-stamp trap does not apply

Scope objects are ordinary young objects. A minor inside a scope cancels
it (condition 2), and G1's normal sweep handles the pages. A page reset at
exit saw no collection, so nothing on it was ever stamped, and the next
birth rewrites the header anyway (`gc_alloc_fast.h:137`).

---

## 4. Safety argument

**Claim.** When a scope resets its pages, no object on them is reachable
from any root.

Take an object `o` born in the scope. Then `o` is on a page with
`scope_seq >= seq`. Large and listed births cancel the scope, so they never
reach a reset. Suppose some path from a root reaches `o` at exit. Take the
last edge `h -> o'` of that path that enters a scope page from a holder `h`
that is not on a scope page. One of the following must be true:

- **`h` is an object on a slab page from before the scope, or a large
  object.** The edge was created by a store after `o'` was born:
  - through the barrier, which recorded `scope_escape_min < seq`
    (condition 3); or
  - through a bypass. Bypasses 1, 2 and 4 are statically excluded,
    bypass 5 cannot target scope values before the scope's frame returns,
    bypass 6 stores only cfunctions, bypass 8 cancels, and bypass 9
    cancels.
- **`h` is an object born in the scope on a listed page.** That birth
  cancelled the scope.
- **`h` is a fiber stack slot.**
  - Slots of frames above the scope frame are popped by exit time and are
    not scanned (they lie above `stacktop`).
  - Slots of this frame in `[lo, hi)` are either cleared or checked
    (condition 5).
  - Slots below `lo`, and older frames, are written only by `SET_UPVALUE`
    (excluded) or by returns into them (none happen inside the scope).
- **`h` is another fiber, a channel, an `ev` queue or a fiber field.** Only
  a signal or transfer (cancel) or an abstract dispatch (cancel) can create
  this edge.
- **`h` is a C root, the registry or `top_dyns`.** Cancelled by the hook.
- **`h` is another VM.** Impossible: values cross VMs by marshal (copy) or
  as threaded abstracts, which are never young.
- **`h` is native C locals.** B1 rule 1 (write-through) makes the slots
  authoritative for tagged values. Codegen from the same bytecode treats
  the C locals of `[lo, hi)` registers as dead after `SCOPE_EXIT`, and
  unboxed locals are numbers.

**The static summary is a correctness dependency only for the bypass
classes.** A defect there is the one route to a use-after-free, so the
verify mode in section 6 rechecks every successful reset by marking.

---

## 5. Interactions

| Concern | Effect |
|---|---|
| G1 young pages | Reuses chains (`owner_prev`), the reserve and the bulk reset. Step 2's one-word cursor shrinks the saved state to 9 `top` words. Step 3 (G2) lets tables live in scopes; resource-owner visit pages cancel. Step 5's barrier fixes let the allowlist admit scratch tuples and `SET_UPVALUE` |
| Fibers | One scope stack per fiber. A transfer cancels. Fiber death pops all marks (abandoned); chains go to the orphan list as today |
| Write barrier | One compare on the cross-page path plus the two early-exit tests. lru (13% barrier) may cost at most +0.5% instructions |
| Marshal | Copies; unmarshal allocates fresh objects. Both are non-retaining. Older runtimes' verifiers reject the new opcodes (fail closed). The region-safe flag is re-derived for untrusted images |
| Threads, lanes, `ev/thread` | All state is per VM and per fiber; no atomics; no cross-lane pages |
| Native tier | Executors and B1 lower the opcodes to `bender_scope_enter` and `bender_scope_exit`, exported in `bender-native-alloc.h` under its layout version. Until a tier knows them, no scope is placed in functions that tier takes (`native-skip ... scope`). A safepoint collection cancels (condition 2) |
| Debugger | `debug/stack`, breakpoints and stepping go through signals, which cancel. Optimize level 0 places no scopes |

---

## 6. Verification

- **Verify oracle.** Under `BENDER_GC_VERIFY=1`, every successful exit
  first marks from all roots and aborts if a marked object lies on a page
  about to be reset. This catches defects in the static summary.
- **Aggressive placement** (a test-only compile define) makes every loop
  body and allowlisted straight-line region a scope. All `test/suite-*.ben`
  then run under verify.
- **Mutants** (each must fail verify or the suites): the barrier escape
  test on each of its four paths; the allocator, abstract-dispatch and
  signal cancels; the live-out check; the dead-register clear; admitting
  `SET_UPVALUE`; and skipping the credit-back (a performance mutant:
  `gcstats` counts must change).
- **Tests** (`test/suite-region-scope.ben` plus a C page-accounting test):
  every escape route of section 4 keeps its objects alive; nesting 0–9
  deep; errors caught inside and outside; yield in a callee; a GC inside a
  scope; a site turned off and back on; a cursor restored onto a partly
  used page; `gcsetinterval 1` stress.

---

## 7. Cross-platform

C99 only, with no `__builtin`s on the exit path, no VLAs (`marks[8]` is a
fixed array) and no new TLS (helpers take the VM and the fiber). Page
arithmetic uses `BENDER_SLAB_PAGE_MASK`. Arena-less builds (the Linux
fallback, `BENDER_GC_ARENA=0`, 32-bit, iOS) work unchanged, because scopes
depend on young pages, not on the arena. ASan uses the existing poison
macros. The gates run on GCC and Clang (Linux x86-64 and arm64), MSVC
(`build_win.bat`) and macOS.

---

## 8. Plan, gates and kill criteria

Every step passes the nursery design's common gates (gc-nursery-design.md
§11):
- `make test` and `make test-executors`;
- the GC verify matrix (all `suite-gc-*` and `suite-process-heaps` under
  `BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1`, in both arena modes and both
  scoped modes);
- `asan-arena`;
- `test-callgraph-golden`.

Each step also needs its own mutants and paired instruction counts on
binarytrees, merkletrees and lru, native and plain. A strong-tier
independent review is required for Steps 1–4, under the AGENTS.md model
rule for GC changes.

1. **Runtime only, no compiler.**
   - `scope_seq` in the page header, the fiber mark stack, enter and exit,
     the barrier test, the cancel hooks and the verify oracle.
   - Driven by a test-only cfunction pair (`debug/scope-enter`,
     `debug/scope-exit`), which is not exported in release images.
   - Gate: all suites unchanged, and +0.0 to +0.3% instructions on every
     panel row (the hooks are idle).
   - Kill if the idle hooks cost more than 0.5% on lru.
2. **Static summary and placement** (`region_scope.c`, the new opcodes,
   verifier, asm and the `tools/` tables), with VM lowering only.
   Placement is report-only first: a `--scope-report` line in the
   callgraph output (no environment flag). Then it is enabled.
   - Gate: `make test` with aggressive placement under verify. On the
     plain arm, binarytrees must gain at least 3% instructions and
     merkletrees at least 2%, and `gcstats` must show the fiber minors gone
     on both. Every other row must stay within +0.5%.
3. **Credit-back and site adaptivity tuned. Native lowering** in frame
   executors and B1 light frames.
   - Gate: the native arm reaches the plain-arm gains of Step 2, and lru
     stays within ±0.5%.
   - **Kill criterion for #7:** stop if binarytrees native gains less than
     3% instructions *and* less than 8% time (7-round paired timing on a
     quiet machine, with the contamination guard), or if merkletrees loses
     time. Keep Step 1's oracle and revert placement. Timing is required
     here because the gain is mostly cache misses (1.3); instructions alone
     understate it.
4. **Scopes that survive a minor.**
   - The sweep skips pages with `scope_seq >=` the owning fiber's lowest
     active mark. Survivors there keep their stamps, and the next sweep of
     those pages clears them, as promotion does.
   - The scope then needs only conditions 3–5. This helps depth-14 and
     depth-16 trees, which span a minor trigger.
   - Gate: as in Step 3, plus 16+ collections inside one scope under
     verify.
5. **Widen** after G1 Steps 3 and 5: tables, closures and scratch tuples in
   scopes, with G2 finalizers forcing a cancel.

---

## 9. Expected gain

| Row | Step 2–3 [E] | After Step 4 [E] | Mechanism |
|---|---:|---:|---|
| binarytrees | −3 to −4% instr, −10 to −15% time | −4 to −5% instr, −12 to −20% time | most minors vanish; no promotion, so no free-list slow path; warm reserve pages |
| merkletrees | −2 to −3% instr, −4 to −8% time | −3 to −4% instr, −5 to −10% time | the same, with a larger interpreter share |
| lru | 0 (±0.5%) | 0 | nodes escape into the map, so the site turns off after 16 tries |
| Other rows | 0 to +0.3% | same | idle hooks |

How the ranges are derived:
- The instruction ceiling is the corrected no-minor probe of 1.3.
- The time range comes from the sample shares: GC 17.6% plus slow
  allocation 12% on binarytrees; 9.1% plus about 4.5% on merkletrees. They
  are discounted for the stretch and long-lived trees and for cancelled
  scopes.
- If G1 Step 5 lands first, it takes much of the marking share (its H5:
  binarytrees marking about 100 ms to 30 ms or less). #7 then mainly keeps
  the sweep, promotion and slow-path share, roughly halving the time
  figures above.

Peak RSS should fall too: reset pages are reused from the 128-page reserve
instead of waiting for a minor. That is [H], measured in Step 3.

---

## 10. Owner decisions

1. **Is the hybrid acceptable** (static effects allowlist plus runtime
   barrier check, never a full escape proof)? Or should #7 wait for S5 and
   use proofs only? Recommendation: hybrid, because it is sound by
   construction against the barrier and needs no points-to analysis.
2. **Ordering against G1 Step 5.** The instruction ceiling is small (about
   5%), and Step 5 overlaps on marking. Recommendation: build Step 1 (the
   runtime, idle) whenever convenient, but start Step 2 only after Step 5
   lands and the 1.3 probe is rerun on top of it. If the rerun ceiling is
   below 3% time on binarytrees, close #7.
3. **Placement unit.** Innermost loop bodies only, in Steps 2–3. Function
   bodies and `let` blocks would be later extensions.
4. **Step 4** changes G1's sweep. Schedule it after G1 Step 5 (the
   generational marking that also touches the sweep), or before?
5. **Aside found while measuring (G1 follow-up, not #7):** the allocator
   fast path declines whenever `young_free[cls]` is non-empty, which sends
   about 12% of binarytrees time through `bender_slab_alloc_typed`. Bumping
   a reserve page first and draining promoted-page free slots lazily may be
   a cheap independent win.
