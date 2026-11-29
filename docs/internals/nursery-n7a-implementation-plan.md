# N7a: non-moving nursery page reclamation and major pressure

**AI-authored architecture plan and scratch experiment.** User direction: stop at N7a, retain the million-fiber property, approve D2 cells but not bulk/epoch cell reclamation. This is not an implementation or a claim that gates passed. Source evidence refers to `b850bea0a`; no repository source was edited. Experiments are agent-generated, outside the repository at `/tmp/n7a-probe-20261128`. [S] means source evidence; [M] measurement; [E] estimate or proposed design. No moving collection, C-stack discovery, new barrier dependence, or per-fiber field is proposed.

## 1. Decision summary

**GO for instrumentation and a default-off, no-deinit-type nursery; NO-GO for promising the old 16–22% binary-trees N7a estimate with the approved cells alone.** Cell allocation is independent of header-page allocation. Every dead array must still return its cell, or free its malloc fallback. N7a can remove list filing, quarantine links and individual header-slot returns, and reuse all-empty header pages as bump pages; it cannot remove the dead-array deinit loop. With cells off, backing frees dominate, so whole-page reset alone has approximately zero gain on binary-trees. With cells on, there is a smaller, unmeasured incremental opportunity over the already implemented cell optimization, not the earlier survivor-proportional ceiling.

The clarification in `copying-nursery-design.md:623–633` (a8a6ddc17) explicitly reserves bulk reclamation and inline backing as separate decisions. Its older N5/N7a table (`:573–575`) is not approval for either. The corrected skip study (`gc-generational-minor-skip-design.md:17–38`, c9710fb18) establishes why barriers cannot justify pruning. N1 remains deferred to N9; **N7a must force complete tracing through old objects**, including promoted arrays, rather than make clean-old pruning effective accidentally.

C1b step-3 clarification (AI-authored): C3 requires FULL scoped mode whenever the nursery is enabled. Narrow scoped mode (`BENDER_GC_SCOPED_FULLROOTS=0`) plus nursery is unsupported until separately designed; the diagnostic oracle reports INDETERMINATE for those collections, not clean. Supported collections assert completeness for sweep-eligible reached objects and require dispatch records for every reached callback holder.

## 2. What a private unlisted page means here

### Present representation and its limits

- Pages are 4 KiB, size classes 32–512 bytes, with occupied count `live`, bump extent, owner, mixed, isolated and cursor fields (`gc_internal.h:122–178`). `live` is **occupied**, including quarantined objects, not marked survivors. Allocation increments it (`gc_alloc.c:245–251`), whole-object return decrements it (`:283–303`); the verifier recounts lists **including quarantine** (`gc_sweep_heaps.c:286–325`). It cannot answer “all dead after mark”.
- Today's object births always prepend to one of three object lists and increment block count (`gc_barrier.c:349–405`, `gc_alloc_fast.h:135–147`). A raw reset would leave dangling predecessor links. Existing pages cannot simply acquire a nursery flag: they may contain listed or recycled objects.
- Ordinary construction and fibers below 4096 lifetime allocated bytes share pages; strict construction is deliberately different (`gc_alloc.c:123–175`). Preserve those exact routes, including strict isolation and the foreign-slot/cursor rules fixed by 9038e2fb7. Fibers, proc handles and closures stay on the listed/direct-old route for this design; do not confuse that proposed routing with today's page-age classification, which can call a closure's slab page young.

### Proposed page state machine [E]

Create a cohesive `gc_nursery.c`/private header, wired into Makefile, meson and `src/boot/boot.ben`. Nursery state belongs to page headers and per-VM slab state, never `BenderFiber`.

