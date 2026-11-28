# Copying nursery: root precision, options and a staged plan

**AI-authored design note.** An agent wrote this analysis and ran the scratch
experiments behind it, at the direction of the orchestrating agent. The user
asked for an SBCL gencgc-style copying young generation, so that
allocation-heavy programs pay only for survivors. No human wrote or reviewed
this note.

- **Repository state.** It is read-only analysis of HEAD `7b2708b18`.
- **Experiments.** They ran only in a throwaway `git archive HEAD` copy at
  `/tmp/nursery-design.TcrUYm`. The instrumentation patch is described in §7.
- **Changes.** No repository source file was changed. Only this document is
  committed.
- **Line references.** All line references are to HEAD `7b2708b18`.

The sweep-drain design note (`gc-sweep-drain-design.md`) has **not landed**:
there is no such file at this HEAD. Its role is covered here by direct
measurement (§1) and by option (c) (§3.3).

Evidence labels:

- **[S]** static reading of the source at the cited lines.
- **[M]** measured in this session.
- **[D]** derived arithmetically from [M] or [S].
- **[E]** estimate from a stated model.
- **[K]** background knowledge of other systems (SBCL, Bartlett, Immix),
  not verified in this session.

Host: Apple M2 Pro, macOS, Apple clang. The 1-minute load average was 4.7–5.1
during timing, so absolute times are caveated.

## 0. Summary

1. **The C stack is not scanned at all today.** Roots are precise and
   explicit:
   - the root array ([gc_roots.c](../../src/core/gc_roots.c):88–144);
   - fiber value stacks;
   - a handful of C fields marked by value.

   C code that holds raw pointers across a VM re-entry relies on the
   non-moving guarantee plus `bender_gcroot`. This includes suspended
   fibers whose C stacks are frozen mid-call. The fiber design itself says
   "the collector cannot see the frozen C stack"
   ([native-fibers.md](native-fibers.md):163–166) [S].
2. **A fully precise copying nursery, option (a), is blocked.** The public C
   API has three properties that rule it out:
   - it hands out raw interior pointers (`BenderArray *`,
     `const uint8_t *`);
   - it lets C frames freeze across a yield;
   - abstract types mark their children *by value*
     ([bender.h](../../src/include/bender.h):1738–1739).

   No collector can update references that it is never shown. Making them
   precise breaks every C extension. That is an API break only the user can
   approve, and it is not recommended.
3. **A mostly-copying nursery, option (b), is feasible.** This is the
   Bartlett scheme, which SBCL uses on x86 [K]:
   - conservatively scan the running and frozen C stacks, plus the
     registers saved at entry;
   - treat every by-value mark as a **pin**;
   - evacuate only what is referenced through precise slots.

   It needs no stack maps for native code: emitted executors already store
   values to frame slots and exit after every collecting helper (§2.4).
4. **A larger blocker sits underneath every option.** On binary-trees,
   14,068,458 of the 14,068,590 young objects that died (99.999%) own a
   separate `malloc` backing store, the array's `data` [M]. A collector that
   never visits dead objects would leak all of them. Copying alone therefore
   buys nothing on this workload. Young arrays must first carry their
   backing inside GC memory (§1.3, stage N5).
5. **On binary-trees, non-moving page reclamation gets almost everything
   copying would.** Its dead young objects are segregated by page almost
   perfectly: at each minor, at most 2 of up to 31,500 swept pages are
   partially live [M]. Option (c) is a bump nursery whose wholly dead pages
   are reset without visiting objects. Option (b) with every page pinned is
   exactly option (c). The staged plan below therefore lands (c) first as
   stage N7a and adds evacuation as N7b behind a second flag.
6. **What is at stake on binary-trees.** GC costs 0.37 s of a 1.87 s plain
   run [M]. Add the array-backing `malloc` (0.13 s [S], from the gap study)
   and first-touch faults (0.11 s sys [M]). The whole plan is worth about
   **0.44–0.59 s, or 25–34% of the gap to SBCL [E]**. That leaves Bender at
   roughly 1.3–1.45 s, about 10–11× SBCL. **The nursery cannot close the
   gap.** The remainder is interpretive dispatch and the call protocol
   ([binary-trees-gap-design.md](binary-trees-gap-design.md) §1, rows 1
   and 3).
7. **Recommendation.** Take option (b) as the target, built in the stage
   order N1–N10 of §4, with every stage default-off until N10. Stop at N7a
   and make a user decision before N7b (evacuation) if the workload panel
   shows no fragmentation benefit.

## 1. What the collector spends today

### 1.1 Collection time by kind

Plain arm, `binary-trees.ben 16`, scratch build with timing only (census
off), three runs [M]:

| Kind | Count | Time |
|---|---:|---:|
| Global minor | 1 | 12–15 ms |
| Scoped fiber minors | 7 | 137–142 ms. Of this, marking is 55–57 ms and sweeping plus the rest about 82 ms |
| Majors | 3 | 218–223 ms |
| **Total** | 11 | **0.37 s of 1.82–1.88 s wall** |

The output matched `expected/perf/binary-trees.16.out` byte for byte [M].

`k-nucleotide.ben` on `input.400000.fa` [M]:

- scoped minors: 137, taking 224–237 ms, of which marking is 106 ms;
- majors: 25, taking 32–41 ms;
- global minor: 1, taking 6–9 ms;
- that is about 0.28 s of 2.33–2.40 s wall.

`fasta 2500000` spends about 11 ms in GC [M]. `spectralnorm` never collects
[M].

### 1.2 Survivors and page segregation

The census counts every listed young object a sweep visits, as live or dead.
It also groups the objects by their 4 KiB slab page (§7) [M]:

| Workload | Collections | Young live (sum) | Young dead (sum) | Dead with external `malloc` | Pages seen | Wholly dead | Wholly dead, no external | Partially live |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| binary-trees 16 | 11 | 3,191,007 | 14,068,590 | **14,068,458** | 137,449 | 111,654 (81%) | **2** | **24** |
| k-nucleotide 400k | 163 | 1,452,782 | 12,684,194 | 128 | 146,689 | 116,418 (79%) | 116,414 | 9,538 (6.5%) |
| fasta 2.5M | 18 | 31,623 | 320,247 | 499 | 8,408 | 7,616 | 7,606 | 43 |
| suite-gc-stress | 23 | 137,598 | 198,081 | 1,471 | 6,427 | 3,144 | 3,086 | 201 (3.1%) |

Per collection on binary-trees, the last fiber minor visited 3,968,531
objects:

- 3,440,571 were dead, all of them arrays with a `malloc` backing;
- 527,960 were live;
- pages: 27,306 wholly dead, 1 partially live, the rest wholly live.

The live young set never shrinks below about 393k objects, because no page
ever becomes old:

- scoped minors never age pages;
- majors reset every age to 0
  ([gc-generational-minor-skip-design.md](gc-generational-minor-skip-design.md)
  §1.2, §3).

So every minor re-marks the long-lived tree.

### 1.3 Consequences for any survivor-proportional design

1. **Dead objects with external resources must be visited.** Today an array
   is a 32-byte slab header plus a `malloc`'d `data` vector
   ([array.c](../../src/core/array.c):60–72), freed at drain. Tables, buffers,
   fibers, funcdefs, detached funcenvs and abstracts all own `malloc`
   memory or finalizers too. Copying or page-resetting reclaims nothing
   until young arrays keep their backing inside the object, or inside other
   GC memory. The experimental inline8 array already does this:
   `data = object->values`, an interior self-pointer
   ([array.c](../../src/core/array.c):49–58). The co-allocation scratch
   candidate was rejected for prototype defects, not on design grounds
   ([binary-trees-coallocation-final-verdict.md](binary-trees-coallocation-final-verdict.md)).
