# C1b independent mark oracle: correctness and regression testing design

AI-authored design for user-directed nursery prerequisites, inspected at HEAD `4cce8193664e681aa73c86d70d939703cd22290b`. Proposed repository path: `docs/internals/nursery-c1b-mark-oracle-design.md`. This document is not an implementation, completed mutation experiment, or acceptance report. C3 remains blocked on completing and independently reviewing C1b.

## 1. Existing verification is not the required oracle

`src/core/gc_verify.c:98-137` enumerates global and per-fiber object lists and selects holders using production reachability, disabled flags, or the optional old-holder check. It does not independently enumerate roots. `:54-95` checks only young slab referents; old and large objects pass without a mark assertion. `:188-191` explicitly leaves raw function/environment edges unchecked, and the file does not enumerate abstract callback edges. Consequently it is useful direct-edge verification, not a complete independent reachability oracle. `gc_sweep_heaps.c` list accounting likewise cannot certify future unlisted objects without extension.

A ledger observed only from `bender_gc_stamp` cannot detect a removed production edge: the object disappears from both production marking and the observed ledger. Keep the first-stamp ledger separate from the independent reachability graph.

## 2. Debug-only ownership and memory contract

Add a cohesive `gc_nursery.c` and private interface, wired into Makefile, meson and boot amalgamation lists. Compile-time `BENDER_NURSERY_COUNT=0` is the default; a second runtime opt-in enables diagnostics. Compile-off must introduce no fields, instructions or text-layout changes. No per-fiber fields or page-shy per-owner entries.

Use collection-local raw-allocated storage owned by the current VM/collection, never a process-global singleton shared across lane VMs. `gc_active` prevents nested collection requests, but allocation and callback activity can still occur. Begin before mark, verify after the final deferred/environment drain and before weak drop or sweep, then discard after reporting. Never hold raw object pointers beyond the collection. Explicitly reject incomplete diagnostics on OOM or a configured memory cap: abort with a diagnostic or mark the run indeterminate, never report PASS or silently drop records.

With H distinct object identities, E callback-emitted edge records and P slab pages, expected storage is O(H + E + P), not O(fibers). Use a visited hash set/work queue, a stamp-identity set, callback-context index, edge vector and page census. A concrete implementation must report sizeof each entry, capacities, current/peak allocated bytes and an explicit byte cap (for example 256 MiB by default, configurable only in diagnostic builds). Geometric growth and hash load bounds must be checked for overflow; a cap is a hard bound, not a claim that all 1M panels fit. Never use these allocations in footprint acceptance panels.

In the agent-implemented step-3 diagnostic, runtime-on disables old-clean-array pruning: supported collections perform FULL tracing before the completeness assertion. The assertion covers only sweep-eligible objects, using the sweep's page eligibility predicate and its disabled/fiber exclusions; traversal still follows every full edge. Every independently reached callback-bearing holder requires a dispatch. Configured NARROW mode reports INDETERMINATE for every collection, never clean or failure, without forcing a different production root policy or pruning behavior. C3 requires FULL scoped mode whenever the nursery is enabled; narrow mode plus nursery is unsupported pending a separate design. Shallow-only holders are counted. Compile-off retains the production pruning path. Reported peak bytes are logical requested allocation sizes (including capacity), not an allocator/RSS bound.

Use a monotonic collection identity or freshly cleared tables, independent of the four-bit production epoch. Identity within a collection is address plus allocation-generation token where callbacks can free/reuse storage; otherwise prove that no recorded identity can be recycled before verification. Hook allocation/whole-object return in diagnostic mode if necessary. Do not infer identity from address across collections.

## 3. Record opaque edges once, replay without callbacks

During the production mark, bracket each abstract `gcmark` invocation (`gc_mark.c:248,258`) and fiber `ev_callback(BENDER_ASYNC_EVENT_MARK)` dispatch (`gc_mark.c`, fiber marker). Also cover event-loop root MARK dispatches from `bender_ev_mark` and every equivalent callback site found by the seam audit.

Maintain a stack of callback contexts identified by holder identity and dispatch kind. At every callback-emitted public `bender_mark` entry, record the supplied value for the current context BEFORE depth-budget deferral, reachability early return, or production dispatch. Production marking continues normally. Nested callback contexts must not steal the outer context's direct edge; recording extra transitive edges is conservative but should not be mistaken for direct edges. Instrument raw public entry points such as shallow fiber marking and funcdef-root marking as typed raw edges too: a bender_mark-only hook is incomplete if callbacks call these APIs.