1. Only a fresh dedicated page for an existing private nursery cursor qualifies: effective owner is nonzero, owner-pure, not mixed, ordinary fiber already earned its page, or strict fiber already follows its private route. Host, shared/shy and ordinary spawn-construction cursors remain listed. Large allocations, weak containers, symbols, abstracts, fibers, procs, functions/closures, funcdefs, funcenvs and resource-owning types remain listed/direct-old initially. Start with tuple, struct and non-interned string; explicitly audit actual type-specific destruction before widening the allowlist.
2. Store a page state/tag, nursery-chain link and collection mark count/epoch. Chain older pages through current cursor (the proposal in `copying-nursery-design.md:848–870`); reuse existing eight cursor roots. Keep a VM retired-page chain for completed/dead fibers. **Off global object lists** does not mean off `ss->pages[]` or the exact arena/directory membership index: retain those for lookup, trim and teardown. On rollover preserve the chain; on promotion of the cursor transfer its chain anchor before detaching it. No per-owner hash entry for each small fiber.
3. Births on these pages do not write `data.next` or file an object, but still initialize type/strict bits and count block/allocation/minor bytes. No recycled slots enter a bump-only nursery page. Hence every stride below `bump` is allocated, without an allocation bitmap. After a partial-page sweep, do **not** leave holes in an unlisted nursery: promote surviving slots and return holes using the old path, or introduce an explicit allocation bitmap first. Initial recommendation: promote the entire partial page immediately; a second aging minor is optional and adds no-deinit hole-management complexity.
4. At mark start use a collection-local generation tag independent of the wrapping object epoch (or explicitly reset page mark counters before every relevant mark). On the **first** mark of each nursery object increment that page's marked-slot count once, including shallow and deferred marking paths. Count is separate from occupied `live`. After FULL roots plus deferred/env drains, count zero means all occupied slots dead, provided no disabled object or excluded slot exists. A sticky blocked/disabled flag excludes a page. A mark bitmap is unnecessary for bump-only all-dead recognition; the normal object epoch identifies survivors during partial-page scanning. Do not clear stamps before this verdict is consumed. Mark-count writes and page lookup cost are not free: measure them.
5. An eligible all-dead page may subtract its occupied objects from block count and reset `bump/live/mark` once, poison its payload, and reissue as a same-owner bump page. Keep page identity registered; preserve chain/cursor invariants. Never place its slots on a global free list as well. An allocated bitmap is required if individual early frees are later allowed. `live == 0` after actual reclamation again has today's occupied meaning.
6. Partial pages scan strides to `bump`, list each survivor exactly once on the original owner's correct heap kind, zero its consumed stamp and charge promotion once. Promotion preserves addresses/owner/strict bits, makes the page old, keeps all old tracing FULL, and sends dead slots through the safe delayed path. Store exact requested-size accounting if required (§4). Newly mixed/exported private pages must be conservatively promoted/listed before losing scoped ownership, never reclaimed by their former owner.
7. Completion currently retires lists rather than collecting every exiting fiber (`ev.c:2892–2899`). Extend that operation to detach the whole nursery chain to VM retirement, with **no mark at completion** and no dangling fiber pointer. The next global collection sees retired nursery pages. Major marking and sweeping must also enumerate every active/retired nursery page; teardown must cover them before slab destruction (`gc_alloc.c:317–340`). A major must not merely walk old lists and miss unlisted survivors.

The zero-per-fiber argument requires a measured layout assertion, not just intent. Existing page header is 48 B on LP64 (ten 32-bit fields plus one pointer). Bound header growth and recompute every class capacity; a 64 B target retains capacities 126,63,42,31,21,15,10,7. Extra bitmap/size metadata may exceed that target and must be counted in footprint gates.

## 3. Residual per-object obligations and weak safety

`gc_sweep.c:99–118` frees symbol state, array backing via `bender_array_cells_free`, and table malloc storage; later switch arms free fiber state, buffers, funcdefs, environments and abstracts. Abstract callbacks and threaded single-shot/refcount routing (`:51–95`, `:398–489`) remain on the old path, with current timing and exit list order. No nursery policy may silently advance finalizers.

