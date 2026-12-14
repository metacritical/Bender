# Design: GC-managed C-layout records (`defrecord`) for Bender

AI-authored design (2026-12-12), approved by the user with these decisions: the `defrecord` form as proposed; type identity per module (module + name + fields); the binarytrees/merkletrees ports are decided after the feature ships (keep array rows; show both for one panel); step 3 (abstract discriminator) merges first and alone, only if no panel row is more than 3% slower.

All file:line references are to master 31703a613.

## 0. Recommendation in one paragraph

Add one core macro, `defrecord`. Records are GC-heap objects: a 16 B `BenderGCObject` header (LP64) followed by a C-layout payload, with no other per-object metadata. A new GC memory type, `BENDER_MEMORY_RECORD`, holds a 16-bit process-wide record-type id in the upper 16 bits of `gc.flags`.

At the value level, records must ride the existing `BENDER_ABSTRACT` tag, because all 16 nanbox type tags are taken. That has one unavoidable cost: `bender_abstract_type()` and the GC's abstract-header lookups must become record-aware, through a cheap header discriminator that is pinned by static asserts. In exchange, records get get/put/print/marshal/`type` through the existing abstract vtable at no cost.

Expected sizes:

| Node | Record | Today |
|---|---|---|
| Binary-tree node (2 refs) | 32 B (smallest slab class) | 48 B (compact inline array) |
| Merkle node (4 refs) | 48 B | 64 B |

Numeric fields are unboxed, with conversions shared bit-for-bit with typed vectors. VM access uses tvec-style fast paths inside the existing GET/IN/PUT/CALL_K opcodes, so no new opcodes are needed. Native access works in two tiers: shared-header probes in frame executors, then direct `pread`/`pwrite`-style numeric field access in Tier-A.

## 1. Findings that constrain the design

1. **No free value tag.** `BenderType` has exactly 16 members (`src/include/bender.h:544-561`). The nanbox tag uses 4 bits: `bender_type` extracts `(u64 >> 47) & 0xF` (`bender.h:824-827`), and `lowtag = type | 0x1FFF0` (`bender.h:822`). A 17th core type would need a nanbox re-encode, which is out of scope. So a record **must** be `BENDER_ABSTRACT` at the value level.
2. **A plain abstract is too fat.** `BenderAbstractHead` (`bender.h:1287-1313`) has gc, type, size, home_vm, home_vm_generation, teardown_started, exported, home_gc_authorized and `data` at offset 64 on LP64. A 2-ref node built as an ordinary abstract is 80 B (96 class), worse than the 48 B inline array (`docs/internals/inline-small-arrays.md:18-22,46-50`).
3. **A 24 B header buys nothing.** A record with a separate type pointer (gc 16 + type 8) puts 2 refs at 40 B, which lands in the 48 class. That ties the inline array: the slab classes are `{32,48,64,96,...}` (`src/core/gc_internal.h:202-203`). **So the per-type id has to live in the GC header.** `bender.h:1001-1002` reserves the upper 16 bits of `flags` for per-type use. They are already used per type by arrays (`array_cells.h:28`, `util.h:326`), tuples (`bender.h:2417`), tables (`table.c:33`) and fibers (`fiber.h:61-63`). GC code preserves them: the whole-word writes are only at birth (`gc_barrier.c:329`, `gc_alloc_fast.h:137`), and everything else masks the epoch only (`gc_internal.h:441`, `gc_sweep.c:310`).
4. **This is a memory-safety issue, not only a correctness one.** `bender_abstract_type(u)` is `bender_abstract_head(u)->type`, a read at `u-48` (`bender.h:2516-2519`), with 175 uses. Native code also uses it, for example the generated tvec receiver check (`tools/loop-executor-tvec.ben:25`). On a 32 B record that read lands in the previous slab slot, or before the block for malloc-large objects. A user-controlled `:u64` field could forge `&bender_tvec_type` there and cause type confusion. The record-aware discriminator is therefore mandatory.
5. **Header-locating sites read `bender_abstract_head(p)` on arbitrary abstract values.** These must use a new `bender_abstract_gcobject(p)`:
   - `gc_barrier.c:108`, `gc_minor_reclaim.c:126`, `gc_collect_scoped.c:517`
   - `gc_nursery_walk.c:50,275,347`, `gc_owner.c:187`
   - `gc_sweep.c:256` (liveref), `gc_verify.c:86`
   - `gc_mark.c:196-257`, `marsh.c:505`, `proc.c:611-612`
   - Also audit the rest of the 48 hits: `capi.c`, `ev.c`, `debug.c`, `abstract.c`, `gc_teardown.c`.
