# Goose #8: narrow index links

**AI-authored design note.** An agent wrote this note and ran the
measurements and scratch probes behind it, working for the coordinating
agent. The owner chose the item and its place in the Goose table
(`todos.md`, section 1). No human wrote or reviewed this note, and it
changes no runtime source.

- **Base.** `master` at `440ccde7e` (G1 Step 1 merged at `c5ced4c0c`).
  Branch `design/goose-7-8`, worktree `/private/tmp/bender-g78`.
- **Companions.** [goose-scoped-arenas-design.md](goose-scoped-arenas-design.md)
  (#7, written in the same session),
  [gc-nursery-design.md](gc-nursery-design.md) (G1/G2),
  [records-design.md](records-design.md) (#2),
  [native-general-tier-design.md](native-general-tier-design.md) (B1),
  [goose-memory-status.md](goose-memory-status.md) (the row "Narrow links
  for trees/graphs").
- Evidence labels follow the nursery note: **[M]** measured in this session,
  **[S]** read from source, **[D]** derived, **[E]** estimate, **[H]**
  hypothesis for a later step to measure.

---

## 0. Summary

1. **What the item means.** In Goose, a node links to other nodes by a
   32-bit index into a growable vector instead of a 64-bit pointer. Nodes
   get smaller, links are plain integers (with no tracing or barrier), and a
   whole structure is one allocation. In Bender there are two possible forms:
   - **(A) Automatic narrow references.** A record field that only ever
     holds `nil` or a record of a known type is stored as a 32-bit
     arena-relative reference. This is a representation choice, like JVM
     compressed oops. Every node stays an ordinary GC object.
   - **(B) Node pools with index links.** A user-visible pool of rows whose
     link fields are `:u32` indices into the same pool (a `defcolumns`
     variant). This is one GC object per pool, with no per-node tracing and
     no barrier on links.
2. **What the measurements say.** Today neither form can move
   binarytrees, merkletrees or lru by more than about 1%:
   - Time goes to interpretation and frame overhead (57–76% of samples),
     allocation and GC on the tree rows, and hashing plus the barrier on lru
     (section 1). Pointer width is not on the critical path.
   - Making the node a third smaller (48 B inline array to 32 B record)
     already moved binarytrees by only −2.5% instructions and 0% cycles
     [M]. A further 32 B to 24 B step is smaller still.
   - At native-code speed (a C probe of the layouts), compressed references
     save about 6% of cycles against records, and pools about 13%
     [M, section 1.3].
3. **The Benchmarks Game rules settle which form is usable for the panel.**
   binary-trees forbids custom pools, arenas and free lists. Form (B) is
   therefore never usable on the rows that count. Form (A) is legal, since
   it is a runtime representation.
4. **Recommendation.**
   - **Do not build (A) now.** Gate it on B1 Step 1 plus records step 9
     (native typed field reads) and step 10 (record versions of the
     benchmarks). Then rerun the probe on real generated code and build (A)
     only if it shows at least 4% cycles on a record row.
   - **Build (B) as a library feature**, for users (graphs, ML, games),
     on top of `defcolumns` (#3). It is cheap and safe, but it is not a
     panel item.
   - If the owner wants #8 closed against the panel, close it "after
     measuring", as #4 was. Section 9 lists the decisions.

---

## 1. Evidence

All runs use `--aot SRC --native --no-auto-pgo --no-jit` images of the
extended sources at `440ccde7e`, with `BENDER_NO_PROFILE=1`. The machine was
loaded (load average 10–18, ML training), so instruction counts are the
figure of record and sample shares are only proportions.

### 1.1 Where the time goes [M]

`/usr/bin/sample PID 3` on binarytrees 18, merkletrees 18 and lru 1000
30000000. Self samples are grouped as follows: allocation (`bender_gcalloc*`,
array constructors), GC (mark, sweep, collect, young chains), table hashing
(`bender_dict_find`, `bender_hash`, table put/get/rehash, `bender_in`),
barrier (`bender_gc_barrier`, `bender_slab_page_for`, xfb appends), TLS, and
interpreter plus native frames (`run_vm`, `bender_fiber_funcframe`,
`bender_putindex`, `nx_*`).

| Row | Samples | Alloc | GC | Hashing | Barrier | TLS | Interp/native |
|---|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 988 | 20.5% | 17.6% | 0 | 0 | 3.5% | 57.2% |
| merkletrees | 1022 | 11.4% | 9.1% | 0 | 0 | 1.8% | 75.9% |
| lru | 1083 | 1.2% | 2.0% | 30.3% | 13.1% | 3.6% | 48.6% |

Instructions retired (N as in the panel manifest):

| Row | Instructions | Peak RSS |
|---|---:|---:|
| binarytrees 16 | 24.89 G | 120 MB |
| merkletrees 16 | 27.51 G | 151 MB |
| lru 1000 10000000 | 98.30 G | 36 MB |

binarytrees 16 builds about 14.85 M nodes, so it costs about 1,670
instructions per node [D]. The native image does not compile the tree
functions (`native-skip 1 bottom-up-tree return type not proven`,
`native-skip 2 item-check param type not in the ABI set`), so the trees are
built in the VM.

*Aside, not part of #8:* without `BENDER_NO_PROFILE=1`, the same image
retires 42.5 G instructions on binarytrees 16, on every run, even though it
was built with `--no-auto-pgo`. Section 9 raises this with the owner.

### 1.2 Does node size matter today? Records versus arrays [M]

This probe replaced binarytrees' two-slot array with `(defrecord Node [l r])`
(48 B to 32 B per node) and built it the same way:

| Variant | Instructions | Peak RSS | Cycles (3 runs) |
|---|---:|---:|---|
| array node, 48 B | 24.89 G | 120 MB | 5.59, 5.89, 5.83 G |
| record node, 32 B | 24.27 G (−2.5%) | 83 MB (−31%) | 5.94, 5.99, 5.84 G |

A node one third smaller saves 31% of RSS and no measurable time. Narrow
references would shrink a record node by a further 25% at best (32 B to 24 B,
and only with a new 24 B size class), so they would show even less.

### 1.3 The ceiling at native speed: a C layout probe [M]

`/private/tmp/g78-probe/links.c` (scratch, not committed) runs the
binarytrees workload in C. It bump-allocates from 4 KiB pages, resets after
each tree, and walks recursively. Four layouts:

- **A48:** the inline array: 16 B header, count and capacity, a data pointer
  and two NaN-boxed slots. The walk goes through `data`.
- **R32:** a record: a 16 B header and two boxed slots.
- **C24:** compressed: a 16 B header and two `u32` arena offsets in units of
  8 B, in a hypothetical 24 B class.
- **P8:** a pool: two `u32` indices per node, no header.

N = 20 (16 times the panel's work), `clang -O2`, cycles from
`/usr/bin/time -l`, three runs:

| Layout | Instructions | Cycles | vs R32 |
|---|---:|---:|---:|
| A48 | 15.13 G | 5.57–5.98 G | +35% |
| R32 | 12.16 G | 4.17–4.46 G | — |
| C24 | 12.24 G | 3.95–4.23 G | −6% |
| P8 | 11.67–11.84 G | 3.68–3.88 G | −13% |

At native speed the whole binarytrees 16 workload is about 0.6–0.75 G
instructions, against Bender's 24.9 G today. Layout is worth 6–13% of a
cost that is about 3% of Bender's current cost. Narrow links pay off only
after the native tier closes most of that roughly 30× gap.

### 1.4 What lru would gain

lru spends 13.1% of its samples in the barrier. These are stores of node
pointers into node fields and into the key map. Most of that is the
cross-owner path: `bender_xfb_bucket_append*` and two `bender_slab_page_for`
probes per store.
- Form (A) keeps those stores as pointer edges, so it removes none of the
  barrier work.
- Form (B) would remove it, because index links are numbers. lru is not a
  Benchmarks Game program, but its reference C version uses
  pointers, so a pool version would not be a like-for-like row.
- The barrier cost has a cheaper fix of its own: why does a single-fiber
  program take the cross-owner path at all? That belongs to the G1 barrier
  follow-ups, not to #8.

---

## 2. Form (A): automatic narrow references (deferred design)

The design is written down so that the gate in section 7 has something
concrete to test.

**User syntax.** No new syntax beyond a typed field kind. A record field may
name a record type:

```
(defrecord Node [l :Node r :Node])                  # nil or a Node
(defrecord MNode [hash :s64 value :s64 left :MNode right :MNode])
```

This is the Julia shape (`left::Union{Nothing,Node}`). A store of anything
other than `nil` or that record type raises the same kind of type error as a
`:u32` field given a string. S2 shape inference can later infer the kind
for untyped fields that are only ever stored a `nil` or one record type. That
inference changes no user code.

**Representation.**
- A 32-bit word holds 0 for `nil`, or `(p - arena_base) >> 4`.
- With 16 B alignment, 32 bits reach exactly 64 GiB, the default per-lane
  arena reservation (goose-derived-design, "Arena budget").
- Decompression is one add and one shift.
- Slab objects are 16 B aligned. Large objects (malloc) are not in the
  arena.

**The hard part: memory outside the arena.**
- Large records (over 512 B), the Linux fallback when the arena reservation
  is refused, 32-bit and iOS builds, and `BENDER_GC_ARENA=0` all produce
  pointers that cannot be compressed.
- Rule: a record type gets narrow fields only if (i) the process has an
  arena, decided once at type creation, and (ii) its size is under the
  large threshold.
- Otherwise the same `defrecord` gets 8 B `:value` storage with the type
  check kept. Both layouts sit behind the existing record descriptor, so
  user code cannot tell them apart.
- This doubles the layout-dependent paths: marshal, the native typed reads
  of step 9, and the GC marker. That cost is the main reason for deferring.

**The GC.**
- The marker decompresses and marks, so tracing is unchanged in count.
- The barrier takes the decompressed pointer.
- Write barriers, G1 young pages, promotion in place and Step 5's old bit
  are all unaffected, because the objects are the same objects.

**Size classes.** A gain needs the 24 B and 40 B classes:
- binarytrees: 16 + 2×4 = 24 B;
- lru node with `:s32` key and value: 16 + 4 + 4 + 4 + 4 = 32 B;
- merkle node with `:s64` hash and value: 16 + 8 + 8 + 4 + 4 = 40 B.

Adding classes changes `BENDER_SLAB_NCLASSES`, the per-fiber cursor arrays,
the capacity table and its static asserts. Records-design §1 finding 3
explains why a header-sized saving must cross a class boundary to count.

**Marshal.** Marshal writes decompressed values (the logical record). Unmarshal
re-validates the field kind and re-compresses. The format carries no arena
offsets, so images stay portable across processes and platforms.

**Threads and lanes.** The arena is per VM. A narrow reference is valid only
inside its own VM's heap. Values cross VMs by marshal (copy), so nothing
changes. A debug assertion checks that a decompressed pointer lies in the
current VM's arena.

**Native tier.** Typed field reads (records step 9) emit
`base + ((uintptr_t) u << 4)` with the null test. The layout version in
`bender-native-alloc.h` and the record descriptor checks fail closed.

**Cross-platform.**
- `uint32_t` arithmetic only, with no pointer tagging tricks; GCC, Clang
  and MSVC are identical.
- Where the arena is missing (Windows without `MEM_RESERVE` space, 32-bit),
  the wide layout is used.
- No Mac-only assumption.

**Safety argument.**
- Every compressed word is produced by the store path from a pointer
  already proven to be a record of the declared type inside this VM's arena.
- Decompression can therefore only yield such a pointer or `nil`.
- Unmarshal is untrusted input and re-validates before compressing.
- GC verify recomputes the type of every decompressed target.

---

## 3. Form (B): node pools with index links (library design)

**User syntax.** This builds on the approved `defcolumns` API (#3) by adding
one field kind:

```
(defcolumns Tree [l :link r :link])      # columns plus a count; index 0 = nil
(def t (Tree/new 1024))                  # capacity hint; grows
(def i (Tree/push t 0 0))                # returns the new row index
(Tree/l t i)  (Tree/set-l t i j)
```

**Semantics.**
- `:link` is a `:u32` column whose values are 0 (nil) or row indices of the
  same pool.
- A store is bounds-checked against `count`. A read of an out-of-range index
  is an error, never a wild access.
- Rows are never freed one by one. The pool lives and dies as one GC object
  (its column buffers are external storage, charged to pressure as tvec
  buffers are).
- Stale handles cannot exist, because there is no row reuse: the
  "no-reuse contract" of goose-memory-status. A `Tree/clear` resets
  `count` to 0. Any index kept across a clear then fails the bounds check
  or reads a new row: defined behaviour, documented like an array index.

**GC.**
- One object. Columns hold numbers only, so the marker does not traverse
  them.
- Link stores are integer stores: no barrier, no xfb.

**Fibers, threads and marshal.**
- A pool is an ordinary GC object, so it gets G1 young pages for its header
  and today's external-buffer path for its columns.
- Marshal writes the columns as typed vectors. Lanes copy.

**Native tier.** Columns are typed vectors, so the existing tvec native
loads apply (`tvec_native.h`). No new native machinery is needed.

**Where it may be used.** User programs. A panel row may use it only where
the benchmark's rules and the reference implementations allow index-based
structures. binary-trees does not. For merkletrees and lru, the owner
decides (section 9).

---

## 4. Interaction summary

| Concern | (A) narrow references | (B) pools |
|---|---|---|
| G1 young pages | unchanged (same objects) | header young, columns external |
| Write barrier | unchanged, decompressed value | none for links |
| Fibers, scoped minors | unchanged | unchanged (one object) |
| #7 scoped arenas | compatible: same pages | a pool born in a scope cancels it (external column buffers) |
| Marshal | logical values, re-validated | typed-vector columns |
| Threads | per-VM arena base; copy across | copy across |
| Native tier | step 9 typed reads plus decompress | tvec loads |
| Arena missing | falls back to the wide layout | unaffected |

---

## 5. Implementation plan

**(B) first, because it is cheap and independent.**
1. `:link` kind in the `defcolumns` layout engine, with bounds checks on
   store and read. Tests: out-of-range store and read errors, clear
   semantics, marshal round trip, growth, and a 10 M row tree walk with no
   GC traversal of the columns (checked through `gcstats` mark counts).
2. A docs page with a tree and a doubly linked list example.
   Gates: `make test`, `test-executors`, typed-vector suites, ASan.

**(A) only after its gate (section 7).**
1. Report-only: S2 counts the record fields that are only ever stored `nil`
   or one record type, across the panel and the self-hosted tools.
2. Typed record-ref kinds, with the wide layout only. This is the type check
   with no narrowing, and is useful on its own as a checked field kind.
3. The 24 B and 40 B slab classes, gated alone. Every row must stay at or
   under +1% instructions, because more classes means more cursors and
   refills.
4. The narrow layout behind the arena test, with marker, barrier, marshal
   and verify support. Mutants: decompress without the shift, skip the
   marker's decompress, skip unmarshal re-validation. Each must fail
   `BENDER_GC_VERIFY` or the suites.
5. Native step-9 reads of narrow fields.

**Common gates for every step:** `make test`; `make test-executors`; the
nursery design's GC verify matrix (section 11, "Common gates") in both
arena modes and with the arena off (wide-layout path); `asan-arena`;
mutants as listed; instruction counts on binarytrees, merkletrees and lru
(native and plain arms) with and without the record variants; builds with
GCC, Clang and MSVC (`build_win.bat`).

---

## 6. Expected gain

| Row | Today (VM-bound) | After B1 + records step 9/10 [E] |
|---|---|---|
| binarytrees (record version) | < 1% (section 1.2) | (A) 4–6% cycles, RSS −25% |
| merkletrees (record version) | < 1% | (A) 3–6% cycles with typed `:s64` hash fields |
| lru | 0 (form A does not touch hashing or the barrier) | (A) about 0–2% |
| User programs with pools | — | (B) GC marking O(pools) instead of O(nodes) |

---

## 7. Gate and kill criteria

- **(A) gate.** Rerun the section 1.3 probe on actual generated code, using
  record versions with native typed reads (records step 9 and 10). Build (A)
  only if the C24-versus-R32 difference measured on the generated code is
  at least 4% cycles on binarytrees or merkletrees (median of 5, on a quiet
  machine) and at least 2% on instructions.
- **(A) kill.** Close the automatic form "after measuring" (like #4) if:
  - the gate fails; or
  - the extra size classes cost more than 1% instructions on any
    non-record row; or
  - the dual layout cannot keep marshal output identical across arena and
    no-arena builds.
- **(B) kill.** If `defcolumns` itself is not built, (B) waits with it.
  Nothing in the Goose table depends on (B).

---

## 8. What not to do

- No pointer compression of general Bender values: NaN boxing already uses
  all 64 bits, and numbers need them.
- No automatic conversion of idiomatic node graphs into pools. A pool
  changes lifetime (every row lives as long as the pool) and identity, so
  it is a semantic change, not an optimisation.
- No environment flag. (A) is decided by type and platform, and (B) is an
  explicit API.

---

## 9. Owner decisions

1. **Form (A): defer behind the gate, or close now after measuring?**
   Recommendation: defer behind the gate, because at native speed it is worth
   about 6%.
2. **Form (B): build it with `defcolumns` as a user feature?** And may the
   merkletrees and lru panel variants use pools (their rules are looser than
   binary-trees')? Recommendation: build it, keep the panel rows pointer-based,
   and show a pool variant only alongside them.
3. **The 24 B and 40 B slab classes.** These are needed by (A) and possibly
   by records generally. Accept them as a separate, measured change?
4. **Aside found while measuring:** AOT images built with `--no-auto-pgo`
   still run profile collection unless `BENDER_NO_PROFILE=1` is set
   (binarytrees 16: 42.5 G versus 24.9 G instructions, on repeated runs).
   Is that intended?
5. **Aside:** lru spends about 13% of its time in the cross-owner barrier
   path, in a single-fiber program. This is a candidate G1 follow-up.