| Object/page condition | Allowed N7a action |
|---|---|
| All-dead allowlisted no-deinit page, weak-safe | One page reset, no dead-object visit |
| Partial allowlisted page | Per-slot survivor classification, promotion/listing and safe dead-slot disposition |
| Array page, cells off | Visit **each dead array** and free non-null malloc backing; no bulk skip |
| Array page, approved D2 cells on | Visit **each dead array**, determine pool vs malloc fallback and return backing individually; reset header page only after all obligations are discharged |
| Resource/finalizer/weak/disabled or mixed/shared page | Listed path or explicitly deferred intact page; no immediate wholesale reuse |

D2 uses 16 KiB backing pages with independent used bitmaps/live counts (`array_cells.c:43–58`, `:188–206`). A single header page can refer to several backing pages, and a backing page can hold arrays from multiple epochs/fibers. `bender_array_cells_free` validates ownership, clears one used bit, poisons one cell and returns the backing page when its count reaches zero. Header-page death proves none of these backing-page conditions. Spills/reallocations (`:208–217`) can leave malloc backings even when cells are enabled.

**Weak safety is a separate blocker, even for no-deinit objects.** Minors do not drop weak references; weak drop visits reachable **or disabled** containers only at majors (`gc_sweep_heaps.c:49–85`). Today's normal minor victims enter intact quarantine (`gc_sweep.c:315–345`); majors weak-drop before draining (`:414–479`). The cap-drain helper (`:395–410`) also exists: its comment calls weak-drop before early reuse, while weak-drop itself returns during minor phase. This is not a proof that immediate nursery reuse is safe; preserve current behavior for listed objects and require a separate weak-safety proof for the new path. FULL marking keeps normal reachable weak containers strong, but disabled containers and stale weak slots are not discharged by that observation. Conservative first implementation: if the VM has any weak/disabled container capable of holding a nursery referent, retire dead pages intact until a major's weak drop; use explicit VM metadata established at birth/disable, not an O(world) minor scan. This forfeits immediate reuse in those VMs but preserves semantics. Do not accelerate weak judgment or assume zero weak references from a mark count. A later precise weak-reference nursery policy is a separate reviewed decision.

Bulk/epoch-scoped cells could allow true page-granular array reclamation **only** after proving exclusive region membership, survivor retention/promotion, spill ownership, weak deferral, ASan poisoning and lane teardown. It could then eliminate the per-array cell-return loop. It needs user approval and fresh measurements; inline/self-pointer backing is a different unapproved route, not the fallback answer here.

## 4. Corrected major trigger: exact accounting and schedule proof

**C2 resolved: keep legacy (AI-authored actual-schedule evidence).** See [nursery-c2-trigger-trace.md](nursery-c2-trigger-trace.md). Object-only and object+backing run three majors rather than four on the plain 1M spawn/parked/wave panels; adding fiber stacks restores the count there but shifts every major boundary and fails the measured RSS gate. Isolated parked was compared at 100k, not 1M, and every experimental mode changed its major count. WRAP pressure is also substantial and absent from all three experimental sums. None of the policy-switch code is to land. The corrected-pressure proposal below is historical design context, **not the selected trigger**. N7a keeps all existing `next_collection` birth charges, including objects whose nursery pages are reclaimed without promotion; do not subtract reclaimed bytes or charge only promotion. Remaining nursery work must establish schedule parity under this retained legacy trigger.

Define per-VM pressure since last completed major:

`P = sum(requested GC allocation bytes born directly old) + sum(original requested GC allocation bytes promoted exactly once)`.

Exclude only nursery bytes reclaimed without promotion; external backing malloc/cell capacity is not in today's requested-GC-byte pressure and must not silently enter this counter. Count host/shared/large and every excluded type directly old. Fibers, proc handles and closures must always contribute. Increment direct-old pressure in **both** slow (`gc_barrier.c:316–362`) and fast (`gc_alloc_fast.h:123–135`) allocation paths; promotion charges at the nursery-to-listed transition. Repeated marks, page aging and list migration must not charge again. Use checked/saturating addition, and a threshold expression immune to overflow.