6. **Precedents to copy:**
   - VM tvec hooks inside GET/IN/PUT (`src/core/vm.c:3107-3173`, `vm_tvec.h:7-27`).
   - Native probes built from the *same header source* as the VM (`tools/loop-executor-tvec.ben:12-27,76-98`, `tvec_native.h:4-9`).
   - Shared store/load conversions (`tvec_store.h:1-48`, `tvec_load.h`).
   - The `CALL_K`/`CALL_I` superop container fast path, which currently excludes abstracts (`vm_superops.h:60-103`).
   - Closed-shape table flattening keyed on keyword constants (`tools/infer.ben:196-237`).
7. **Memory-type ordering is load-bearing.** Several places treat `type >= BENDER_MEMORY_TABLE_WEAKK` as "weak" or use it to pick the heap list: `gc_alloc_fast.h:146-152`, `gc_barrier.c:371-377`, `gc_nursery.h:15`, `gc_sweep.c:102`, `gc_nursery_census.c:45`. `BENDER_MEMORY_RECORD` must therefore be **inserted before `TABLE_WEAKK`** (after `THREADED_ABSTRACT`, `gc.h:75`), not appended. Before doing so, grep for hard-coded numeric memtypes.
8. **Minors trace the full root set today.** The `bender_gc_minor_skip` pruning is compiled off (`gc_census.c:197-225`, and it only considers arrays at :244). The barrier still matters for page dirtiness and for the cross-fiber/owner-0 remembered sets (`gc_barrier.c:147-290`). Its container switch only knows arrays and tables (`gc_barrier.c:161-174`). Records need a case there, or cross-fiber edges are lost.
9. **`ffi/defstruct` today.** The layout walk is at `src/boot/boot.ben:5501-5512`, allocation is `calloc` (:5524-5533), and the `:kernel {:pread [kt off]}` metadata is at :5542-5555. Tier-A lowers it to `*(T*)((char*)p+off)` with a NaN-safe load and an int32 range check (`tools/callgraph-tier-a.ben:28-110`), and requires a `:pointer` base slot (:60-61). The intrinsics are extracted at `tools/callgraph-hints.ben:10-41`.

## 2. Name and syntax (one form)

Recommendation: a **new core macro `defrecord`**. Do not extend `ffi/defstruct`. That form returns raw, unsafe, manually freed pointers in the `ffi/` namespace (`native-memory.md:7-11`); records are safe GC values, a different safety class. The two forms share the layout engine (§11).

```
(defrecord Node [l r])                       # untyped fields = :value
(defrecord MNode [hash value left right])    # mirrors Julia `mutable struct Node`
(defrecord Vec3 [x :f64 y :f64 z :f64])      # unboxed numerics
(defrecord Particle [pos :value mass :f32 id :u32])
```

The field list is a bracket tuple: a symbol, optionally followed by a kind keyword. This is unambiguous because field names are symbols and kinds are keywords.

It defines exactly two bindings:
- `Node`: the record type. It is callable as the constructor `(Node l r)`, Julia-style: positional, all fields required, arity-checked.
- `Node?`: the predicate.

Access needs no generated accessors: `(n :l)`, `(get n :l)`, `(:l n)`, `(put n :l v)`, `(set (n :l) v)`, and `{:l l :r r}` destructuring. Core additions are `record?`, `record/type`, and `record/fields` (for reflection).

## 3. Field kinds

- `:value`: any Bender value, traced by the GC, `sizeof(Bender)` and aligned to `alignof(Bender)`.
- Numeric kinds use the existing tvec vocabulary, so no new concepts: `:u8 :s8 :u16 :s16 :u32 :s32 :u64 :s64 :f32 :f64` (`docs/typed-vectors.md:24-25`). Load and store rules are exactly tvec's: integer range and fraction rejection, f32 overflow rounding, safe NaN on load, ±2^53 for 64-bit integer reads (`typed-vectors.md:31-38`, `tvec_store.h:16-47`).
- Nested inline records and fixed arrays: **not in v1.** Use a `:value` field holding another record, or a tvec. Inline nesting is possible later because the layout engine is C-layout.