2. **Every young object is on an intrusive heap list.** The link is
   `data.next`, filed at birth
   ([gc_alloc_fast.h](../../src/core/gc_alloc_fast.h):144;
   [gc_barrier.c](../../src/core/gc_barrier.c):352–366). The sweep walks the
   list ([gc_sweep.c](../../src/core/gc_sweep.c):258–341). A page that is
   reset wholesale would leave dangling list links. Nursery objects
   therefore must not be listed. Promotion lists them.
3. **Majors are driven by total allocation, not by promotion.**
   `next_collection += size` runs on every allocation
   ([gc_alloc_fast.h](../../src/core/gc_alloc_fast.h):135;
   [gc_barrier.c](../../src/core/gc_barrier.c):362) and is reset only by a
   major ([gc_collect.c](../../src/core/gc_collect.c):288). So minors that
   reclaim everything would still trigger the same majors. Each of those
   majors drains millions of quarantined minor victims. The trigger must
   count promoted bytes.
4. **Page segregation makes option (c) nearly free on binary-trees.** It
   does not on k-nucleotide, where 6.5% of the pages are partially live and
   would stay fragmented without evacuation.

## 2. Root precision today

The question for each root is: could an object it references be moved, and
what would that need? One rule decides most rows. **A reference the collector
can rewrite in place is precise and movable. A reference it only *reads*,
because it is passed by value or held somewhere unknown, must pin its
target.**

### 2.1 Inventory