Requested size and slab stride differ. A page count times stride is **not** exact requested-byte promotion accounting. For the first no-deinit stage, either retain original requested size in bounded per-page side metadata or restrict admission to types/sizes whose original size is recoverable exactly. Arrays have a fixed header request, so a type-homogeneous array page can use a fixed charge. Do not smuggle slot-byte accounting in as the same policy; that is another decision with a fresh schedule proof.

Keep `next_collection` as legacy allocation telemetry and add a per-VM `old_pressure` (or replace its semantics only behind the switch with separately named diagnostics). The comparison site is `vm_gc_gate_impl.h:8–10`: choose `old_pressure` under default-off `BENDER_GC_OLD_PRESSURE`, retain `gc_interval + gc_major_live_blocks * 1024`. Keep minor thresholds, allocation counters and snapshot amplification unchanged (`:57–66`). Reset P only after major sweep, beside `gc_collect.c:287–288`; initialize/clear with VM state and report P, direct, promoted and excluded alongside existing major diagnostics (`:145–188`). Explicit user-requested majors remain explicit. Preserve the current interval heuristic (`:281–283`).

**What can be proven about spawn/exit:** all-direct-old allocations give P == today's `next_collection` at every collecting safe point, so identical thresholds and live snapshots give identical major decisions by induction. The real spawn script also allocates driver arrays/tuples (`bench/spawn-exit-scaling.ben:14–35`), so N7a must **test**, not assert, exact schedule parity when any of those bytes become nursery-eligible. Deferring some driver bytes can shift an exact boundary even when all proc bytes count. To meet the user's same-schedule gate, initially retain legacy pressure for the spawn construction/driver path or constrain admission until trace equality holds; do not subtract nursery-reclaimed bytes from P after charging them. A trigger-only switch with nursery off must be byte-for-byte schedule identical. A page-path arm failing schedule equality is NO-GO pending an explicit user policy decision—not an invitation to weaken the gate.

## 5. Scratch opportunity census [M]

Generated current source amalgamation in a `git archive HEAD` scratch tree using the existing boot interpreter; compiled `-O2 -DBENDER_ARRAY_CELLS=1` and a scratch shell object. The repository's pre-existing `build/c/bender.c` was stale (a78901c02 and lacked cells/cache), so it was **not** the final measurement input. Probe at the start of each list-sweep object visit records page, current mark verdict, owner eligibility, disabled/fiber exclusions and original occupied count; flush at each collection's stamp-log end. Open-addressed fixed scratch table (262144 entries, ~10 MiB BSS), no collection decisions changed. Thus these are collection/page **incidences**, not distinct pages or counterfactual N7a measurements. Pages whose observed slots do not cover occupied count, or which are mixed/shared, are blocked: quarantine and objects on other lists cannot disappear from the denominator. Per-page liveness is recorded before sweep clears it. Probe overhead disqualifies timings and footprint as acceptance measurements.

The first, broad observed-page pass found the following upper-bound census (the conservative physical-page coverage pass is reported immediately below):

| binary-trees minor | Wholly dead | Partial | Wholly live | Excluded | Dead slots on wholly-dead pages | Array backing operations remaining |
|---:|---:|---:|---:|---:|---:|---:|
|1|0|0|64|3|0|0|
|2|0|0|1154|4|0|0|
|3|7833|2|3119|5|986958|986958|
|4|22586|2|3124|5|2845836|2845836|
|5|25544|1|3143|5|3218513|3218513|
|6|0|0|166|2|0|0|
|7|3705|2|3409|5|466830|466830|
|8|26265|1|4991|5|3309375|3309375|

Total: **85,933 wholly-dead incidences, 8 partial, 10,827,512 dead array headers**. Cells off/on gave identical census. All these dead slots still require backing work: malloc free with cells off; cell return or fallback free with cells on. There were zero other-deinit objects on these wholly-dead tree pages. This upper bound does not assert that previously quarantined occupants can be reset.

The conservative physical-page pass (requiring observed occupied coverage and pure nonzero owner) was identical with cells off/on and both outputs matched the binary-trees16 oracle byte for byte:

| Minor | Wholly dead | Partial | Wholly live | Blocked | Dead array slots / remaining backing operations |
|---:|---:|---:|---:|---:|---:|
|1|0|0|64|3|0|
|2|0|0|1154|4|0|
|3|7833|2|3119|5|986958|
|4|22586|2|3124|5|2845836|
|5|25543|1|3142|7|3218418|
|6|0|0|0|168|0|
|7|3705|2|3409|5|466830|
|8|26264|1|4990|7|3309264|

**Conservative total: 85,931 wholly-dead incidences, 8 partial, 10,827,306 dead array slots requiring backing work; zero no-backing wholly-dead tree pages.** Two broad all-dead pages fail physical-occupancy coverage. This is still an admission upper bound: pages were allocated by today's mixed-type allocator, not a dedicated N7a allowlist. The first two all-live passes and minor 6 do not create a dead-page reclamation opportunity.

For `spawn-exit-scaling 1000000 100000`, broad and conservative counts were identical:

| Minor | Dead pages | Partial | Live pages | Excluded | Dead slots / array work / other deinit |
|---:|---:|---:|---:|---:|---|
|1|1|1|19|4|2 / 0 / 1|
|2|0|0|228|5|0 / 0 / 0|
|3|0|0|795|5|0 / 0 / 0|
|4|0|0|2345|5|0 / 0 / 0|
|5|0|0|6595|5|0 / 0 / 0|
|6|0|3|18232|5|0 / 0 / 0|
|7|0|6|50113|5|0 / 0 / 0|

Seven minors and four majors. Major spawn positions: 2310,19688,103491,513281; pressure at each: 4194706,24030217,113005245,546286937 bytes. First scratch peak RSS 1,567,621,120 B; `time -l` peak footprint 1,859,700,488 B. The repeated conservative pass had the same counts/major positions, RSS 1,846,525,952 B and peak footprint 1,860,568,840 B; the RSS variation is another reason not to use this as a gate. These are probe-contaminated observations, **not** TASK_VM_INFO per-proc deltas or a 1M acceptance pass. Almost nothing is dead during spawn; the benchmark terminates with `os/exit`, not a post-exit forced GC. No improvement in FULL-root tracing should be predicted from the tiny sweep opportunity.

## 6. Small implementation commits and explicit gates

All following commits are **proposed**, not made by this documentation task. Every code commit requires a strong-tier independent correctness review. No commit changes the default. Gain shares below are incremental ceilings/estimates, not additive timing claims.

### C1a — pressure oracle only (AI-authored implementation)

The user split C1 into two independently reviewed commits. C1a adds only a
compile-time `BENDER_GC_PRESSURE_ORACLE=1` diagnostic, reported/asserted when
`BENDER_GC_PRESSURE_ORACLE=1` is also set in the environment. Default is off.
Current GC object requests are direct-old; promoted bytes are zero. Legacy
compatibility separately categorizes array backing, fiber stacks/frames,
wrap allocations and explicit gcpressure. Threaded abstract allocation requests
one contiguous header+payload object; the entire request is direct-old, not a
separate external payload. The external-only category is reserved and zero.
Only object requests plus promotions form the §4 corrected-definition projection.
Whether backing/external charges should enter the future trigger remains an
explicit user decision; C1a does not decide it.
Per-VM saturating totals and an independent legacy-width modulo counter follow
all legacy charge/reset sites, including VM reinitialization. Major-entry logs
use the pre-major interval/live threshold. The per-legacy-epoch diagnostic is
evaluated at all three legacy pressure safe points (VM, native due query, and
inbox drain), with one first-due report per legacy major epoch. Checked uint64
arithmetic reports overflow or corrected-counter saturation as indeterminate.
This is not a counterfactual schedule: live sets would change under a different
policy. C2 must provide schedule proof by tracing the actual corrected policy
behind its own flag. C1a applies no policy. There is no per-collection scratch storage to overwrite
under nested/finalizer collection, and each reset follows the legacy reset.
`bender_stamp_log_depth` tracks partial-sweep log nesting, while `depth` is the
mark recursion budget, not a safe scratch-slot index; neither is used as storage
for the oracle. Tests cover finalizer-time charges, caller-suspended collection
reentry, two independent thread VMs, and synthetic completed nested reset epochs.
They do not claim whole-collector reentry from finalizers is safe. No suspension
is installed around finalizers (`gc_sweep.c` finalizer calls); ordinary abstract
finalizers run from a detached quarantine chain, while threaded callbacks run
during registry iteration. Full nested-collector safety is separate triage, not
a policy or safety change authorized by C1a.