The independent walker, when reaching an opaque holder, replays its recorded outgoing edges and NEVER invokes the callback again. This avoids repeating allocations, registry claims, counters or arbitrary callback side effects. Event-loop root callbacks replay their edges as synthetic-root contexts. Threaded abstract registry dispatch must record a context even when its edge vector is empty; distinguish no callback, callback ran with no edges, and missing recording. Do not mutate threaded registry visit cycles in the oracle.

Limitations: extension completeness rests on the extension's gcmark contract. The oracle cannot discover an edge the callback never exposes. Nor can emitted-edge replay alone detect an omitted production callback: independently enumerate reachable callback-bearing holders and require an appropriate dispatch record (respecting threaded visit semantics), so deleting a dispatch is detected rather than treated as an empty edge set. Callback mutation of its own graph can make final-state traversal differ from the production-time graph; capture emitted values at dispatch and document the observation point. Unsupported destructive mutation must be diagnosed, not hidden by replay.

## 4. Independent root inventory

Implement root enumeration separately from calls to production mark routines; do not call `bender_mark_roots` as the oracle. Audit the following inventory against HEAD and encode tests for every family:

- Global major/minor roots from `gc_roots.c:88-143`: top_dyns, profile_table, proc_registry, root_fiber, explicit C roots up to the saved pre-mark root count, shadow roots, compiler_stack, global xfb entries.
- Event-loop roots (`bender_ev_mark`) are the concrete spawn queue and timeouts at this HEAD, not synthetic callback contexts. Independently enumerate them, the parked proc list and per-lane code cache raw funcdef roots (`gc_roots.c:114-128`). Fiber event MARK callbacks are dispatched by the fiber marker. The threaded-abstract registry is a weak index, NOT a strong root set (`gc_sweep.c:435-457`); for graph-reachable threaded abstracts assert the current visit-cycle registry stamp and require recorded gcmark dispatches, without enqueueing unvisited keys.
- Compiler roots (`gc_mark.c:482-519`): env, lints, result funcdef, numeric hints/children, retained hints/parent/child defs, every live scope's constants, symbols/secondary symbols/constants and defs.
- Scoped fiber/process collections: independently reproduce the actual selected-root contract in `gc_collect_scoped.c`, including target fiber/process, owner bucket remembered edges, selective C roots, shared process roots, and shallow foreign queued fibers. A shallow root must not accidentally become a full foreign stack scan. Inventory each collection entry separately before coding; global roots cannot simply replace scoped roots without changing the expected mark set.
- Deferred production roots are temporary traversal work, not additional logical roots. Save original root boundaries and require deferred/env drains complete before verification; independently walk their original reachable graph.

For each root family, test omission of its production marking seam and require oracle failure. A root inventory missing a family is not complete just because table-edge mutations fail.

## 5. Independent graph traversal and raw edges

Use an iterative queue and separate visited identities; never use or set production epoch bits as the oracle's visited set. Assert every oracle-reachable sweep-eligible object has its production mark before reading children. Respect full versus intentionally shallow traversal and weak edge semantics. If a diagnostic mode permits old-clean pruning, specify exemptions explicitly; the C3 pages arm requires FULL tracing and no accidental old pruning.

Implement field enumeration independently for arrays, tables (strong versus weak keys/values and proto), structs (capacity/buckets and proto, not merely length), tuples, fibers (frames, stack bounds, dynamic/env/child and pending values), functions, funcdefs, funcenvs, and opaque callback replay. Strings/buffers have no GC children. Threaded abstracts require identity/registry treatment distinct from ordinary listed headers.

Raw function/environment coverage is mandatory:

- Function -> def; function -> every env indexed by def->environments_length (`gc_mark.c:455-469`).
- Funcenv with offset > 0 -> owning fiber; detached environment -> values (`:352-365`). Production may detach an environment; the oracle must observe a defined post-drain state without detaching again.
- Funcdef -> constants, nested defs, source, name and symbolmap symbols (`:429-445`).
- Fiber frames -> function and environment references according to the concrete frame layout, in addition to ordinary value-stack slots.

Do not invoke production marker helpers from this traversal; doing so would repair missing marks and invalidate the test.

## 6. First-mark ledger and physical census

Separately record each first stamp at the stamp seam, keyed by collection identity and object identity. Verify one first-mark contribution per object across recursive, deferred, raw and shallow paths. Compare oracle-reachable identities with the ledger and production stamps. A repeated stamp may be legal for leaf markers; count first stamps once rather than asserting every stamp call is unique.

### Step 4a implementation (AI-authored)

The existing debug-only `BENDER_NURSERY_COUNT` flag gates the ledger. The stamp seam records only transitions into the current production epoch, so repeated leaf stamps are not duplicate contributions. A separate per-VM `uint64_t` collection serial increases on each enabled session; exhaustion aborts rather than wrapping. Each hash entry stores that serial and the header address, and all entries are freed at session end. Destructive object return is rejected during the session. Thus compact production epoch rollover, allocator address reuse between sessions, and allocator reuse of the ledger storage cannot alias collection identities. Threaded abstracts are excluded: their independent visit-cycle registry check remains authoritative.