## 4. Representation

- **Object:** `[BenderGCObject gc][payload]`. The header is 16 B on LP64/LLP64 and 8 B on ILP32. The Bender value is `wrap_abstract(obj + sizeof(BenderGCObject))`, i.e. the pointer is the payload start, as with abstracts and ffi structs, so `pread` offsets are payload-relative.
- **Flags:** low 8 bits = `BENDER_MEMORY_RECORD`; bits 16..31 = record-type id. Read it as `((uint32_t)flags >> 16)`. That allows up to 65,535 types per process.
- **Discriminator:** `bender_abstract_is_record(p)` reads the int32 at `p - sizeof(BenderGCObject)` (via memcpy, for strict-aliasing safety) and compares its low byte with `BENDER_MEMORY_RECORD`.
  - For a record, that word is `gc.flags`.
  - For a normal abstract, it must be a dedicated field, `int32_t record_guard`, that is always 0. To place it there, reorder `BenderAbstractHead`'s tail:
    - **LP64/LLP64:** `..., home_vm_generation, record_guard, teardown_started, exported, home_gc_authorized, data`. The guard sits at 48 = data−16, and the size stays 64 because it uses the existing pad.
    - **ILP32:** `..., teardown_started, exported, record_guard, home_gc_authorized, data`. That gives data−8 on both i386 and ARM/MSVC32.
  - Use an `#if UINTPTR_MAX` branch plus `_Static_assert(offsetof(BenderAbstractHead,data) - offsetof(BenderAbstractHead,record_guard) == sizeof(BenderGCObject))`.
  - Write the guard unconditionally in `bender_abstract_begin` and `bender_abstract_begin_threaded` (`abstract.c:61-68,132-149`). Do not use `teardown_started`: its initialisation is env-gated (`abstract.c:41-58,64`).
- **Record-aware public macros** (`bender.h:2516-2519`):
  - `bender_abstract_type(u)` → `is_record(u) ? bender_record_types[id]->atype : head(u)->type`.
  - `bender_abstract_size(u)` → the layout size for records.
  - Add `bender_abstract_gcobject(u)`.
  - `bender_abstract_head` stays as is, documented "non-record only".
  - This is an ABI change to a public struct: bump `BENDER_CURRENT_CONFIG_BITS` or the version (`bender.h:389-392`) so stale native modules are refused.
- **Descriptor** (`BenderRecordType`, process-global, immortal): id, name, nfields, field-name keywords (interned strings, compared by pointer), kinds, offsets, payload size, alignment, cached slab class, an embedded `BenderAbstractType atype` (`bender.h:1786-1802`) for the instance vtable, and a **pointer map**:
  - when the payload is ≤ 512 B (≤ 64 words), a `uint64_t refmap` word bitmap, marked with a ctz loop (portable helper; `_BitScanForward64` on MSVC);
  - otherwise a `uint16_t ref_offsets[]` list.
- **Alignment:** maximum field alignment is 8. The payload starts at +16 (LP64) or +8 (ILP32). Slab slot strides are multiples of 16. Add static asserts on `sizeof(BenderSlabPage) % 8` and on the payload offset, modelled on the inline8 asserts (`gc_internal.h:183-196`).
- **Sizes on LP64:**

| Record | Object size | Slab class |
|---|---|---|
| `Node [l r]` | 32 B | 32 |
| `MNode` (4 `:value`) | 48 B | 48 |
| `Vec3` (3× f64) | 40 B | 48 (8 B slack) |
| ≤ 2 `:value` or ≤ 16 B payload | — | 32 |

  Anything over 512 B takes the existing malloc-large path (`gc_barrier.c:307-316`).
- **`BENDER_NO_NANBOX` builds:** `Bender` is 16 B, so `:value` offsets differ by configuration. The layout is always computed by the running runtime, and native code checks it (§10).

## 5. Registry and type identity