### C1b — deferred census, layout and mark verification

Not implemented in C1a: page census with independent mark-completeness and
first-mark verification across recursive/deferred/shallow paths; epoch-safe
identity ledger; weak-hazard seam audit. These remain mandatory before any
page reclamation policy. The original census scope follows:

**Scope/files:** new `gc_nursery.c`/private header in count-only mode, `gc_internal.h`, build lists, new C tests and Makefile target. Record physical occupancy, marked count, blocked reasons, type/deinit mix, original requested bytes; verify first-mark counting across recursive/deferred/shallow paths. Add separate TASK_VM_INFO helper in tests/scratch tooling. No allocation/list policy changes. **Switch:** `BENDER_NURSERY_COUNT=0` default. **Invariant:** enabled counters are observational; no object-header or root changes. **Gain:** 0%, instrumentation only. **GO** if exact census matches independent list recount and layout assertions hold; **NO-GO** if marking/collections change. Required gate G below plus count-on/off oracle equality; the large diagnostic table never enters production per-fiber memory.

### C2 — resolved: retain legacy pressure (no policy-switch code lands)

**AI-authored outcome:** actual default-off scratch policy schedules fail the user's gate; [trace report](nursery-c2-trigger-trace.md) records counts, positions, RSS, TASK_VM_INFO sampled physical footprint, bytes/proc and unmet evidence requirements. Keep legacy `next_collection` as the actual trigger, with existing interval/live-size heuristic and charges unchanged. Nursery births continue charging it even when nursery pages die before promotion. Do not implement the old promotion-only/corrected trigger scope below as approved work; it is retained solely as historical context. Any later pressure-policy change requires a new user decision, full scoped-minor traces and fresh 1M acceptance proof.

#### Historical C2 proposal (superseded)

**Scope/files:** `state.h`, `gc_barrier.c`, `gc_alloc_fast.h`, `gc_collect.c`, `vm_gc_gate_impl.h`, initialization/teardown and a policy test. Add per-VM accounting; nursery off means every allocation is direct-old. No promotion behavior yet. **Switch:** `BENDER_GC_OLD_PRESSURE=0`. **Invariant:** P equals legacy pressure exactly with nursery disabled, including fast/slow/host/construction/large paths and overflow handling. Test deliberately dead closures/procs with zero nursery promotion; majors must still occur. **Gain:** 0% alone; prerequisite for fewer majors later. **GO** only with safe-point trace identity and exact 1M schedule parity; **NO-GO** for promotion-only or missing direct-old routes. Gate G plus forced-major/reset/suspend tests.

### C3 — unlisted no-deinit private pages and conservative retirement

**Scope/files:** nursery module, private page header, alloc slow/fast seam, mark first-stamp seam, scoped/global/major collection, census/owner/trim/verify/teardown and completion retirement hooks. Preserve global object lists for all other objects. Implement bump-only pages, chain rollover, whole-dead reset, partial-page immediate promotion, retired-page major enumeration and VM weak-safety hold. **Switch:** `BENDER_NURSERY=pages` opt-in, otherwise existing allocator. **Invariant:** every live object is listed exactly once OR in one registered bump-only nursery extent; never both. Scoped sweep/reset touches only own pages; retirement touches no other fiber's stack. No new stack scan; FULL root marking remains unchanged and old pruning disabled on this arm. Major handles all active/retired nursery extents before trim. **Gain:** approximately zero binary-trees gain (arrays excluded); substantial potential only on tuple/struct/string-heavy workloads, not measured here. **GO** for correctness and footprint evidence, not for the old binary-trees promise. **NO-GO** if header growth changes bytes/proc, any unlisted object escapes verifiers, weak aliases survive reuse, or 1M schedule differs. Gate G plus mixed-owner export, disabled weak, chain-anchor rollover, fiber completion/death, epoch-wrap, partial-page promotion and teardown fault-injection tests.