| # | Root or holder | How it is found today | Precise? | Can its referent move? | What moving needs |
|---|---|---|---|---|---|
| 1 | **VM value stacks** (`fiber->data`, the frame slots and the argument window) | `bender_mark_fiber` walks the frames ([gc_mark.c](../../src/core/gc_mark.c):522–660) and marks slot values (`bender_mark_many`, 600–633) | Yes: every slot is a `Bender` | **Yes.** The stack itself is `malloc`/lane-pool memory, never a GC object | A slot-updating tracer: `trace_slot(Bender *)` |
| 2 | **Frame headers** `frame->func`, `frame->env` | Same walk, 623–633 | Yes: typed raw pointers | Yes for the header slot. But `run_vm` caches `func` in a C local that is **not reloaded after `maybe_collect`** (`vm_checkgc_pcnext`, [vm.c](../../src/core/vm.c):195–197). `vm_restore` (177–181) runs only after calls and returns | Either reload `func` after a collection runs, or pin the function (the conservative scan in row 4 finds the local) |
| 3 | **The running thread's C stack** | **Not scanned** [S]. There is no stack-bounds or register capture anywhere in `src/core` (grep for `__builtin_frame_address`, stack-base and setjmp-register idioms finds none) | No | **No**, not without a scan. Any C function below a VM re-entry (`bender_call`, `bender_continue` and the like: 31 direct sites in `src/core` [M], plus every C extension) may hold `BenderArray *`, `const uint8_t *` or `Bender` locals | A conservative scan of `[sp, stack top)` plus a `setjmp` register capture at collection entry, with page pinning |
| 4 | **Frozen C stacks of suspended fibers** (`suspend_mode == 1`, Phase 1.1 swap-suspension) | Not scanned. The C API contract is "root them or keep them in VM slots" ([native-fibers.md](native-fibers.md):163–166) | No | No, not without a scan | Scan `[ctx.sp, native stack top)` of every C-frozen fiber. The swap saves x19–x28, fp, lr and d8–d15 on the fiber's own stack ([fiber.c](../../src/core/fiber.c):492–501; x86-64 481–484), so the range covers the registers. Shared-stack procs never suspend with C frames ([gmp-scheduler-design.md](gmp-scheduler-design.md):97–98), so they need no scan |
| 5 | **The resumer chain of the running fiber** (`resume_ctx`, host `base_*` registers) | Not scanned. The registers are parked in fiber fields (`saved_*`, [bender.h](../../src/include/bender.h):1047–1053) | Partly: the parked `Bender *return_reg` points into a C local | No, not without a scan | Scan each resumer stack segment from its saved sp. `return_reg` targets C locals, which that scan covers |
| 6 | **Native executor registers and locals** (generated by `tools/loop-executor*.ben`) | Not scanned | Values: they are stored to `s[]` frame slots before any collecting helper. Pointers: `s = f->data + f->frame`, cached `BenderArray *nxa_` and similar | **Yes, by construction.** Every collecting helper is followed by a reload or an exit. `bender_native_call_enter` collects and the executor returns `BENDER_NATIVE_FRAME` ([vm.c](../../src/core/vm.c):500–503; [loop-executor-call.ben](../../tools/loop-executor-call.ben):331–333). The alias call reloads `s`, stores the result, collects, then exits (`loop-executor-call.ben`:292–296; `vm.c`:419–426). The tail return collects last ([native_inline.c](../../src/core/native_inline.c):134–143). The trampoline reloads `d` after its `maybe_collect` (`vm.c`:574–590) | No pointer maps. A **lint** over the emitted C proves "after a collecting call: reload or return", and the conservative scan is defence in depth (§2.4) |
| 7 | **Callgraph Tier A and wrapper kernels** (`tools/callgraph-*.ben`) | Not scanned. They run as cfunctions on argument slots, and fall back with `return bender_call(...)` in tail position (`callgraph-dispatch.ben`:154, 206; `callgraph-wrappers.ben`:50) | Arguments are precise in `argv`; C locals are not | Yes for `argv`. C locals only through the scan | Covered by the conservative scan; the lint confirms the tail-call shape |
| 8 | **C API "handles"**: `bender_gcroot` | The root array of `Bender` values ([gc_teardown.c](../../src/core/gc_teardown.c):52); `gcunroot` matches by identity (88, 133–140) | The array slot is updatable, but the C caller keeps using **its own copy** | **No.** gcroot is the API's pin | Pin every gcroot'd object. Identity matching in `gcunroot` stays valid only because the object does not move |
| 9 | **Shadow roots, compiler roots (`c->pins`), deferred-mark roots** | Marked by value ([gc_roots.c](../../src/core/gc_roots.c):120–132; [gc_mark.c](../../src/core/gc_mark.c):173–175 defers at depth 0 by `bender_gcroot`) | By value | Shadow and compiler roots: no, since C code holds the same values. Deferred roots are collector-owned | Pin. Deferral is replaced by the evacuator's own work list |
| 10 | **C-field registries in `bender_vm`**: `top_dyns`, `profile_table`, `proc_registry`, `core_env`, `abstract_registry`, `native_leaf_originals`, `root_fiber` ([state.h](../../src/core/state.h):107, 110, 139, 245, 255, 268, 215) | Marked by value at [gc_roots.c](../../src/core/gc_roots.c):94–113, or gcroot'd | The C field is a typed pointer | No, unless each field is traced by address | Pin. They are boot-time, old objects in practice |
| 11 | **Embedded VM tables** `threaded_abstracts`, `active_tasks`, `signal_handlers` (`state.h`:440–442) | Marked by the ev and teardown code | Keys and values are slots | Their keys are fibers and threaded abstracts, which are never nursery objects | Nothing, as long as those types stay out of the nursery |
| 12 | **Symbol cache** `const uint8_t **cache` (`state.h`:258) | A weak, content-hashed pointer set; entries are removed at symbol deinit ([symcache.c](../../src/core/symcache.c):149–170) | Not traced at all | **No** | Keep symbols and keywords **out of the nursery**: they are allocated old, as today, by the listed path |
| 13 | **Code cache** id → `BenderFuncDef *` ([proc.c](../../src/core/proc.c):748–775) and pinned-shared funcdef graphs ([gc_owner.c](../../src/core/gc_owner.c):142–200) | Marked by `bender_proc_code_cache_mark` | No (a C table) | No | Funcdefs, and everything pinned shared, stay out of the nursery |
| 14 | **Cross-fiber remembered set** `xfb` (holders, by value) | Marked as roots, `gc_roots.c`:133–142 | Collector-owned array | Yes | Update the entries in place |
| 15 | **Marshal state**: `st->seen` identity map ([marsh.c](../../src/core/marsh.c):466–477) and unmarshal lookup | Transient, under `bender_gclock` ([marsh.c](../../src/core/marsh.c):777, 1949) | Not applicable | **No collection can happen**, so nothing moves while it is live | Nothing. Keep the lock. Image dictionaries (`make-image-dict`) are ordinary Bender tables keyed by identity; see §2.3 |
| 16 | **Lanes and threads** | One heap per VM. Lane threads are created at [proc.c](../../src/core/proc.c):2045. Values cross threads by marshal or pack. Threaded abstracts are `malloc`'d and refcounted ([abstract.c](../../src/core/abstract.c):133) | Not applicable | Cross-thread payloads are bytes, threaded abstracts and gcroot'd fibers (`BenderEVGenericMessage` `argp`/`argj`/`fiber`, [bender.h](../../src/include/bender.h):2133–2138; threaded channels pack `argj`, [ev.c](../../src/core/ev.c):1636–1651, 1695–1701) | Nothing beyond keeping fibers and threaded abstracts out of the nursery. **No cross-thread safepoint is needed**: a collection stops only its own VM's thread |
| 17 | **Finalizer queue** (the quarantine, `gc_quarantine`) | Unlinked dead blocks, pushed at sweep ([gc_sweep.c](../../src/core/gc_sweep.c):290–319) and drained at majors (`bender_quarantine_drain`, 344–361) | Not applicable | Contains only listed (old-path) objects | Keep finalizable types (abstracts with `gc`, threaded abstracts, fibers, funcdefs) out of the nursery. Finalizer timing is then unchanged |
| 18 | **Weak containers** (`TABLE_WEAK*`, `ARRAY_WEAK`) | Minors keep them strong: the minor weak drop is a no-op ([gc_sweep_heaps.c](../../src/core/gc_sweep_heaps.c):49–55). Majors judge only reachable containers (73) | Slots | Yes: their slots are rewritten by the tracer | Keep weak containers themselves out of the nursery. At minors, trace them strongly (today's semantics) **and update their slots**. Disabled (`BENDER_MEM_DISABLED`) weak containers are judged without being traced (73); they must be traced or excluded before their referents' pages are reused |
| 19 | **Abstract payloads** (19 `BenderAbstractType` definitions in `src/core`, 9 `gcmark` callbacks [M]; channels, parser, PEG, process, streams) | `gcmark(void *, size_t)` calls `bender_mark(Bender)` by value ([bender.h](../../src/include/bender.h):1738–1739) | **No** | **No** | The by-value `bender_mark` becomes **pin-and-trace** during an evacuating collection. Abstracts themselves stay out of the nursery |
| 20 | **FFI** | `bender_ffi_getpointer` returns **interior** pointers to strings, keywords and symbols, and `bender_getbytes` returns them to abstract payloads; it returns buffer `data`, and gcroots functions ([ffi.c](../../src/core/ffi.c):650–671) | No | No: foreign code may keep the pointer after the call | **Pin permanently** on hand-off (a header bit). Buffers are safe while their `data` stays `malloc`'d |
| 21 | **Event-loop and ev-callback marks** (`bender_ev_mark`, `ev_callback(..., MARK)`, chanpends) | By value ([gc_mark.c](../../src/core/gc_mark.c):645–656; `gc_roots.c`:91–93) | No | No | Pin (the by-value rule) |
| 22 | **Native descriptors, the PGO profile and the native epoch** | Profile containers are ordinary barriered arrays. Descriptors are revalidated after every collection (`native_epoch`, [vm.c](../../src/core/vm.c):419–426, 586–590) | Arrays are precise | Yes | Nothing new; `native_epoch++` after an evacuating collection is already the rule |

**Verdict on precision.** Rows 1, 2, 14 and 18 are precise and updatable.
Rows 6 and 7 are precise by discipline. Rows 8–13, 19–21 are by-value or
hidden and therefore pins. Rows 3–5 are invisible today, and a moving
collector must scan them conservatively.

### 2.2 Why "precise" is not reachable (option a)

Making rows 3–5, 8–10 and 19–21 precise would mean:

- a shadow stack or handle scope for every C local that holds a heap
  reference across a possible VM re-entry, in the style of Emacs `GCPRO`
  or V8 `HandleScope` [K]. That covers about 426 core cfunction
  definitions and 31 direct re-entry sites [M], plus every external C
  extension;
- slot-address marking (`gcmark` receiving `Bender *`), which is an ABI
  change to `BenderAbstractType`;
- forbidding C frames from freezing across a yield, which undoes Phase 1.1;
- auditing every pointer that FFI hands out.

The public API promises stable addresses; `bender.h` exposes
`BenderArray.data`, `BenderTupleHead` and the rest. **This is a hard blocker
unless the user accepts a C-API break** (§5).

### 2.3 Identity hashing and address-derived state

An object's address becomes persistent state at these places [S]:

| Site | What depends on the address |
|---|---|
| `bender_hash` default branch ([value.c](../../src/core/value.c):362–372) | Arrays, tables, buffers, functions, fibers, cfunctions, pointers, and abstracts without a `hash` hook. It hashes `murmur64` of the NaN-boxed value: **table bucket positions** of every identity-keyed table. This includes user memo tables, `make-image-dict`/`load-image-dict` reverse lookups, and weak-key tables |
| Eager tuple hash ([tuple.c](../../src/core/tuple.c):45–48) and struct hash (`struct.c`:141) | A tuple or struct containing an identity-typed element **caches** a hash that includes that element's address. A rehash-after-move scheme, which is how SBCL treats `eq` tables [K], cannot repair cached hashes inside immutable values |
| Struct layout | Open addressing by key hash, so an identity-keyed struct's slot positions depend on addresses |
| `bender_compare` default branch (`value.c`:417–423) | **Ordering** of identity types: `sort` of arrays of tables, `<` on functions |
| `pp` (`string_description_b`, [pp.c](../../src/core/pp.c):106, 253, 289, 335) | Printed `<array 0x…>` addresses. These are observable but not semantic |
| `marsh.c` `seen` (466–477), `threaded_abstracts` (1904) | Transient under `gclock`, or keys that are never in the nursery: safe |
| `gc_slab.c` directory, `symcache` | Pages, not objects. Symbols stay out of the nursery (row 12) |

**Migration that keeps behavior byte-identical.**

- **Stable hash.** On LP64, `BenderGCObject` is `{int32_t flags; <4-byte
  pad>; union {next, refcount}}`
  ([bender.h](../../src/include/bender.h):976–982).
  - Name the pad `idhash`. The layout is unchanged on LP64.
  - Add a GC-owned flag bit `BENDER_MEM_IDHASHED`. Bits 28–30 of `flags`
    appear unused: type-specific bits occupy 0x10000–0xF000000
    ([gc.h](../../src/core/gc.h):38–52; `fiber.h`:49–57;
    `bender.h`:1672, 2349, 2367). This must be confirmed by an audit and a
    static assert.
  - On the first identity hash, store exactly today's value, `murmur64` of
    the current boxed address, and set the bit. Later hashes read the
    field. The evacuator copies the header, so the hash survives a move.
  - Every hash value, and so every table iteration order, is identical to
    today's in non-moving mode, which makes this testable by golden
    outputs.
- **Ordering.** `bender_compare` on two identity objects sets a
  `BENDER_MEM_PINNED` bit on both. Address order then stays stable forever.
  A 32-bit hash cannot order distinct objects totally, so it cannot replace
  the address here.
- **FFI.** Set `BENDER_MEM_PINNED` in `bender_ffi_getpointer` and
  `bender_getbytes` for slab objects.
- **Printing.** Either pin on print, or accept that addresses change
  (decision D8).
- **32-bit builds** (`BENDER_32`) have no pad. Use pin-on-hash there, or
  restrict the nursery to LP64 (decision D4).

### 2.4 The native tier needs a lint, not pointer maps

Executors hold four kinds of state across a collecting call [S]:

- the frame base `s` (`tools/loop-executor.ben`:487), which is reloaded
  after stack growth or a call (`loop-executor-call.ben`:293);
- typed object locals (`nxa_`, `nxt_`);
- unboxed numerics;
- `pc`.

**Collecting helpers reachable from native code:**

- `bender_native_call_enter` / `captured_call_enter`;
- `bender_native_alias_call` followed by `alias_after_call`;
- `bender_native_tail_return`;
- `bender_native_maybe_collect`, which `native_inline.c`:142 and
  `native_private.c`:302 call;
- the trampoline's `maybe_collect`.

**What happens after each one:**

- In every case the emitted code stores live values into `s[]` first
  (`vm.c`:419–421, the comment "The caller has already stored the result in
  a scanned frame slot").
- It then returns or exits.
- `native_private.c`:302–306 continues after the collection, but only with
  pc and frame bookkeeping.

The executors therefore carry no heap pointer across a collection. The
requirement is to **prove** it mechanically, with an emitted-C lint and a
move-every-safepoint stress mode (N3, N8). Emitting stack maps is not
needed. That would be impossible anyway through a C compiler without a
shadow stack.

The native `mkscr` store (`tools/loop-executor.ben`:807) is a known barrier
bypass. It matters only for generational pruning (N9). It does not matter
for full-trace minors.

### 2.5 Barriers: needed for pruning, not for evacuation

A minor that **traces the whole live heap** visits every live holder and
rewrites its slots, so it needs no remembered set. This is what every minor
does today: scoped minors mark the full root set by default
([gc_collect_scoped.c](../../src/core/gc_collect_scoped.c):280–291), and the
minor gate is inert
([gc-generational-minor-skip-design.md](gc-generational-minor-skip-design.md)
§1). Barrier bypasses therefore cannot cause a dangling forward under
full-trace evacuation.

They become correctness-critical only when a minor stops tracing clean old
objects (stage N9). At that point all of the minor-skip note's §2.4 items
are prerequisites, with "dangling forward" replacing "premature free" as the
failure:

- the scratch tuple, `mkscr`, the upvalue set, environment detach and the
  FFI alias rewrite;
- fibers and abstracts treated as always-scan;
- large objects born holding young values;
- extensions writing `BenderArray.data` directly.

What full-trace minors still cost is the marking of the old live set. On
binary-trees that is about 0.07 s per run: 55–57 ms of fiber-minor marking
plus the 12–15 ms global minor [M].

## 3. Design options

All three options share these constraints:

- **Allocation never collects** ([gc_barrier.c](../../src/core/gc_barrier.c):352–360).
  This invariant is what makes C code safe today between VM re-entries. A
  full nursery takes another page and lets the next `maybe_collect` safe
  point collect.
- **Old space stays as it is:** non-moving, listed, mark-sweep, quarantined
  and trimmed. Only the young generation changes.
- **The nursery is a set of fiber-private, pure-owned cursor pages**
  (`nursery_cur`). It holds only eligible types. Everything else takes
  today's listed path.

### 3.1 Option (a): full copying nursery with precise roots

- **Correctness prerequisites.**
  - Every row of §2.1 made precise: handle scopes in all C code, slot-based
    `gcmark`, no C-frozen suspension, an FFI pinning API.
  - `run_vm` reloads `func`, and every cfunction reloads from `argv` after
    any re-entry.
- **Barrier and remembered set.** None for full-trace minors. For pruning,
  all §2.5 bypasses fixed, plus a precise slot or card remembered set.
- **Identity hashing.** As in §2.3, in the header pad.
- **Native code.** The executors are already compliant. Tier A kernels and
  every C wrapper need handle scopes.
- **Strict isolation and lanes.** Evacuate into pages with the same owner
  and isolation, so `BENDER_MEM_ISOLATED` and the page owner stay in
  agreement (9038e2fb7's invariant).
- **Threads.** There are no cross-VM pointers, so this is per-VM only.
- **Marshal.** Unchanged: it runs under `gclock`.
- **FFI.** Explicit pin and unpin API, a breaking change.
- **Cost.** Not achievable without breaking the C API; NO-GO (§5, B1).

### 3.2 Option (b): mostly-copying (Bartlett) nursery

This is the SBCL x86 approach [K].

**Collector shape.**

- An evacuating minor first captures registers with `setjmp`.
- It scans conservatively:
  - the current stack, `[sp, top)`;
  - every resumer segment;
  - every C-frozen fiber stack.

  A word is a candidate if its low 47 bits (`BENDER_NANBOX_PAYLOADBITS`,
  [bender.h](../../src/include/bender.h):790–791; pointer shift 0 on macOS
  arm64 and x86-64, 326–341) fall on a nursery page. That test is
  `bender_slab_page_for` plus a nursery flag
  ([gc_slab.c](../../src/core/gc_slab.c):242). Interior pointers resolve to
  the page. Every hit pins its page.
- By-value marks pin their targets (§2.1 rows 8–13, 19–21).
- Then a Cheney scan evacuates every unpinned, precisely referenced nursery
  object:
  - copy the whole size-class slot (≤ 512 B, so no per-type size function
    is needed);
  - fix the self-pointers (`data` of a co-allocated or inline array);
  - write the forwarding address into `data.next`, which is free because
    nursery objects are unlisted, and set `BENDER_MEM_FORWARDED`.
- Pinned pages are swept per slot and promoted in place, or aged.
- Every other nursery page is reset wholesale.

**Correctness prerequisites.**

- Nursery-eligible types are external-resource-free at first: strings (not
  symbols or keywords), tuples, structs, and arrays with co-allocated
  backing (N5).
- Tables, buffers, closures and funcenvs come later, behind their own
  representation work.
- Fibers, funcdefs, abstracts, weak containers and threaded abstracts never
  enter the nursery.
- Every by-value mark path must pin. Defaulting `bender_mark(Bender)` to
  pin-and-trace makes this fail-safe: only the new `trace_slot(Bender *)`
  moves.
- A verification mode must catch hidden references (N8).

**Barrier and remembered set.** None for full-trace evacuating minors
(§2.5). For N9 pruning: all bypasses fixed, plus a remembered set of old
objects (the minor-skip note's option D, sticky mark bits). The barrier
already sees every store into an old slab container.

**Identity hashing.** As in §2.3: pad hash, plus a pin bit for comparison
and FFI.

**Native code.** The lint (§2.4). The scan covers registers and spills. No
stack maps.

**Strict isolation and lanes.**

- A scoped fiber minor evacuates only that fiber's nursery. It still traces
  everything (today's full-root default), so references from other fibers
  are rewritten.
- A strict proc's survivors go to that owner's isolated pages.
- Strict procs keep their own free lists (`strict_free`, 9038e2fb7).
- A dying fiber's nursery pages are evacuated at its death reap, or at the
  next global minor.

**Threads.** Per-VM heaps and per-VM collections. Each VM scans only its
own thread's stacks, and its fibers' stacks.

**Marshal.** Unchanged (under `gclock`). Image dictionaries keyed by
functions keep working through the stable hash.

**FFI.** Permanent pin bit on hand-off. Function arguments are already
gcroot'd, and therefore pinned.

**Residual risk.**

- **Disguised pointers:** a compiler keeping only an out-of-object derived
  pointer. Boehm and SBCL accept this risk [K]. Page-granular pinning
  narrows it to pointers that leave the page.
- **False retention:** a non-pointer word that looks like a nursery
  address. This is bounded and harmless. The payload test applies only to
  NaN-boxed pointer tags, or to words whose upper 17 bits are zero.

**Runtime cost on binary-trees [E].**

| Part | Estimate | Basis |
|---|---|---|
| Copying | ≈ 0.01–0.02 s | The long-lived tree is copied once (131k objects). In-construction trees average about 65k survivors per minor × about 10 minors × about 25 ns |
| Stack scan | Microseconds | The binary-trees C stack is a few frames |
| Full-trace marking | Remains at ≈ 0.07 s | Until N9 |

**Engineering cost [E].** About 4–6k lines including tests, over the ten
stages of §4. Strong-tier review for N2, N6 and N7.

### 3.3 Option (c): non-moving bump nursery with page reclamation

This option is in the spirit of Immix and sticky mark bits [K].

**Collector shape.**

- The same unlisted, fiber-private nursery pages, eligible types and
  co-allocated backings as in (b).
- Marking counts live objects per page: the stamp increments
  `page->marked`.
- After the mark:
  - a nursery page with `marked == 0` is reset (bump := 0) with no object
    visit;
  - a partially live page either stays a nursery page with age 1 (it is
    not allocated into again), or is promoted in place by sweeping its
    slots and listing its survivors.
- It is option (b) with every page pinned.

**Correctness prerequisites.**

- (b)'s type restrictions and co-allocation.
- Promoted-byte major accounting.
- The weak and disabled-container rule of row 18.
- No forwarding, no conservative scan, no identity-hash work, no native
  lint. Nothing moves.

**Barrier and remembered set.** As in (b): none for full-trace minors;
everything in §2.5 for pruning.

**Identity hashing.** No change.

**Native code.** No change.

**Strict isolation and lanes.** Pages keep their owner. This is simpler
than (b).

**Threads, marshal and FFI.** No change.

**The sweep-drain alternative.** Draining the quarantine at minors (the gap
study's option b, and the unlanded sweep-drain note) frees per dead
object. It cuts RSS by about 55% but leaves speed within the CI
([binary-trees-gap-design.md](binary-trees-gap-design.md):331–340).
Option (c) frees per *page*, which is the step that removes the per-object
cost.

**Runtime cost on binary-trees [E].** Nearly the same as (b). There are at
most 2 partially live pages per minor [M], so no evacuation is needed.

On k-nucleotide, 6.5% of the pages are partially live [M]. They would be
aged, swept per slot or promoted fragmented. RSS and sweep cost on such
workloads are where (b) earns its extra machinery.

**Engineering cost [E].** About 2–3k lines. Most of it is shared with (b).

### 3.4 Comparison

| | (a) precise copying | (b) mostly-copying | (c) page-reclaim, non-moving |
|---|---|---|---|
| C API | **Breaks** | Kept | Kept |
| Conservative scan | No | Yes (stacks only) | No |
| Forwarding and slot tracer | Yes | Yes | No |
| Identity-hash migration | Yes | Yes (pad hash, pin bits) | No |
| Native code | Handle scopes in C | Lint only | Nothing |
| Co-allocated young backings | Required | Required | Required |
| Remembered set | Only for pruning | Only for pruning | Only for pruning |
| Fragmentation | Compacts | Compacts except pinned pages | Retains sparse pages |
| binary-trees gain | ≈ (b) | 0.44–0.59 s with N9 | ≈ (b) within 0.02 s |
| k-nucleotide gain | ≈ (b) | Sweep cost and RSS both drop | Sweep cost drops; RSS improvement smaller |
| Risk | Prohibitive | High, but contained by flags and verification | Medium |

## 4. Recommendation and staged commit sequence

**Target: option (b).** It is the only design that keeps the C API and still
compacts the young generation, which is what the user asked for.

The stages are ordered so that **(c) is a milestone on the way** (N7a). That
gives the binary-trees win with the least moving machinery. Evacuation (N7b)
then comes on top of verified infrastructure.

**Common gates for every stage:**

- `make test` (which includes `test-layout`, `test-gc-alloc-fast-parity`
  and `test-array-ensure`);
- all `test/suite-gc-*.ben`, in both arena modes;
- `BENDER_HEAP_VERIFY=1` and `BENDER_GC_VERIFY=1` (with
  `BENDER_GC_VERIFY_OLD_HOLDERS=1`), in both `BENDER_GC_SCOPED_MODE`s;
- `make asan-arena` / `tools/asan-arena.sh`, and the ASan plus UBSan GC
  suites;
- `make test-executors` with `NATIVE_EXECUTORS=1`;
- `make test-callgraph-golden` and `test-callback-refresh`;
- `make fibertest`;
- all nine `expected/perf` oracles on the plain and native arms;
- guarded paired timing: 7 rounds, the 15% contamination guard and a
  bootstrap CI.

Gap shares below are fractions of the binary-trees gap, about 1.74 s
(1.87 s plain [M] minus SBCL's 0.13 s).

| Stage | Change (default-off unless noted) | New gates and tests | binary-trees gap share |
|---|---|---|---|
| **N1** Barrier-bypass fixes | The minor-skip note's §5 hygiene commits: real aging in `suite-gc-minor`, the inert-gate invariant under `HEAP_VERIFY`, and the shadow remembered-set audit. Then barriers on the scratch tuple ([vm.c](../../src/core/vm.c) `JOP_MAKE_SCRATCH_TUPLE`), native `mkscr` (`loop-executor.ben`:807), the upvalue set, `bender_env_detach` and the FFI alias rewrite. Declare fibers and abstracts always-scan, keep a large-holder list, and document the rule for extension `data` stores. Behavior-preserving, so default **on** | The per-store-path old→young cases of the minor-skip note §4.2, each failing under a dropped-barrier mutant. The shadow audit reports zero | 0% (prerequisite for N9 only) |
| **N2** Root enumeration | (i) A `bender_gc_conservative_scan` over the current stack, resumer segments and C-frozen fibers, plus `setjmp` registers. It runs in **report-only** mode under `BENDER_GC_ROOTSCAN=report`. (ii) Split marking into `bender_mark` (by value, pins when evacuating) and a collector-only `trace_slot(Bender *)`. (iii) A documented root inventory (this note's §2.1) as a test checklist | A C test (`test/c/`) that freezes 3-deep C frames holding raw `BenderArray *`, a `const uint8_t *` interior pointer and a NaN-boxed value in a callee-saved register across a yield, then asserts that the scan finds all three pages. Fibertest variants. A false-positive counter over the GC suites (budget: no pinned-page growth across 10⁴ minors in `suite-gc-stress`) | 0% (scan cost µs per collection) |
| **N3** Native safe-point discipline | Lint `tools/native-gc-lint.ben` over all emitted executor and Tier A C: after any call to a collecting helper, `return` or reload `s` with no use of an earlier object local. `run_vm` reloads `func` from the frame when a collection actually ran (inside the `BENDER_UNLIKELY` branch of `maybe_collect`). Behavior-preserving, default **on** | The lint runs in `test-executors` over every emitted test image and the benchmarks, and fails on a seeded violation. `make test-layout` (the `run_vm` offset) | 0% (±0.5% layout) |
| **N4** Identity-hash migration | Name the pad `idhash`, add `BENDER_MEM_IDHASHED` and `BENDER_MEM_PINNED`, with a static assert on bit ownership. Hash on first use with today's formula. Pin on compare, on FFI hand-off and optionally on print. LP64 only | Byte-identical outputs of every suite and oracle against HEAD, including table iteration order. A C ABI test that `sizeof` and `offsetof` are unchanged for every public type. Hash-equality checks that hit the stored hash. `bender_compare` stability across a forced collection | 0% (±0.3% on table-heavy code) |
| **N5** Young representation: co-allocated small-array backing | Arrays born with capacity ≤ K (K = 2–8, settled by measurement) carry `data` inline, generalizing inline8's self-pointer. Growth moves to `malloc` and re-files the array as listed. This needs its own scratch-then-commit cycle that satisfies every gate the co-allocation verdict lists: inline8 preserved, nonzero dynamic counts, OOM injection, mutants | `test-array-ensure`; a growth, spill and trim lifecycle test; a `cfun_array_new_filled` path counter (≥ 99% inline on binary-trees). Marshal round trips of co-allocated arrays. The C API rule "never `free`/`realloc` `array->data`" pinned by a test | **5–7%** (0.08–0.13 s: no `malloc(16)` or its `free`, against 64-B slots instead of 32 B) [E] |
| **N6** Forwarding pointers | `BENDER_MEM_FORWARDED` and a forward in `data.next`; a Cheney evacuator for the eligible types; interior-pointer and self-pointer fixups; slot rewrites for every precise holder (rows 1, 2, 14, 18). Exercised only by a debug evacuation, `debug/evacuate-nursery`, inside a forced collection | Suites under `BENDER_GC_EVACUATE_EVERY=N`, which evacuates every Nth forced collection. After each evacuation, a full heap verify asserts that no slot points at a forwarded object | 0% |
| **N7a** Nursery behind a flag: page reclamation | `BENDER_NURSERY=pages`. Eligible types bump-allocate on unlisted fiber-private pages. Per-page live counts are taken at mark. Dead pages are reset wholesale; partially live pages age once, then promote in place, listing their survivors. Major pressure counts promoted bytes. Weak and disabled-container rule per row 18 | Census parity: `HEAP_VERIFY` live counts are exact. A scoped-minor O(own) test (`suite-gc-profile-scoped` bound). The strict-proc suites (`suite-gc-strict-slot-reuse`, `suite-process-heaps`, the A3 test `test-gc-proc-minor-no-candidates`). Weak suites (`suite-ev2`). RSS bound on binary-trees | **16–22%** (0.28–0.38 s: no fiber-minor sweep ≈ 0.08 s, majors 0.22 → about 0.02 s, about 0.05–0.08 s of the 0.11 s sys first-touch) [E] |
| **N7b** Nursery behind a flag: evacuation | `BENDER_NURSERY=copy`: N2 pins, plus N6 evacuation into an aging step (survive 2 minors before old) at the N7a reclamation points. Pinned pages promote in place | Every N8 mode on the full suite list. Pinned-page counters. Paired timing on binary-trees, k-nucleotide and the GC-heavy suites | ≈ 0% on binary-trees (±1%, no fragmentation to remove [M]); the gain lies in RSS and sweep cost elsewhere |
| **N8** Verification modes | (1) **From-space poison**: reclaimed or evacuated pages are ASan-poisoned or filled with `0xDEADBEEF`-boxed NaNs, and `mprotect`ed in a separate debug arena. (2) **Move at every safe point**: `BENDER_NURSERY_STRESS=1` evacuates at every `maybe_collect`. (3) A shadow check that every slot reachable after a collection points to a non-forwarded object. (4) A conservative-scan audit: every pinned page is justified by a found word, logged. (5) Lint enforcement in CI | The full suite list (§4 common gates) under (1)+(2). `fibertest`, `tools/fiber-c-test.c`, the ev, proc and lane matrices (`test-lanes-matrix`). The benchmark oracles under stress at N=10 | 0% (debug only) |
| **N9** Generational pruning (optional, own flag) | Sticky old bits and remembered old holders (the minor-skip note's option D). Minors stop tracing clean old objects. Requires N1 to be complete, with the shadow audit green | The minor-skip note's `gcskip-hole` repro must pass with S and abort without it. Prune counters > 0 in real suites | **2–3%** (0.04–0.06 s of the 0.07 s full-trace marking) [E] |
| **N10** Default-on decision | Enable `BENDER_NURSERY=pages` or `copy` (and optionally N9) by default, on the evidence | All gates; a workload panel (the nine benchmarks plus the GC suites) showing no RSS or time regression above noise; an independent strong-tier review | Sum: **≈ 25–34%** (0.44–0.59 s) [E] |

**Order of commits.**

- Each stage is one or more atomic commits, and each is independently
  testable.
- N1, N3 and N4 are behavior-preserving and can ship default-on early.
- N2, N5 and N6 are dormant until N7.
- N7a and N7b each sit behind their own value of the flag.
- N8's poison and stress modes must exist before N7b is used for anything
  but development. Build them alongside N6 and N7, and treat their green
  runs as N7b's gate.

**Why this order and not copying first.**

- N5 and N7a carry about 90% of the binary-trees benefit and need none of
  the moving machinery.
- If the user decides after N7a that compaction is not worth the
  disguised-pointer risk, the project ends in a stable state with (c).
- Nothing in N2, N4 or N6 is wasted if N7b proceeds.

## 5. Blockers and decision points

### Blockers that cannot be overcome within the current C API

- **B1. Full precision (option a).** Raw pointers in C frames across VM
  re-entry and C-frozen suspension, by-value `gcmark`, and FFI-retained
  pointers are part of the public contract (§2.2). Only a C-API break
  removes them.
- **B2. FFI pointers retained by foreign code.** No scan can find them. The
  only sound policy is a permanent pin on hand-off (§2.3).
- **B3. Disguised pointers in compiled C.** The conservative scan assumes
  that a live heap reference appears somewhere on the stack or in saved
  registers as an address on the object's page. This cannot be proven for
  all compiler output. It can only be tested (N8) and accepted, as SBCL and
  Boehm do [K].
- **B4. The gap itself.** A nursery addresses at most about 0.6 s of the
  1.74 s binary-trees gap. About 0.95 s is interpretive dispatch and the
  call protocol (the gap study, rows 1 and 3), which no GC design touches.
- **B5. Dead young objects with `malloc` backings.** Without N5 (and
  equivalents for tables and buffers), no survivor-proportional collector
  gains anything on binary-trees, because 99.999% of its dead young objects
  carry a backing (§1.2).

### Cell-pool compatibility with N5 (AI-authored clarification)

A VM-owned pool of separately allocated small-array backing cells is a
standalone sweep optimization, not the inline/self-pointer N5 representation.
Each dead array must return its cell individually under the current collector;
the pool alone does not make dead-young reclamation survivor-proportional.
A future nursery could add nursery-region or epoch ownership and bulk cell
reclamation, subject to a separate design and correctness review. The user has
approved GC-owned small-array storage and the associated C ownership contract;
that approval does not approve N5's inline/self-pointer object layout or bulk
reclamation. Those remain separate future decisions.

### User decision points

- **D1. Accept conservative stack scanning** with its B3 residual risk and
  false retention, or stop at (c).
- **D2. Representation change for young arrays** (N5). An array's `data`
  may point inside the array object until it grows. Extensions must not
  `free` or `realloc` `data` themselves.
- **D3. Public header change.** Naming the LP64 pad `idhash` in
  `BenderGCObject` keeps the layout identical, but it is a visible
  `bender.h` change.
- **D4. Platform scope.** The nursery only on LP64 NaN-boxed builds. 32-bit
  and `BENDER_NO_NANBOX` builds keep today's collector.
- **D5. Finalizer and weak timing.** Keep it unchanged, as recommended:
  finalizable types and weak containers stay out of the nursery, and weak
  containers are strong at minors. Or allow minor-time clearing, a
  behavior change (the gap study's C7).
- **D6. Major-trigger policy.** Count promoted bytes instead of allocated
  bytes. This changes the GC schedule and any test or statistic that
  counts majors.
- **D7. FFI pin-on-hand-off** as a permanent pin.
- **D8. Pin on print** (stable `<array 0x…>` text), or accept that printed
  addresses change after a move. Pin on `compare` is recommended without
  option.
- **D9. Proceed from N7a to N7b**, decided on measured fragmentation and RSS
  on the workload panel and on D1.
- **D10. Tenuring and nursery size.** Use an aging step of 2 (recommended),
  and keep the live-scaled minor trigger. A fixed nursery would multiply
  full-trace marking until N9.
- **D11. Whether to do N9** (pruning) at all. Its prize on binary-trees is
  2–3%. It is larger on k-nucleotide-like workloads, where marking is 106
  of 225 ms of minor time [M].
- **D12. Default-on** (N10).

## 6. Relation to earlier notes

- [binary-trees-gap-design.md](binary-trees-gap-design.md) §2.3(c) listed
  six prerequisites. Their status here:
  1. Precise roots: replaced by conservative scan plus pin-by-value (§3.2).
  2. Identity hashing: solved without an ABI change on LP64 (§2.3).
  3. Barrier completeness: needed only for pruning (§2.5).
  4. Native code: a lint, not stack maps (§2.4).
  5. Weak references and finalizers: kept out of the nursery (rows 17
     and 18).
  6. Heap structure: unlisted fiber-private nursery pages, with promotion
     into today's lists.
- [gc-generational-minor-skip-design.md](gc-generational-minor-skip-design.md)
  supplies N1's bypass list and N9's design (option D). Its "dirty pages
  are never roots" finding is why N9 must ship with a root scan of
  remembered holders.
- The recent GC commits are compatible with every stage:
  - 3c5b8de50 (the allocation page is handed back);
  - 8a69eed96 (same-page barrier exit; it compares addresses at store time
    only);
  - 9038e2fb7 (strict slot isolation; the evacuator must copy into
    same-owner isolated pages);
  - 7b2708b18 (the inline bump fast path; N7 adds a nursery filing branch
    to `bender_gcalloc_fast` and must keep `test-gc-alloc-fast-parity`
    byte-identical with the flag off).

## 7. Reproducibility

- **Scratch root:** `/tmp/nursery-design.TcrUYm`, ephemeral. It is
  `git archive HEAD` (`7b2708b18`) built with `make -j8 build/bender`.
- **Patch:** `nursery-census.patch`, 148 lines, touching `gc_sweep.c`,
  `gc_collect.c` and `gc_collect_scoped.c`.
  - `NC_CENSUS=1`: per-collection young live and dead counts, survivor
    bytes, dead objects with external `malloc`, and the per-page wholly
    dead and partially live census, taken inside `bender_sweep_list`.
  - `NC_TIME=1`: per-kind collection clocks, plus the fiber-minor marking
    split at `gc_collect_scoped.c`:387.
- **Commands:**
  `env -i NC_CENSUS=1 BENDER_NO_PROFILE=1 LC_ALL=C ./build/bender
  bench/benchmarksgame/binary-trees.ben 16`. The same with `NC_TIME=1`.
  The k-nucleotide run reads `< expected/input.400000.fa`. Every run exited
  0.
- **Census-on timings are inflated** (2.45 s wall, against 1.82–1.88 s with
  the census off). §1.1 uses only `NC_TIME` runs.

| Artifact | SHA-256 |
|---|---|
| `nursery-census.patch` | `fbb5bdbe594bffd7c3fa43ad77f1a6465e75dbea02684aef707806186e41bf44` |
| `nc16.txt` (binary-trees census) | `48cfc29a89898ba32baa653b8f72cca606f675f119f7e21daa390534d7f27521` |
| `nc-k-nucleotide.ben.txt` | `24a07c5353d56e94fb978e83533f6990be6c14d590e460b1a66ac0524687ac9c` |
| `nc-fasta.ben.txt` | `02076b71557c042b2e143ccf481134fc5d10b3a95bcebdb6d8c79609ecfa9121` |
| `nc-stress.txt` (suite-gc-stress) | `1977b840bf4e3bcaceb99e30f8379e36ce2d7530874b847d2e57fefe6c230ef3` |
| `out16.txt`, identical to `expected/perf/binary-trees.16.out` | `3b9e63e2b3523d282d08c35b889a2343c0ee7a24a2540ce6a41bc58f782cd7ff` |
| `binary-trees.ben` | `96434d1a4bea57a3d37d71416f8fac355f584400bb2f2fdbeb48e7491f9692e5` |

**Limitations.**

- The host was loaded.
- The census sees only listed objects a sweep visits. A global minor sweeps
  only the global lists.
- Gains are estimates from component times. They are not measured
  ceilings, and each stage must measure its own.
- The abstract-type and re-entry counts come from greps and may miss
  macro-generated definitions.
- SBCL and Bartlett facts are background knowledge, not verified here.

## 8. Fit with the per-fiber design (user question)

**AI-authored answer** to a question the user asked through the
orchestrating agent. The user has already approved D2 (GC-owned storage for
small young arrays) and D6 (major trigger on promoted bytes). Before deciding
D1, the user set a hard constraint: the current GC was designed to be fast
and to let Bender reach Erlang-level performance with a million fibers, and
no change may compromise that.

The numbers below come from the same scratch build (HEAD `7b2708b18` plus the
inert census patch, with `NC_TIME=1`). It ran on one VM: `(proc/lanes)` is 0
by default [M].

### 8.1 How the current design works

**Each fiber owns its pages and its object lists.**

- Every fiber has an owner id. Every 4 KiB slab page records its owner, a
  `mixed` flag and an `isolated` flag
  ([gc_internal.h](../../src/core/gc_internal.h):122–147).
- New objects are filed on the allocating fiber's own heap lists
  ([gc_barrier.c](../../src/core/gc_barrier.c):352–366;
  [gc_alloc_fast.h](../../src/core/gc_alloc_fast.h):144).
- A fiber does not get private pages until it has allocated 4 KiB in total.
  Until then, it and every fiber being constructed share cursor pages
  ([gc_alloc.c](../../src/core/gc_alloc.c):123–170). This "earned a page"
  rule is what keeps a parked proc small.
- Measured: 1M parked procs take 1.74 GB peak RSS, about 1.7 KB per proc
  including the stack, and spawn in 1.97 s [M].

**Each fiber is collected on its own schedule.**

- A fiber's minor fires on that fiber's own allocation, scaled by its own
  live-set snapshot
  ([vm_gc_gate_impl.h](../../src/core/vm_gc_gate_impl.h):57–66). A fiber
  that allocates little never collects.
- A proc with nothing young to free returns at once
  ([gc_collect_scoped.c](../../src/core/gc_collect_scoped.c):260–265).
- Completion minors are skipped. A dead fiber's lists are handed to the
  global lists instead ([ev.c](../../src/core/ev.c):2885–2899).
- The **sweep** walks only the collecting fiber's own lists
  ([gc_sweep_heaps.c](../../src/core/gc_sweep_heaps.c):474–476).

**Correction: the mark is not proportional to one fiber's heap.**

- By default, a scoped minor **marks the whole live world**: the full root
  set, including every queued and parked fiber, traced deep
  ([gc_collect_scoped.c](../../src/core/gc_collect_scoped.c):165–191,
  280–291).
- The old narrow mark was unsound, so it is now opt-in
  (`BENDER_GC_SCOPED_FULLROOTS=0`).
- The source states it directly: "The cost is O(live) per scoped collection,
  which the proportional trigger amortizes."
- The design scales to a million fibers because **minors are rare and
  amortized**, not because each one is small.

Measured on `bench/spawn-exit-scaling.ben 1000000 100000` [M]:

- per-spawn cost is flat at 0.87–2.0 µs;
- the exceptions are the buckets that contain a minor: 4.41 µs and 6.92 µs;
- 7 fiber minors took 765 ms, of which marking was 680 ms, so about 110 ms
  each at about 1M live procs;
- 4 majors took 386 ms;
- per-exit cost is 0.39–0.52 µs.

On `bench/wave.ben 1000000` [M]:

- total 2.22 s;
- 6 minors took 317 ms, of which marking was 279 ms;
- 4 majors took 452 ms.

**Lanes and threads.**

- Each lane is an OS thread with its own VM and its own heap
  ([proc.c](../../src/core/proc.c):2045).
- Values cross lanes by copy. A collection stops only its own thread, so
  there is no global stop.
- Inside one VM, fibers are green threads, so one fiber's minor pauses that
  VM's other fibers for its duration. At 1M live procs on one VM that pause
  is about 50–110 ms [M].

**Strict procs.**

- `proc/spawn-isolated` ([proc.c](../../src/core/proc.c):3506, 3522) gets
  isolated, owner-pure pages.
- A store that would let an isolated object escape panics in the barrier.
- A strict proc has its own per-proc collection
  ([gc_collect_scoped.c](../../src/core/gc_collect_scoped.c):565–683). It
  also marks the full roots by default (626–628) and sweeps only its own
  objects.
- Plain `proc/spawn` is not strict (proc.c:1407, 1712).

**What non-moving objects buy:**

- C code may hold raw pointers between calls back into the VM;
- a private fiber may freeze in the middle of a C call;
- abstract types mark their children by value;
- FFI keeps raw pointers;
- identity hashes are plain addresses;
- a fiber never needs spare "to-space" pages to copy into.

### 8.2 The three options at a million fibers

**Common ground for all three options.**

- Each VM is still collected by itself and on one thread, so lanes and
  threads behave as today.
- Spawning does not change. Construction keeps using the shared cursor, and
  fibers and closures keep today's allocation path.
- None of the options changes the full-world marking that dominates scoped
  minors at 1M procs (680 of 765 ms above). Only N9 could make a fiber
  minor cost proportional to that fiber's own heap. N9 makes old objects
  sticky and makes the narrow mark sound, and it depends on finishing N1.

**Option 1: stop at non-moving page reclamation (N7a). Nothing moves.**

- *Per-fiber memory.*
  - Nothing is added to `BenderFiber`.
  - Only fibers that already have private cursor pages (they have earned
    4 KiB) allocate on nursery pages. Small fibers stay on shared pages,
    exactly as today.
  - The page header grows from 48 to 64 B: a per-page live count, plus a
    link that chains a fiber's older nursery pages off its current cursor
    page. That replaces a per-fiber list head.
  - Slots per page stay identical in all 8 size classes: 126, 63, 42, 31,
    21, 15, 10 and 7 [M, computed with the struct layout].
- *Per-collection cost.*
  - The mark is unchanged.
  - The sweep goes from one visit per object on the fiber's own lists to
    one reset per wholly dead page, plus a per-slot visit of each partially
    live page.
  - No other fiber, and no C stack, is scanned.
- *Pauses.* Collections stay per fiber, and other lanes keep running.
  Pauses within a VM can only get shorter, because the sweep part shrinks.
- *A dead fiber's nursery pages* are handed over the same way its lists are
  today (ev.c:2893), and the next global minor reclaims them page by page.
- *Verdict.* Preserves the million-fiber property by construction, subject
  to the gates in §8.3.

**Option 2: conservative stack scanning with pinning (mostly-copying, N7b).**

- *Per-collection cost.*
  - Before it copies anything, an evacuating minor scans the current C
    stack, the chain of fibers that resumed it, and every fiber frozen
    inside a C call.
  - Procs run on shared stacks by default
    ([vm.c](../../src/core/vm.c):4158–4165), and a shared-stack fiber
    cannot freeze inside C: that panics (vm.c:3727–3733). So frozen fibers
    are only private coroutines suspended in C, such as callbacks from
    `string/replace` or `peg/replace`.
  - With a side registry of frozen fibers, populated where
    `suspend_mode = 1` is set (vm.c:3705), the scan costs O(frozen
    coroutines), **not** O(all fibers). The registry adds no per-fiber
    field.
  - Rewriting pointers in other fibers' stacks happens during the
    full-world mark that already visits them. That is extra writes but no
    extra walk.
- *Per-fiber memory.*
  - Survivors must be copied into pages owned by the same fiber, because
    scoped sweeps and strict isolation need owner-pure pages. A fiber
    cannot share a destination page with other fibers.
  - The collecting fiber needs one extra page per size class while it
    copies.
  - With an aging step, a long-lived fiber that keeps allocating can hold
    one more page per size class it uses than it does under option 1.
    Across 1M fibers that have earned pages, that could be a large memory
    regression.
  - Copying non-strict survivors into *shared* old pages could pack them
    across fibers and save memory, but that is unproven and adds
    cross-fiber edge recording.
  - The identity hash costs no bytes (§2.3).
- *Pauses.* Collections stay per VM and per fiber; only the scan and the
  copying are added.
- *Verdict.* Can preserve the per-collection property. **Cannot be
  guaranteed** to preserve per-fiber memory without measurement, and it
  carries the B3 risk (pointers in compiled C that the scan cannot see).

**Option 3: fully precise copying with a C-API break.**

- Same as option 2 for memory, pauses and threads, but with no stack scan.
- Every C function that holds heap values across a call back into the VM
  must register them in a handle scope. That adds a small cost to those
  call paths and breaks every C extension.
- Million-fiber scaling would be no worse than option 2. **It is rejected
  for the API break, not for scaling.**

**D6 (major trigger on promoted bytes) with many fibers.**

- Fibers are freed only by majors: minors never sweep a fiber
  ([gc_sweep.c](../../src/core/gc_sweep.c):282–283).
- Fibers, procs and closures are allocated directly old, never in the
  nursery.
- D6 must therefore be implemented as "**bytes allocated directly old plus
  bytes promoted from the nursery**", excluding only the nursery bytes that
  minors reclaim. With that definition, a spawn and exit workload sees the
  same major schedule as today, and allocation-heavy code sees fewer majors.
- A literal "promoted bytes only" trigger would let dead procs pile up until
  memory runs out. **That would break the property.**

### 8.3 Recommendation and gates

**Recommendation.**

- Do D2, D6 (as defined in §8.2), N1, N3, N4, N5 and **N7a**.
- Do **not** make evacuation the default. That means answering D1 with
  "stop at non-moving page reclamation" for now.
- N7b may remain an off-by-default experiment, and should be revisited only
  if it passes the gates below with no memory growth. If it cannot, drop it.
- Option 3 is not recommended.

**Gate for every GC commit: the before/after million-fiber panel.**

- Use one VM, then `BENDER_LANES=4`.
- Take the median of 5 rounds, with the load guard.

| Run | Baseline at `7b2708b18` [M] | Pass condition |
|---|---|---|
| `bench/spawn-exit-scaling.ben 1000000 100000` | 0.87–6.92 µs per spawn by bucket; 0.39–0.52 µs per exit; 7 minors, 4 majors; 1.84 GB peak RSS | No bucket's µs per spawn above noise; the same counts of minors and majors (D6 check); peak RSS ≤ +2% |
| `bench/wave.ben 1000000` | 2.22 s total; 1.85 GB peak RSS | Time and peak RSS within noise |
| 1M parked spawn (`proc/spawn (fn [] (proc/recv))`, `/usr/bin/time -l`) | 1.97 s; 1.74 GB, about 1.7 KB per proc | Bytes per proc ≤ +1% |
| The same with `proc/spawn-isolated` | (to record) | Same |
| Scoped-minor pause (`proc/lanes-stats` `sm_max_ns`) | (to record) | Not higher |
| `test/suite-gc-profile-scoped`, `suite-process-heaps`, `suite-gc-strict-slot-reuse` | Pass | Pass |

`bench/proc-footprint.ben` blocked on its `ps` pipe under `env -i` in this
session. Measuring peak RSS with `/usr/bin/time -l` is the reliable form.

**Plainly.**

- N7a can meet the constraint.
- Option 2 might, but only measurement can show it, and its per-fiber copy
  pages are the main risk.
- Option 3 meets the scaling constraint but breaks the C API.
- No option makes a scoped minor cheaper than today's full-world mark. That
  remains the main pause cost at a million fibers, and only N9 addresses it.