- One registry per process (lanes are VMs on threads), guarded by a mutex using the same pthread/SRWLOCK pattern as `abstract.c:88-96`.
- Lookups are lock-free from a chunked id→descriptor table: 256 chunks × 256 entries; a chunk is allocated under the lock before its ids are published. An id only reaches another thread through marshal, which re-interns under the lock, so happens-before comes from the lock.
- **Interning is structural:** the key is (module-qualified name, field names, kinds). Re-evaluating an identical `defrecord` (REPL reload, AOT image load, another lane) yields the same id. Changing the fields yields a new id, and old instances keep the old type. Including the module in the key avoids silent merging of two unrelated `Point`s. *User decision:* nominal-by-module (recommended) versus nominal-by-name.
- The type object `Node` is a per-VM abstract `core/record-type`, canonical per VM. Its abstract `call` hook constructs instances.

## 6. Allocation fast path

`bender_record_new(desc, argc, argv)`:
1. Check arity.
2. **Validate and convert every argument first**, so no partially initialised object ever exists (a numeric conversion error raises before allocating).
3. `bender_gcalloc_inline_charge(BENDER_MEMORY_RECORD, 16 + payload, charge)`. This is the same inline bump path the inline arrays use (`gc_alloc_fast.h:84-157,187-195`, `array.c:82-120`). Use the descriptor's cached class to skip the class search; this is a small addition: a `_class`-taking variant of `bender_gcalloc_fast_charge`.
4. `flags |= id << 16`, then store the fields.

No collection can run inside `gcalloc` (`gc_barrier.c:364`), and the arguments are rooted on the fiber stack. Birth stores need no barrier, mirroring `bender_array_n` (`array.c:166-173`).

Charge the real object size. Records have no external storage, so the array charge-credit trick (`array.c:87-115`) is not needed. Collection pacing per block (`gc-promotion-policy.md:54`, which charges 96 B per live block) means peak RSS will not drop in proportion to node size; this needs measuring.

## 7. GC integration

- **Mark** (`gc_mark.c:168-170,186`): at the top of `bender_mark_abstract`, if `is_record`, call `bender_mark_record`. That function checks reachable, marks, then calls `bender_mark` on each ref word from the refmap. The existing depth budget and `bender_gcroot` fallback (`gc_mark.c:137-175`) bound recursion on long chains. Put it in a new module, `gc_record.c`, because `gc_mark.c` is already 693 lines.
- **Sweep:** in `bender_deinit_block` (`gc_sweep.c:100-228`), RECORD needs no work: no finalizer and no external storage. Liveref (`gc_sweep.c:255-256`) uses the helper. Records never reach the abstract teardown at `gc_teardown.c:199`, because they have their own memtype.
- **Write barrier:** every `:value` store into an existing record calls `bender_gc_barrier(header, v)` *after* the store (`gc.h:106-112`). Numeric stores never call it.
  - In `gc_barrier.c`, line 108 (the isolated-bit export rule) switches to `bender_abstract_gcobject`.
  - Add `case BENDER_MEMORY_RECORD: cobj = bender_wrap_abstract(payload)` to the container switch at :161-174, so owner-0 and cross-fiber xfb recording (:215-290) cover records. xfb entries are Bender values and re-mark through `bender_mark`.
  - Strict-heap (P3.3) panics then apply to records unchanged.
- **Minor skip:** records are not prunable in v1. That is sound today, because pruning is off (`gc_census.c:205-225`). If dirty-page pruning (design doc §2.2 "S") lands, extend it to records together with arrays.
- **Verifiers and walkers:** the young-edge verifier (`gc_verify.c:80-150`) and the nursery walker (`gc_nursery_walk.c:44-52,275-350`) must enumerate record edges. Otherwise `BENDER_GC_VERIFY` and the nursery oracle miss them.
- **Weak tables keyed by records** work through `gc_minor_reclaim.c:126` and `gc_sweep.c:256` once the helper is in place.
- **Messaging:** `proc.c:603-612` must classify records as not shareable uncopied (they are mutable). With the helper this returns 0, so records are deep-copied.

## 8. Semantics