### C4 — optional array header pages with individual backing teardown

**Scope/files:** nursery module, array birth/weak conversion seams, `array_cells.c` only for diagnostics if necessary, promotion/deferred page retirement and tests. Must support cells off and malloc fallback, inline8 unchanged. Dead array headers remain intact until current weak judgment permits reuse; do not run arbitrary finalizers early. Returning cells at minors instead of current major drain is an observable reclamation-timing policy and requires an explicit decision. Safe initial arm defers resource pages until major, performs each backing operation, then resets header page. **Switch:** `BENDER_NURSERY_ARRAYS=0`, subordinate to pages mode. **Invariant:** exactly one backing return per dead array; no bulk/epoch assumption, no list-order change to abstracts. **Gain:** unmeasured savings in list/quarantine/header return work; **~0 from wholesale reset alone with malloc backings**, smaller-than-prior-ceiling benefit with cells. Prior sweep-drain no-deinit/list estimates are not current incremental measurements after cd0b201c7. **GO** only if paired measurements justify complexity and all G gates pass; **NO-GO** if marketed as survivor-proportional or if the retained cell loop dominates. Gate G plus growth/spill/trim, empty arrays, OOM, weak conversion, marshal, extension-style ensure-only access, multi-VM/fork and fallback tests. Default-on is not part of C4.

### C5 — separately authorized bulk backing region experiment (not approved)

**Scope/files:** separate backing-region module, array allocation/spill and nursery survivor/retirement integration, build lists and lifecycle tests. No implementation until user approves an exact ownership design. **Switch:** `BENDER_NURSERY_BULK_CELLS=0`. **Invariant:** only fully dead exclusive backing regions can reset; survivors retain their backing and no cell belonging to another header-page lifetime is invalidated. **Gain:** could remove 10.8M backing-return operations in the observed minor-page upper bound and approach survivor-proportional reclamation; actual benefit unmeasured, no percentage promised. **NO-GO now**; conditional GO only after separate design/review, G gates, and proof across surviving/spilled/cross-epoch arrays. Inline/self-pointer N5 would be a different proposal, not part of this commit.

### Gate G — mandatory on every C1–C5 commit