After the walk, eligible reachable headers must have one current-serial ledger contribution and a production stamp. Any recorded reachable header is checked too, even if exempt from sweep eligibility; any ledger header absent from the oracle set fails. Shallow-to-full queue upgrades share the same header identity. No page census is implemented in 4a.

Focused agent tests use `test-gc-nursery-ledger`: the existing walk fixture now retains addresses across twenty additional collections; mutation switches drop the first contribution, duplicate the second, or substitute a serial sixteen collections old once collection 17 is reached. Each must report `nursery oracle: ledger` in both arenas. ASan and HEAP_VERIFY/GC_VERIFY runs are diagnostic-only, not performance evidence.

Before sweep destroys flags, census each registered physical slab page using independently enumerated occupied objects, including quarantine, all global/fiber lists and (later C3) registered unlisted extents. `live` means occupied slots, not survivors. Partition by mark-liveness into wholly dead, partial, wholly live or blocked. Coverage mismatches, mixed/shared ownership, disabled objects, deinit types, non-target owner, quarantine debt and weak hazards are blocked with explicit reasons. Capture occupancy before reclamation changes it. Compare page first-mark totals with independently scanned live stamps. Record no-deinit eligibility narrowly: tuple, struct, non-interned string only; functions remain excluded despite no deinit arm.

Weak audit at this HEAD: array birth `array.c:84`; weak table births `table.c:98,103,108`; disabled writes `buffer.c:57,766`. Search every weak-type assignment/conversion, marshal reconstruction and internal/native API seam during implementation. Conservative future VM hazard is sticky from every weak birth; disabled containers cannot be assumed absent just because no general disable function exists. Majors weak-drop reachable OR disabled containers (`gc_sweep_heaps.c:49-104`); minors do not. This census authorizes no reuse.

## 7. Mutation evidence and regression testing

Each mutation must fail with the intended verifier diagnostic, while the unmutated fixture passes both arenas:

1. Remove ordinary table value marking: independent walker detects reachable unmarked child.
2. Omit a root-family production seam: independent root inventory detects it.
3. Suppress one page first-mark increment; duplicate another: ledger/census mismatch.
4. Suppress shallow/raw funcdef or deferred marking: raw-edge/queue fixture fails.
5. Omit a production callback dispatch: independently reachable callback-bearing holders must require a dispatch record. Verify replay reproduces the recorded edge set exactly without invoking callbacks again, and callback invocation counters remain unchanged with diagnostics on/off. Recording and production dispatch belong to the same public mark entry (including typed raw APIs); deleting only the recorder mutates the oracle, not the production graph. A fixture-owned expected edge set can test recorder integrity, but replay alone cannot independently discover an edge omitted by its recorder or an edge an opaque callback never exposes. Completeness for opaque extensions rests on their gcmark contract; no type-specific introspection or second callback invocation is implied.
6. Reuse stale ledger identity across 15+ collections or recycle an address: identity/epoch fixture fails.
7. Misapply sweep-owner filtering or ignore a disabled weak hazard: blocked classification fixture fails.

Fixtures must include ordinary/threaded abstracts, opaque raw edges, fiber event MARK, deep closure env chains, partial pages, quarantined slots, mixed/exported owners and teardown. Deliberately make eligible referents reachable only through the mutated edge.

Acceptance: compile-off baseline/candidate __text identity; full output parity count-on/off; census partition and occupancy invariants; HEAP_VERIFY/GC_VERIFY matrix in both arenas, OLD_HOLDERS variants with baseline triage; asan-arena; callback correspondence; callgraph golden with real repository GIT_DIR; git diff --check. No timing or footprint result from diagnostic builds. C1a pressure equality must remain intact; do not import the obsolete partial patch's duplicate charge accounting.

## 8. Proposed commit steps

1. Strong independent review of this root/edge, callback, identity and memory contract before runtime changes.
2. Add default-off storage/interface and callback record/replay seams, with no census policy; prove compile-off text identity and callback count parity.
3. Add independent root/graph traversal and raw-edge coverage; demonstrate omitted table-value and root/callback dispatch mutations.
4. Add independent first-mark ledger and physical census/blocked reasons; demonstrate counter, owner and epoch mutations.
5. Run the full stated correctness matrix, retain raw logs and hashes, and obtain independent strong review. Commit C1b alone only after these pass.
6. Only then begin C3 as a separate default-off change. C1b evidence is not C3 reclamation, footprint, schedule or 1M-panel acceptance evidence.