- **Mutability:** all fields are mutable, which keeps one form. Put on an unknown field is an error; put with the wrong numeric kind or range is an error with tvec rules. Get on an unknown key returns nil, matching the `get`/struct contract. Freezing could be considered later.
- **Equality and hash:** identity, like arrays, tables and tvecs. With `compare` and `hash` NULL, value.c already gives pointer identity (`value.c:262-276,376-389`). `deep=` gets a record branch in `deep-not=` (`boot.ben:3145-3170`): same type, then every field compared with `deep-not=`, numeric fields as numbers (as tvec `deep=` does, `typed-vectors.md:59-60`).
- **Type checks:** `(type n)` returns `:Node` automatically (`corelib.c:617-621`). `abstract?` is true for records; document it. `record?`, `record/type` and `Node?` complete the set.
- **Printing:** the `tostring` hook prints one level, `:l <Node 0x…> :r nil`, so a depth-21 tree never prints recursively. `describe` and `%q` wrap it as `<Node …>` (`pp.c:326-342`). `pp`/`%m` get a struct-like branch with pp depth limits, next to the existing tvec special case (`pp.c:327`). The `next`/`length` hooks give `keys`, `pairs` and `eachp` over field names.
- **Marshal:** reuse `LB_ABSTRACT` with the reserved name `core/record` (special-cased in `marshal_one_abstract`, `marsh.c:500-527`), so no new LB code is needed.
  - Payload: version byte, descriptor (name, module, n, [field keyword, kind byte]*), then the fields. `:value` fields are recursively marshalled; numerics are raw little-endian, as for tvec (`typed-vectors.md:13-18`).
  - Unmarshal (`marsh.c:1648-1664`): validate the descriptor as untrusted input (unique names, valid kinds, n and size limits; invariant at `goose-derived-design.md:862`). Intern, allocate, **nil-fill all `:value` fields**, then call `bender_unmarshal_abstract_reuse` (`marsh.c:1615-1622`) *before* reading fields, so cycles resolve.
  - The `core/record-type` descriptor value marshals by its structural key. AOT images therefore re-intern at load.

## 9. VM access cost (estimate, not measured)

| Access | Path | Rough cost |
|---|---|---|
| `(tree 0)` on an inline array | `JOP_CALL_I` superop fast path: tag, bounds, load (`vm_superops.h:87-92`) | ~6-8 instructions, 2 dependent loads |
| `(n :l)` today, with no work | `CALL_K` → generic call → `call_nonfn` → `bender_method_invoke` → `bender_in` → abstract `get` (`vm.c:841-865`) | ~80-150 instructions |
| `(n :l)` with the proposed fast path | Record branch in `vm_superop_call`, plus a combined `bender_abstract_fast_get` (tvec, then record) in `vm_tvec_read`/`write` at the GET/IN/PUT sites (`vm.c:3108-3166`) | ~15-25 instructions |

The proposed fast path does: tag check, discriminator load, registry load, keyword→index through a tiny per-descriptor perfect hash on the keyword pointer (built at registration), then a kind switch. Non-abstract receivers pay nothing extra, because the tag test comes first.

**Expect VM field reads to stay somewhat slower than array indexing** (more dependent loads), much faster than tables, with the memory win as the main VM-tier benefit. No new opcodes: the opcode table and the `run_vm` text layout are sensitive (a 36 B shift moved time by about 4%, `gc-module-map.md:100-102`), so new code goes in out-of-line helpers and is measured.

## 10. Native and AOT

- **Tier N1 (frame and loop executors):** add `tools/loop-executor-record.ben`, a clone of `loop-executor-tvec.ben`. It emits `bender_record_native_get`/`put` probes built from the shared `record_fast.h` text (the `shared` include trick at `loop-executor-tvec.ben:12-27`). Status 0 retries the VM PC. This is bit-exact by construction.
- **Tier N2 (Tier-A unboxed kernels):** add a slot type for a record of known type.
  - Its source is a constructor call of a constant record type in the function, an optional hint, or PGO receiver profiles (`vm_profile_receiver`). Hints stay optional (`design-principles.md:50-56`).
  - Guard at entry or first use: abstract tag, `is_record`, `id == g_rec_<key>`. Guard failure deopts through the existing deopt module (`tools/callgraph-tier-a-deopt`).
  - Numeric field reads and writes reuse `emit-intrinsic-call`'s C, with the NaN-safe f32/f64 load and integer range checks (`callgraph-tier-a.ben:63-110`), against `(char*)unwrap(x) + off`.
  - Records never move (the GC is non-moving, `tree-gc-memory-phase.md:73`), so a raw base is valid while the slot holds the value.
  - The image's init interns each descriptor and checks that the runtime layout (offsets, size) equals the compile-time constants, and refuses the native code on mismatch (fail closed). This also covers `NO_NANBOX` and 32-bit targets.