1. **Parity/default-off:** rebuild both switch settings and both arena modes. Byte-identical program outputs, collection safe-point/count transcripts where promised, block counts/free sets and owner/strict state. Page-path free-list topology can legitimately differ, so compare semantic sets and deinit counts, not raw pointer/order transcripts that encode the new representation. Existing cache parity and alloc-fast parity remain passing; run full `make test`, boot image oracle, callgraph golden and layout checks.
2. **Verifier matrix:** arena 0/1 × HEAP_VERIFY 0/1 × GC_VERIFY 0/1, with separate GC_VERIFY_OLD_HOLDERS 1 runs in both arenas; also FULL/default and global scoped-mode stress. Preserve complete diagnostics. `gc-verifier-failure-triage.md:9–23` documents garbage-old-holder false positives, A3 build-layout mismatch, stale-stamp global-mode stale harness and profile-scoped timing under O(world) verification. Reproduce each baseline at the same HEAD; do not waive new failures or disable assertions silently. Use ABI-consistent amalgamation/native defines for A3. Run profile-scoped timing without verifier overhead and correctness variants with it. Add unlisted-page enumeration to heap/live and young-edge verifiers; list-only success is vacuous.
3. **Memory/safety:** `make asan-arena` in both arena modes, including poison-aware nursery and backing lifetimes. All `suite-gc-*`, strict slot reuse, process-heaps, proc/proc-isolated/export, fiber, lane, ev2/weak, marsh, array/table suites; stale-stamp, shallow-mark-order and A3 C harnesses. No new per-fiber bytes; assert `sizeof(BenderFiber)` unchanged and no per-proc side entry for page-shy fibers.
4. **Hard count-only 1M gate:** on the same baseline/candidate build configuration, run `spawn-exit-scaling 1000000 100000`, `wave 1000000`, 1M parked ordinary procs, and 1M isolated procs, one VM then `BENDER_LANES=4`. Capture actual minor/global/scoped/proc/major counts and major trigger positions/pressure (not inferred from a final log that can omit the last count). Baseline re-measure at this HEAD; older 7-minor/4-major figures are reference, not substitute. **Same minor/major counts and spawn/exit schedule required**; peak RSS ≤ baseline +2%; per-proc physical bytes ≤ baseline +1%; no extra per-fiber/page-shy allocation. Use a small C/macOS helper `task_info(mach_task_self(), TASK_VM_INFO, ...)` to sample `phys_footprint` immediately before and after parking N, subtract baseline, divide by N, and repeat multiple N for marginal slope. `time -l` peak memory footprint is not that measurement. Helper must run in the target process or obtain an authorized task port; `ps` RSS is not a replacement. Count/footprint-only runs exclude phase timers, page-census hash tables, verifiers and native telemetry. Strict baseline may be large: do not substitute ordinary procs or extrapolate if host memory blocks it; report NO-GO/incomplete. Current scratch census did not complete this gate.
5. **Performance separate from hard count gate:** five clean rotating timing rounds for the million-fiber panel, load guard; no spawn/exit bucket or max scoped pause above noise. Binary-trees16 plus representative non-array workloads, cells off/on, native/plain and both arena modes: rotating paired samples, output SHA/oracles, phase accounting, bootstrap CI. Reject an apparent win due only to deferred destructor debt or missed end-of-process cleanup. Attribute any improvement to C2/C3/C4 rather than counting the already landed page cache or D2 cell gain twice.

## 7. User decisions (all explicit)

1. **Already selected:** N7a only, non-moving, zero added bytes per fiber, retained shared pages, hard 1M gate. No N7b, conservative C-stack scanning, handles, stable hash or frozen-stack registry needed.
2. **Already approved D2:** separate small-array cells and C ownership contract; existing opt-in 51cda41a8. This does not authorize bulk cells or inline layout.
3. **Confirm conservative scope:** land C1–C3 first for no-deinit pages despite negligible binary-trees opportunity, or stop after accounting/oracle work until a backing decision supplies enough benefit.
4. **Partial-page policy:** prefer immediate in-place promotion for the first version, versus an extra aging step requiring explicit hole/bitmap accounting. Do not import the old “age once then promote” phrase without specifying slot validity.
5. **Array reclamation timing:** C4 can defer intact array pages to major and preserve deinit timing. Advancing individual cell/malloc frees to minors, or altering weak handling, needs explicit approval and review. Abstract finalizer timing/order remains unchanged either way.
6. **Bulk/epoch backing versus inline N5:** neither approved. Choose a separately reviewed backing-region design only if measurements justify it; otherwise accept per-dead-array work and a much smaller N7a ceiling.
7. **Schedule precision:** the hard requirement is exact spawn/exit schedule parity. If actual driver nursery admission shifts it despite correct proc accounting, keep admission/legacy pressure conservative or return for a policy decision; never quietly relax the 1M gate.
8. **Default-on:** not authorized by passing an experiment. Requires a fresh user decision after all count, footprint, safety and performance gates.

## 8. Bottom line

The measurement strongly supports page segregation, not unconditional page reuse. Occupancy, weak debt and independent backing ownership are the missing distinctions. Non-moving pages can preserve object identity and the page-shy million-fiber economics; corrected major pressure must include every direct-old byte so dead procs remain bounded. The approved cell pool does not turn arrays into no-deinit objects. Implement the oracle and exact trigger first, then require an explicit gain-backed GO before the representation changes.