- **Out of scope for N2:** `:value` field loads (Tier-A has no boxed slots) and ref stores (barrier calls). Native *tree traversal* (binarytrees `item-check`) is blocked by unrelated admission issues: `LOAD_SELF`, no-loop leaf tiers, the shift contract (`docs/internals/binary-trees-native-refusal-analysis.md:7-11,28-37,50-56`). Records do not unblock it. Say so plainly.

## 11. Interaction with `ffi/defstruct`

Move the align-up walk from `boot.ben:5501-5512` into C as `bender_layout_compute(kinds, n, offsets, &size, &align)`, exposed as `ffi/layout`. `ffi/defstruct` calls it instead of the inline loop; add a test that every existing defstruct gives byte-identical `/size` and `/offsets`.

Records call the same engine, with `:value` added and tvec kinds mapped to ffi sizes and alignments (`:f64`→`:double`, and so on). `ffi/defstruct`'s pointer API, `calloc`/`free` and `:pointer` kernel contract are unchanged. Records are not passable to C in v1; a later unsafe borrow API could allow it for all-numeric records.

## 12. Portability

- Pure C99/C11. The only new assumptions are the static asserts in §4.
- Ctz goes through a helper with an MSVC intrinsic and a portable loop fallback.
- Locks follow `abstract.c:88-96`. Pointer publication relies only on lock-ordered handoff, with no new atomics: `BenderAtomicInt` is int32/long only (`bender.h:725-735`).
- 32-bit uses the separate guard order and an 8 B header (a 2-ref node is 24 B, class 32).
- New `.c` files go in the Makefile and `meson.build`; `build_win.bat` and `plan9.mk` glob `src/core/*.c` (`gc-module-map.md:92-95`).
- Append new modules at the **end** of the amalgamation list so `run_vm` addresses do not move (`gc-module-map.md:37-38,97-105`).

## 13. Bit-exact VM and native output

- All numeric conversions live in one header shared by tvec, records, the VM fast path and the generated C. To get there, refactor `tvec_store.h`/`tvec_load.h` into a kind-generic `num_kind_store.h`/`num_kind_load.h` taking `(kind, void *dst, Bender x)`, and keep the tvec wrappers. The error text differs (`"record: …"`), but the conversion is identical.
- N1 probes use the same function as the VM.
- N2 copies the existing Tier-A NaN and range rules.
- Iteration order is declaration order, and printing is deterministic except for addresses (as for all abstracts).

## 14. Tests and benchmarks that prove it

**Semantics (`test/suite-record.ben`):**
- construct and arity errors, get/put/set, unknown-field put error;
- every numeric kind's edge cases, mirroring the tvec suite (fractions, ranges, f32 overflow, NaN payloads, s64/u64 > 2^53);
- `deep=`, `=`/hash identity, table keys, printing, `pp` depth, keys/pairs/eachp, `type`/`record?`/`Node?`;
- redefinition interning;
- marshal round-trip including cycles and shared identity; image constants; lane messages copy (mutating the copy leaves the original unchanged).

**GC (`test/suite-record-gc.ben`, `test/c/test-record-gc.c`):**
- old record ← young value across minors (barrier), owner-0 and cross-fiber stores (extending the scenario in `test/suite-gc-owner0-barrier.ben`), strict-heap export panic;
- records larger than 512 B (malloc path), weak-key tables;
- run everything under `BENDER_HEAP_VERIFY`, `BENDER_GC_VERIFY`, ASan/UBSan, and a nursery-pages build.
- Mutant: drop the barrier call, and the suite must fail.

**Discriminator safety (`test/c/test-abstract-discriminator.c`):**
- static layout asserts;
- a record whose `:u64` field holds `&bender_tvec_type`, placed next to another record, passed to tvec and other abstract APIs: everything must reject it;
- every allocator path sets the guard, including with `BENDER_ABSTRACT_CTL_INIT=0`.

**Native (`test/suite-record-native.ben` plus aot-parity cases):**
- VM vs N1 vs N2 output bit-exact, including deopt on a wrong-type receiver and a layout-mismatch refusal.

**Benchmarks (new `bench/micro/records/`):**
- tree build and walk: record vs 2-slot array vs table;
- Vec3/particle update: record vs table vs tvec SoA;
- old-record ref-store barrier ns/store (alongside `bench/gc-barrier.ben`, `goose-derived-design.md:877`).

Report time, peak RSS, allocation and collection counts (memory-census), and the GC pause histogram. Then run the full micro, extended and Benchmarks Game panels under the 3% no-regression gate (`tree-gc-memory-phase.md:170-176,211-212`). The discriminator change touches every abstract type check, so the int64-box, tvec and channel-heavy rows are the ones to watch.

## 15. May the binarytrees and merkletrees ports use it?

What the other ports use for a node:

| Program | Language | Node representation | Source |
|---|---|---|---|
| binarytrees | C | `typedef struct Node {l,r}` | `binarytrees/c/binarytrees.c:9` |
| binarytrees | Rust | `struct TreeNode` | `rust/3.rs:3-6` |
| binarytrees | Julia | `struct Node` | `julia/4.jl:8-10` |
| binarytrees | Go | `type Node struct` | `go/1.go:18` |
| binarytrees | Java | `class TreeNode` | `java/2.java:35-36` |
| binarytrees | Zig | struct | `zig/1.zig:66` |
| binarytrees | SBCL | `defclass node` | `sbcl/3.cl:13` |
| binarytrees | Swift | `indirect enum` | `swift/1.swift:23` |
| binarytrees | JS | object literal | `js/1.js:40-41` |
| binarytrees | Lua | table | `lua/1.lua:9` |
| binarytrees | Python | tuple | `python/1.py:15` |
| merkletrees | C | struct | `merkletrees/c/merkletrees.c:10-13` |
| merkletrees | Rust | `struct Node` | `rust/1.rs:1-5` |
| merkletrees | Julia | `mutable struct Node` | `julia/merkletrees.jl:5-9` |
| merkletrees | JS | `class TreeNode` | `js/1.js:1` |
| merkletrees | SBCL | `defstruct node` | `sbcl/merkletrees.cl:6` |

Every language that *has* a record type uses it; Lua, Python and JS-binarytrees use their closest built-in. A `defrecord` port is a line-for-line mirror of the Julia source, and `design-principles.md:35-36` explicitly allows port changes that "mirror the Julia source more faithfully". It also meets the tree-phase rule (`tree-gc-memory-phase.md:202-204`), **provided** `defrecord` ships first as a general, documented, tested feature and the port uses nothing benchmark-specific.

Recommendation: this is the user's decision. Keep the current array rows until the user approves, then report both rows for one panel cycle, flagged.

## 16. Implementation plan (small mergeable steps)

1. **Layout engine** — `src/core/record_layout.c` (~200 lines): `bender_layout_compute` and `ffi/layout`; switch `ffi/defstruct` to it; identity test on offsets and sizes. No behaviour change.
2. **Shared numeric conversions** — refactor `tvec_store.h`/`tvec_load.h` into kind-generic headers (`num_kind.h`, ~150 lines). Gate: the tvec suites and native tvec golden output are unchanged.
3. **Abstract discriminator** (the riskiest step, merged *before* records exist):
   - In `bender.h`: guard field, field reorder, static asserts, record-aware `bender_abstract_type`/`size`, `bender_abstract_gcobject`, config-bit bump.
   - Guard init in `abstract.c`.
   - Convert the §1.5 sites.
   - Full panel under the 3% gate.
4. **Memtype, registry and record core**:
   - `BENDER_MEMORY_RECORD` inserted in `gc.h`;
   - `src/core/record.h` (~150 lines);
   - `src/core/record_registry.c` (~300);
   - `src/core/record.c` (~450): construct, get/put with barrier, hooks, cfuns;
   - `src/core/gc_record.c` (~200): mark, verify, walk;
   - edits in gc_mark, gc_barrier, gc_sweep, gc_verify, gc_nursery_walk and proc.c.
   - Ships with C-API tests and GC verify builds; there is no `defrecord` yet.
5. **Language surface**: the `defrecord` macro and a `deep-not=` branch in `boot.ben`; `corelib` registration; printing and pp; `suite-record.ben`; `docs/records.md`.
6. **Marshal**: `core/record` and `core/record-type` hooks, untrusted-input validation, cycles, images, lanes.
7. **VM fast paths**: `src/core/record_fast.h` (~120 lines); hooks in `vm_superops.h` and the `vm.c` GET/IN/PUT sites; measure the layout effect.
8. **Native N1**: `tools/loop-executor-record.ben` (~150 lines) plus `record_native.h` probes; parity tests.

   *Status of steps 7-8 (AI-authored implementation, 2026-12-12):* the probes live in `src/core/record_fast.h` (lookup: a shift-and-mask perfect hash over the keyword's string-head hash, confirmed by the name bytes, built at registration; numeric kinds through `num_kind.h`; barrier after `:value` stores, shared with `record.c`) and `src/core/record_fast.c` (`bender_abstract_fast_get`/`put` at JOP_GET/IN/PUT, `bender_record_fast_call` in the CALL_K/CALL_1 superinstructions, `bender_record_native_get`/`put` for executors). A heap `:value` store while a strict heap is live misses, so a strict-export panic is raised by the generic path at a committed PC. The native lowering (`tools/loop-executor-record.ben`) calls the runtime probes instead of embedding the header text: the descriptor layout stays private to the runtime, and "bit-exact by construction" holds because both tiers run the same function. It is on automatically when a program's function constants include `record/define`, a record type or a record, so programs without records get byte-identical executors (`make test-callgraph-golden`). Gates: `make test-record-fast` (transcript against a `-DBENDER_TEST_RECORD_SLOW` build), `test/suite-record-fast.ben`, `make test-native-record`; measurements in `bench/micro/records/`.
9. **Native N2**: `tools/callgraph-tier-a-record.ben` (~300 lines): slot type, guard and deopt, image-init id binding and layout check; parity, deopt and mutant tests.
10. **Benchmarks** (`bench/micro/records`) and the measurement report. The port change happens only after user approval (§15).


**Step 9 status (agent-implemented, 2026-12-14):** C1–C5 of
`records-step9-design.md` landed on `perf/records-step9`. They are native
binding and guard words, static site tables in light frames and loop
executors, keyed constructors, and inline young births. Strip `:rec` receivers
(C6, nbody) are not implemented; see §8 of that document.

## 17. Risks and unknowns

- **Abstract hot-path cost:** the extra load and branch in every `bender_abstract_type` (int64 math, tvec, channels) is unmeasured, and so are `run_vm` layout effects. Step 3 is gated on measurement.
- **Public ABI change:** the `BenderAbstractHead` field reorder breaks out-of-tree native modules until they are rebuilt. The 32-bit layout is untested here.
- **Audit completeness:** any missed `bender_abstract_head(x)` on an arbitrary abstract becomes an out-of-bounds read for records. Mitigate with a grep gate and an ASan suite that pushes records through every abstract-taking core function.
- **Peak memory gain is uncertain:** pacing is per block (`gc-promotion-policy.md:54`), so a 33% smaller node may not mean 33% less peak RSS (binarytrees ~113 MiB, `compact-arrays-evaluation.md:81`). Measure it.
- **VM-tier time may not improve** on tree benchmarks, and the native tree path stays blocked by the separate admission work.
- **Registry limits:** 65,535 ids per process, and the structural-interning policy (module-qualified or not) is a user decision.
- **Unmarshal and GC timing:** confirm that no collection can run during unmarshal while a record is reachable only through `st->lookup`. Nil-filling first makes this safe either way.
- **Slab-class waste** for 40 B or 72 B records (Vec3 rounds to 48, an 8-field particle to 96). A 40 B or 80 B class would be a separate, measured decision touching `BenderFiber.nursery_cur[9]` (`bender.h:1123`, `gc_internal.h:205-207`).

### Critical Files for Implementation
- /Users/pankajdoharey/Development/Projects/janet/src/include/bender.h
- /Users/pankajdoharey/Development/Projects/janet/src/core/gc_mark.c
- /Users/pankajdoharey/Development/Projects/janet/src/core/gc_barrier.c
- /Users/pankajdoharey/Development/Projects/janet/src/core/marsh.c
- /Users/pankajdoharey/Development/Projects/janet/src/boot/boot.ben
