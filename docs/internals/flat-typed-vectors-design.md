# Flat typed vectors: SBCL-style unboxed numeric storage for the VM, AOT and native AOT

**AI-authored survey and design under user direction.** The user asked for SBCL-style flat unboxed vectors, meaning the equivalent of `(simple-array (unsigned-byte 64) (*))`, `(simple-array double-float (*))` and static-vectors, across the VM, plain AOT and native AOT. This document is a read-only source survey at HEAD `7b2708b18f67c9d62766e372db8648c5b2b85c30` plus scratch experiments. It is a design proposal, not an implementation authorization. No repository source was changed and no runtime was rebuilt. The experiments used the existing `build/bender` (SHA-256 `9c6264883388f137…7b540bd2`, built 2026-11-27; it is **not** asserted to match HEAD and was built without `NATIVE_EXECUTORS`) and Apple clang 21.0.0 on an Apple M2 Pro. All performance figures for the proposed feature are labelled **estimates**. They are not measurements of an implementation, because none exists.

## 0. Short answer

**Bender does not have GC-opaque flat numeric vectors today, and compiled code cannot access them as raw memory.**

- **GC-opaque bulk bytes do exist.** A `buffer` keeps its bytes in a separately `malloc`ed block that the collector never scans (§1.1). A 100M-element f64 `array` costs 388 ms per major collection in a scratch run. An 800 MB buffer costs 0.25 ms (§1.8).
- **Buffers are not typed vectors.** Element access is bytewise (`put` stores `value & 0xFF`), or goes through the `ffi/read` cfunction, which is slower than `in` on an array (29 versus 20 ns per element in the VM). Counts are `int32_t`. `ffi/read :double` also does not sanitize NaN payloads. A scratch run of `ffi/read :double` on an arbitrary NaN bit pattern produced a `boolean`, and another bit pattern segfaulted the process (§1.4). That is a separate existing soundness defect.
- **Janet's `tarray` is gone.** Upstream removed it in 2021 (`1baab5eb6`, `CHANGELOG.md:485`). There is no replacement.
- **Native code reaches raw memory only through unsafe FFI.** Tier-A kernels lower `ffi/defstruct` accessors to typed C loads and stores through **unsafe raw pointers** at **constant offsets**, in loop-free kernels only. Tier-B loop executors read boxed array slots directly. Any other receiver, including any abstract, is a VM boundary at every access (§1.6). No tier performs indexed, typed, bounds-checked element access to a GC-managed flat payload.

The design below adds an abstract type `core/tvec` with these properties:

- a small GC header and a separate, refcounted, never-scanned payload block;
- ten element kinds and a fixed length;
- O(1) cost to the collector at any length.

There are two kinds of parity, and they reach different tiers:

- **Memory and GC parity with C** holds in every tier as soon as the runtime type lands.
- **Loop-speed parity with SBCL** needs native *region-local* residency: hoisted bounds checks, f64 values kept in C locals, and exact strip-mined polls. A scratch C model shows this shape reaching plain-C speed (§5.5). It does **not** require reopening the deferred Phase C/D work, as long as raw values never live across a GC-capable point (§5.6).

## 1. Survey: what exists

### 1.1 Buffers: bytes the collector never scans

- `struct BenderBuffer { BenderGCObject gc; int32_t count; int32_t capacity; uint8_t *data; }` (`src/include/bender.h:1200-1205`). Data is `array_allocate` → `bender_malloc` (`src/core/buffer.c:39-51`, `src/core/util.c:1218-1222`). Allocation and growth charge `bender_gcpressure` (`buffer.c:42`, `:95`, `:128`).
- Marking is the header only: `bender_mark_buffer` is `bender_gc_mark(buffer)` (`src/core/gc_mark.c:183-185`). The payload is freed in `bender_buffer_deinit` from `bender_deinit_block` (`buffer.c:75-80`, `src/core/gc_sweep.c:178-179`). `unsafe/pointer-buffer` wraps foreign memory with `BENDER_BUFFER_FLAG_NO_REALLOC`, and the GC then never frees it (`buffer.c:62-71`).
- Limits for this use:
  - `int32_t` count, so 2 GiB at most.
  - The buffer is growable, so `data` moves on `buffer/push*`. The native buffer put path therefore re-reads `data` on every access (`src/core/value.c:832-836` comment).
  - Element access is bytewise. `put` requires an integer and stores it `& 0xFF` (`value.c:751-761`).
  - Wider reads go through `ffi/read`, which is a cfunction call (`src/core/ffi.c:2118-2136`).
  - No `buffer/get-float64` exists; only the `buffer/push-*` writers do (`buffer.c:717-741`).

### 1.2 Typed arrays: removed upstream, no replacement

Janet's `src/core/typedarray.c` (621 lines) was deleted by upstream commit `1baab5eb6` "Remove typed arrays from the core", and `CHANGELOG.md:485` records it as moving to an external module. A source grep finds no Bender typed-array module and no replacement. The benchmark README's fairness table records that SBCL's fannkuch and fasta use typed arrays, and that SBCL-best nbody and spectralnorm use specialized double arrays, where "Array element representation differs" from Bender (`bench/benchmarksgame/README.md:190-198`).

### 1.3 `int/s64` and `int/u64`

These are abstract types `core/s64` and `core/u64`. Each holds an 8-byte payload, has no `gcmark`, and so has a GC-opaque payload (`src/core/inttypes.c:86-112`).

- **Construction and conversion.** Construction always allocates (`bender_wrap_s64/u64`, `inttypes.c:180-190`). Conversion from a number accepts only exact integers with |x| ≤ 2^53 (`bender_checkint64range`, `bender.h:964-965`; `BENDER_INTMAX_DOUBLE = 2^53`, `bender.h:165-168`). `int/to-number` raises above 2^53.
- **Scratch observations:**
  - `(+ (int/u64 5) 1)` is a `core/u64`.
  - `(= (int/u64 5) 5)` is `false`, while `compare` gives 0 and `deep=` of two boxes gives `true`.
  - u64 addition wraps.
  - 1M boxed u64 additions took 0.120 s, against 0.019 s for 1M double additions. That is about 100 ns versus 19 ns per operation, because every u64 result allocates a box.
- **FFI precedent.** `ffi/read :int64/:uint64` always returns boxes, even for small values (`ffi.c:1012-1016`).

### 1.4 FFI pointers and `unsafe/` memory

- `BENDER_POINTER` values are raw addresses that the collector never traces. `unsafe/malloc/calloc/realloc/free/ptr-add/poke` and `ffi/read/write` provide unchecked, manually freed memory. The registrations are at `ffi.c:2443-2468`, and `docs/internals/native-memory.md` says "the garbage collector cannot see raw pointers at all".
- `ffi/defstruct` generates boxed accessors (`ffi/read`, `unsafe/poke`) and also carries `:kernel {:pread|:pwrite [type off]}` metadata for `:double`, `:float` and `:int` fields (`src/boot/boot.ben:5482-5560`). Tier-A kernels lower those accessors to direct typed C loads and stores at a constant offset from a proven pointer (`tools/callgraph-hints.ben:12-29`, `tools/callgraph-tier-a-ops.ben:13-20`). The roadmap records the limits: no indexed stride, no bounds, no lifetime, and the Tier-A loop veto (`typed-unboxed-roadmap.md:47-53`).
- `bender_ffi_getpointer` accepts a buffer, a pointer, or any abstract that has a `bytes` method (`ffi.c:650-672`, through `bender_bytes_view`, `util.c:845-849`). `BenderByteView.len` is `int32_t` (`bender.h:1798-1801`).
- **Existing soundness defect (not part of this design).** `ffi/read :double` returns `bender_wrap_number(raw)` (`ffi.c:988-989`). That is the non-canonicalizing NaN-box constructor (`src/core/wrap.c:225-229`). The canonicalizing `bender_wrap_number_safe` (`wrap.c:189-193`) is used by unmarshal (`marsh.c:1655`) but not here. Two scratch runs:
  - bits `0xFFF9000000000001` read back as `boolean`;
  - bits `0xFFFA000000000001` segfaulted `build/bender` (exit 139).

  Any typed f64 or f32 read must avoid this; see §2.4. A separate fix to `ffi/read` is recommended.

### 1.5 Array, tuple and table backing stores, and how the GC traces them

| Type | Layout | Mark (`gc_mark.c`) | Free (`gc_sweep.c`) |
|---|---|---|---|
| array | `int32_t count, capacity; Bender *data` (`bender.h:1192-1197`), malloced | header, then `bender_mark_many(data, count)`, one `bender_mark` type switch per element (`:301-310`, `:263-271`) | `bender_free(data)` (`:90-96`) |
| tuple | inline `Bender[]` after the head | `bender_mark_many(tuple, length)` (`:344-349`) | with the block |
| table | `BenderKV *data`, capacity | all keys and/or values by weak kind, then the proto chain (`:312-332`) | `bender_free(data)` (`:97-102`) |
| struct | inline KVs | all KVs plus the proto (`:334-342`) | with the block |
| buffer | `uint8_t *data` | header only (`:183-185`) | `bender_buffer_deinit` (`:178-179`) |
| abstract | inline payload after `BenderAbstractHead` | header plus optional `type->gcmark` (`:187-260`) | `type->gc` finalizer (`:73-78`, `:181-182`) |

Doubles in a Bender array are NaN-boxed immediates. A Bender f64 array already costs 8 bytes per element and never allocates per element, which differs from SBCL's boxed `simple-vector` of double-floats. What it costs is the **O(n) mark scan** on every major collection, a type guard on every load, and a barrier call on every native store (`bender_gc_barrier_value`, `value.c:896-917`, elided for immediates inside).

### 1.6 Payloads the GC skips entirely

Yes: strings, symbols and keywords (inline bytes, header-only mark), buffers, and every abstract whose type has no `gcmark` (`core/s64`, `core/u64` and others). Raw `BENDER_POINTER`s are not GC objects at all. Threaded abstracts live outside the per-VM heaps under an atomic refcount. `core/shared` (M5) is the working precedent for a refcounted, flattened, cross-VM payload with no GC pointers (`src/core/ev.c:6957-6967`, `docs/internals/shared-structs-design.md` §1, §4).

No current type combines a GC-opaque payload with typed element semantics.

### 1.7 What native code can read and write without boxing today

- **Tier-B loop executors** (`tools/loop-executor.ben` and friends) keep every value in boxed frame slots `s[k]`, with `NX_NUM` guards and per-operation telemetry. `in`/`get` get an inline ARRAY/TUPLE branch with a bounds check, and **every other receiver is `NX_BOUNDARY`**. This was confirmed in freshly generated `native.c` for a scratch `(in a i)` loop, and the array read shape is in `tools/loop-executor-call.ben:28-32, 253-266`. Array and buffer puts go through `bender_native_array_put_fast` and `bender_native_buffer_put_fast` (`value.c:832-917`). Division is a VM boundary by default (`loop-executor.ben:123-136`, `:842-856`; `BENDER_NATIVE_DIVIDE=0`).
- **Tier-A kernels** have typed C locals (`double`, `int64_t`, `uint64_t`, narrow widths; vocabulary at `tools/callgraph-ctypes.ben:27-58`). They are loop-free ("loop requires resumable VM quantum polls", `tools/callgraph-native-lib.ben:111`).
- **Opt-in exact-pattern resident regions** keep doubles in C locals inside one region:
  - `tools/native-numeric-loop.ben:76-161`, behind `BENDER_NATIVE_NUMERIC_LOOP=1`;
  - `tools/native-scalar-loop.ben`, behind `BENDER_NATIVE_SCALAR_LOOP=1`, which requires a single backedge (`:92`);
  - the Mandelbrot region, behind `BENDER_NATIVE_MANDEL_REGION=resident`.

  Each region has no allocation, call or GC point except the non-allocating `bender_native_poll(1)` (`src/core/vm.c:274-281`). Each materializes every boxed slot before every poll, exit and return (`mandel-residency-proof.md` §Publication; `numeric-loop-residency-results.md`).
- **The design records** reject transparent packed `BenderArray` storage, because the public ABI exposes `Bender *data` (`fannkuch-numeric-array-design.md` §Decision). They place typed arrays outside the analysis of the non-typed tracks (`numeric-native-gap-analysis.md:75`). The roadmap's typed-memory items require the effective-type and alias gate first: there is no `-fno-strict-aliasing` in `aot-run-cc` (`typed-unboxed-roadmap.md` §0, §4).

### 1.8 The deferred typed-execution tracks

`phase-bc-decision-audit.md:3-16` records a formal user deferral of four tracks:

- Phase B provenance and admission;
- the Phase C Stage0 runtime publication pilot;
- the sole-root oracle;
- strict-FP typed production (`BENDER_NATIVE_STRICT_FP_BASIC = 0`).

Reopening requires a new concrete prerequisite and independent review. `typed-residency-execution-prerequisites.md` (E0–E3) and `typed-residency-readiness-audit.md` list what typed residency across VM-visible transitions would need: root publication of raw slots at every guard, poll, call, collection and exit; live binding; and an FP-trap contract. C0–C3 remain analysis-only scaffolding.

### 1.9 Scratch evidence (ephemeral, `/tmp/ftv`)

All runs used `build/bender` as identified above. The scripts and C file are in `/tmp/ftv` for this session only.

| Experiment | Result |
|---|---|
| Major `gccollect` with one live f64 `array` of n elements, mean of 10 | n=10: 0.33 ms; 1M: 4.5 ms; 10M: 39.0 ms; **100M: 388 ms** (RSS 805 MB) |
| Same with one live `buffer` of 8n bytes | 0.25, 0.24, 0.26, **0.25 ms** (RSS 806 MB) |
| VM sum of 10M via `(in a i)` | 0.202 s including allocation |
| VM sum of 10M via `(ffi/read :double b (* 8 i))` | 0.289 s for the read loop |
| NaN bits through `ffi/read :double` | wrong type, or segfault (§1.4) |

The 100M-element array costs about **3.9 ns per element per major collection** of pure scan. The opaque payload is constant.

## 2. Value representation

### 2.1 Abstract type, not a new primitive tag

All 16 four-bit NaN-box lowtags are taken (`bender.h:518-535`, `:790-797`), so a new `BenderType` would mean redesigning the NaN box. Use **one abstract type**, `core/tvec`, whose element kind is a field. Native guards then cost one type-pointer compare plus one kind-byte compare. The abstract payload is a small fixed header:

```c
/* Public in bender.h (generated native C reads it, like BenderArray). */
typedef struct BenderTVecBlock {        /* separate allocation, never scanned */
    BenderAtomicInt refcount;           /* owners + views (+ other VMs if shared) */
    uint32_t flags;                     /* MMAP, FOREIGN(no free), SHARED, READONLY */
    size_t bytes;                       /* mapped/allocated payload size */
    void *base;                         /* allocation base, for free/munmap */
    /* data begins at a 64-byte boundary */
} BenderTVecBlock;

typedef struct BenderTVec {             /* the abstract payload, slab-allocated */
    void *data;                         /* first element; fixed for the lifetime */
    int64_t length;                     /* elements; immutable after construction */
    uint8_t kind;                       /* BENDER_TVEC_U8 .. BENDER_TVEC_F64 */
    uint8_t shift;                      /* log2(element size) */
    uint16_t flags;                     /* VIEW, SHARED, READONLY */
    BenderTVecBlock *block;             /* refcounted payload owner */
} BenderTVec;
```

- **The GC sees a leaf.** `gcmark = NULL`, so marking is `bender_gc_mark(head)` and nothing else (`gc_mark.c:254-259`). The finalizer `gc` decrements `block->refcount` and frees the block at zero. Views hold the **block**, not the parent header, so there is no GC edge at all. Marking costs the same for 10 elements as for 100M.
- **`data` and `length` never change after construction.** This is the key property for compiled code. Bounds checks hoist with one entry guard, and a raw pointer stays valid while the header is reachable. Arrays and buffers cannot offer this, because they grow and reallocate.

### 2.2 Element kinds

| Canonical kind | C type | Accepted aliases (existing vocabularies) |
|---|---|---|
| `:u8 :s8` | `uint8_t int8_t` | `:i8 :uint8 :int8` |
| `:u16 :s16` | `uint16_t int16_t` | `:i16 :uint16 :int16` |
| `:u32 :s32` | `uint32_t int32_t` | `:i32 :int :uint32 :int32` |
| `:u64 :s64` | `uint64_t int64_t` | `:i64 :long :uint64 :int64` |
| `:f32 :f64` | `float double` | `:float :double` |

The canonical names follow the user's request and `int/s64`. The aliases accept the hint vocabulary (`callgraph-ctypes.ben:47-58`) and the FFI vocabulary (`ffi.c:591-603`) so that hints and signatures interoperate. Final names are decision **D1**.

### 2.3 Allocation: malloc, arena or mmap

- **Never the GC arena.** `arena.c` is a per-VM, lane-isolated reservation that the slab carves into 4 KiB pages. It is released at VM teardown, and it is compiled out on iOS and 32-bit targets (`src/core/arena.h:23-52`). A payload there could not outlive its VM, so it could not be shared, and it would not return memory to the OS promptly.
- **Small and medium payloads (below `BENDER_TVEC_MMAP_MIN`, default 256 KiB):** `bender_calloc(bytes + 64 + sizeof block)`, aligned by hand to 64 bytes, with the block header in front. This uses the embedder-configurable allocator family and zero-fills.
- **Large payloads (at least the threshold):**
  - POSIX: anonymous `mmap`, page-aligned, with lazily zeroed pages, so `tvec/new :f64 100000000` costs nothing until it is touched, exactly like C `calloc`. Freed with `munmap`.
  - Windows: `VirtualAlloc`/`VirtualFree`.
  - Linux at 2 MiB or more: optional `madvise(MADV_HUGEPAGE)`.

  An explicit threshold avoids glibc's dynamic mmap threshold, which can keep freed blocks of up to 32 MiB resident in the heap, and it is deterministic across platforms. If `BENDER_NO_MMAP` is set or a platform policy applies (iOS, Switch), large payloads fall back to the calloc path (decision **D9**).
- **Alignment:** data is aligned to 64 bytes. That is a cache line and covers every SIMD width. Views are aligned to their element only. Native code may assume element alignment, and assumes 64 bytes only after an entry check.
- **Failure is a catchable Bender error,** for example "tvec: cannot allocate 800000000 bytes". It is raised *before* the header is created. It is not `BENDER_OUT_OF_MEMORY`, because user-sized requests can reasonably fail.
- **Length limits:** at most 2^53 − 1 elements and at most `SIZE_MAX` bytes. Indices are exact integer numbers. Fast paths try `bender_checkint` (int32) first, then fall back to an exact-int64 decode, so vectors longer than 2^31 elements work.

### 2.4 Fixed size, views, NaN rule

- **Fixed-size, like `simple-array`.** Growth would break pointer and length immutability, which every fast path depends on. `tvec/resize` returns a new copy. Growable typed storage is a non-goal (decision **D10**).
- **Views (phase 2).** `(tvec/view v start end)` makes a new header that shares `block`, with `data += start << shift`. A view of a view flattens to the same block. Views are same-kind only. A cross-kind view (f64 bits seen as u64) would break C effective-type rules, and the AOT `cc` line has no `-fno-strict-aliasing` (`typed-unboxed-roadmap.md` §0). Reinterpretation is `tvec/bits`, a copying `memcpy`. A view keeps the whole block alive; that is documented, not hidden.
- **NaN rule for `:f64` and `:f32` reads.** A loaded double `d` is boxed unchanged when `bender_type` would decode it as `BENDER_NUMBER`. Otherwise it becomes the canonical NaN, the same value `bender_wrap_number_safe` produces. Every NaN that came from a Bender number therefore round-trips bit-for-bit. Foreign bits from FFI, `tvec/from-bytes` or f32 widening can never forge a pointer tag. In NONNANBOX builds the rule is the identity. Stores need no check: a Bender number's bits are stored unchanged, and `:f32` stores round with C conversion. Out-of-range values become ±Inf under Annex F; the implementation must assert `__STDC_IEC_559__` or clamp explicitly.

## 3. Language surface (proposal; names are decision D1)

| Operation | Form | Semantics |
|---|---|---|
| construct | `(tvec/new kind n &opt fill)` | zero-filled unless `fill` is given |
| | `(tvec/from kind xs)` | from any indexed or iterable value; each element converts with the store rules |
| | `(f64vec 1 2 3)`, `(u8vec ...)`, ... | variadic sugar, in the style of Clojure `double-array`/`byte-array` (optional) |
| | `(tvec/from-bytes kind bytes &opt endian)` | copies; length must be a multiple of the element size |
| shape | `(length v)`, `(tvec/kind v)`, `(tvec/elsize v)` | abstract `length`; `kind` returns the canonical keyword |
| read | `(in v i)`, `(v i)` | out-of-bounds or non-integer `i` raises, like arrays |
| | `(get v i &opt dflt)` | invalid or out-of-bounds key returns `dflt`, like arrays |
| | `(tvec/get v i)` | `in` semantics; compiles to the dedicated opcode (§4) |
| write | `(put v i x)`, `(set (v i) x)`, `(tvec/set v i x)` | out of bounds **raises** (arrays grow; tvecs are fixed). A value not representable in the kind raises (D3) |
| bulk | `(tvec/fill v x &opt start end)`, `(tvec/copy dst dpos src spos n)` | `memmove` semantics; kinds must match |
| | `(tvec/slice v &opt s e)` | new copy |
| | `(tvec/view v s e)` | shared (phase 2) |
| | `(tvec/clone v)`, `(tvec/resize v n)` | new copies |
| convert | `(tvec/->array v)` | boxed elements |
| | `(tvec/bytes v)` | buffer copy |
| | `(tvec/bits v kind)` | same-size reinterpret copy |
| | `(tvec/get64 v i)` | returns `int/s64`/`int/u64` for all integer kinds; floats raise |
| iterate | `each`, `eachp`, `map`, `reduce` | abstract `next` yields indices `0..n-1`, as for arrays |
| print | `<tvec :f64 1000000 [0.5 0.5 0.5 ... 0.5]>` | first and last few elements |
| equality | `=` | identity; mutable, like arrays and buffers. No `compare` hook, because `=` on abstracts calls `compare` (`value.c:243-264`) |
| | `deep=` | kind, length and element-wise `=` (IEEE: NaN ≠ NaN, -0 = 0). Teach `deep-not=` (`boot.ben:3145`) and add `tvec/equal?` |
| hash | default pointer hash | consistent with identity `=` |
| FFI | pass `v` as a `:ptr` argument | data pointer, through a special case in `bender_ffi_getpointer` so that vectors above 2 GiB work |
| | `(tvec/pointer v)`, `(tvec/wrap-pointer kind p n)` | FFI-sandbox-gated; `wrap-pointer` is non-owning, `FOREIGN` |

**Conversion in, for integer kinds.** An integer-valued number in the kind's range, or an `int/s64`/`int/u64` box in range, is accepted. Anything else raises. That covers fractional values, NaN and out-of-range values. This is SBCL's safety-1 behaviour. Bender buffers wrap instead (`& 0xFF`), so wrap versus raise is decision **D3**; a `tvec/set-wrap` could serve modular code. For float kinds, any number is accepted.

**Conversion out, and what `get` returns for a u64 element above 2^53.** These are the options:

| Option | `get` on a 64-bit element | Pros | Cons |
|---|---|---|---|
| A. always box | `int/u64`/`int/s64` every time (the `ffi/read` precedent) | type-stable, exact | about 100 ns and one allocation per read in the VM; `(= (get v i) 5)` is false; native code must exit to the VM to allocate on every read |
| B. number when exact, otherwise box | number when \|x\| ≤ 2^53, box above | fast and exact | **value-dependent type**: code that works on small data silently switches to box arithmetic, with box `=` and `compare` semantics, at large values |
| C. number when exact, otherwise **raise**, plus `tvec/get64` for full range | number, or the error "u64 element exceeds 2^53; use tvec/get64" | type-stable, allocation-free, exact; matches `int/to-number` and the Tier-A "exact for \|v\| ≤ 2^53" convention (`callgraph-tier-a-flow.ben:282`); native lowering is one range check, then exit to the VM, which raises at the original PC | full-range consumers must use `get64` (boxed) or native code with raw u64 |
| D. truncate to double | rounded number | fast | silent precision loss; rejected |

**Recommendation: C (decision D2).** Hashing, RNG and bitset code that needs full-range u64 either uses `get64` in the VM or stays raw inside native regions. Raw u64 arithmetic in regions is outside the minimal subset (§5.6). `:s64` is symmetric: values with magnitude at most 2^53 are returned as numbers; larger values raise and require `tvec/get64`. `:u32` and narrower kinds always fit exactly.

## 4. Marshal, threads and lanes

- **Marshal (copying).** The abstract `marshal` method writes the kind, the length and the raw elements in explicit little-endian order. `unmarshal` allocates through §2.3. This covers `ev/thread` arguments, `proc/send` copies and **AOT image constants**: a top-level `(def v (tvec/new ...))` is marshalled into the image, so plain AOT gets typed constants with no extra work. Marshal buffers have `int32_t` counts, so vectors above about 2 GiB cannot be marshalled and raise. A view marshals as an independent copy of its window, which means aliasing between views is not preserved (decision **D4**; the alternative of marshalling the parent plus a window preserves aliasing but can copy a huge parent for a tiny view).
- **Sharing.** The default is copying, consistent with the approved exclusive-independent-heaps contract (`phase-bc-decision-audit.md:28`) and `proc-lanes.md`.
  - `(tvec/share v)` returns a **read-only shared** vector. Its header is a *threaded* abstract (`bender_abstract_threaded`), and its `block` has `SHARED|READONLY`. It passes by pointer under `BENDER_MARSHAL_UNSAFE` with a transit incref, exactly as channels and `core/shared` do (`marsh.c:490-505`).
  - Reads are race-free. Lifetime is the atomic block refcount. `length` and `data` are immutable, so no reader can observe a resize.
  - **Mutable shared vectors**, where workers write disjoint ranges, are a later decision (**D5**). They need relaxed-atomic element access in the runtime helpers, a rule that native regions treat them as racy and may not use `restrict`, and user synchronization through channels or mutexes for happens-before. Until then, `put` on a `READONLY` vector raises.
  - One check belongs in the implementation: `BENDER_P2_MAILBOX`'s uncopied fast path (`proc-lanes.md:106`) must classify `core/tvec` as copy-only unless the vector is shared.
- **Static and pinned vectors.** SBCL needs static-vectors because gencgc moves objects. Bender's collector is non-moving and the payload is outside the heap entirely, so **every tvec payload address is stable for its lifetime**. No separate static variant is needed. The FFI rule is the same as for buffers: keep `v` reachable while C holds the pointer. A `:page-aligned` construction flag, which puts the block header in a separate allocation, covers mprotect and DMA uses.

## 5. Compiled access

### 5.1 VM fast paths (plain VM and plain AOT)

The fast paths come in two steps.

1. **Guarded inline paths in the existing opcodes**, with no compiler change. `JOP_IN`, `JOP_IN_IMMEDIATE`, `JOP_GET`, `JOP_GET_INDEX`, `JOP_PUT`, `JOP_PUT_INDEX` and `JOP_LENGTH` (`vm.c:3215-3285`) currently go through `bender_in`/`bender_get`/`bender_put` and then the abstract's `get`/`put` method pointer.
   - Add a `vm_tvec_fast_*` hook from a new textual include `src/core/vm_tvec.h`, modelled on `vm_superops.h`. `vm.c` is 4,672 lines, so the logic must not live in it.
   - The hook checks for the abstract tag, `type == &bender_tvec_type` and an int32 index, then does a bounds check, a kind switch, the load and the box.
   - Any miss, error or u64 value above 2^53 falls through to the unchanged generic call, so errors and messages stay identical.
   - The hook runs **before** `vm_commit()`, as the guarded numeric aliases do.
   - Stores never need a write barrier: the payload contains no references.
2. **Dedicated opcodes `JOP_TVEC_GET` and `JOP_TVEC_PUT`**, appended to the enum so that existing opcode numbers and marshalled bytecode are unchanged (the `JOP_IN_IMMEDIATE` precedent, `bender.h:1954-1962`). They are produced by `BENDER_FUN_TVEC_GET/SET` funopts for resolved calls to the core `tvec/get` and `tvec/set` (`src/core/cfuns.c:477`, `compile.h:55-87`).
   - These are **not type proofs**. A wrong receiver takes the cfunction's slow path and error.
   - They give the bytecode type verifier (`tools/bytecode-types.ben`) a fact that generic `in` cannot provide: the destination is a `:number`, or the operation raised. Downstream `NX_NUM` guards and region planning can use that without proving the receiver's type.
   - Kind-specialized opcodes are not proposed. The kind switch is one predictable branch, and the VM has no quickening.

Expected VM cost: about the same as `in` on an array (roughly 20 ns per element in the scratch run), against 29 ns for `ffi/read`. The VM tier gains **density, O(1) GC and exact 64-bit storage, not loop speed**.

### 5.2 Tier-B executor lowering: the prerequisite, not the payoff

This step goes in a new module, `tools/loop-executor-tvec.ben`. `loop-executor.ben` is 971 lines, at the ceiling, and `loop-executor-call.ben` holds the call ladder.

- **Reads.** In the emitted `in`/`get`/`inim` and the callable-read ladder, add a branch after ARRAY/TUPLE:

  ```c
  } else if (bender_checktype(nxds_, BENDER_ABSTRACT) &&
             bender_abstract_type(bender_unwrap_abstract(nxds_)) == &bender_tvec_type) {
    const BenderTVec *tv = bender_unwrap_abstract(nxds_);
    if ((uint64_t) nxi_ >= (uint64_t) tv->length) { NX_BOUNDARY(4); }
    if (!bender_tvec_load_boxed(tv, nxi_, &s[5])) { NX_BOUNDARY(4); } /* u64 > 2^53 -> VM raises */
  } else { NX_BOUNDARY(4); }
  ```

- **Writes** go through `bender_native_tvec_put_fast`. It refuses before mutating on any bounds, representation or `READONLY` failure, has no barrier, and commits through the same probe hook as `bender_native_array_put_fast`.
- **Why this is mandatory before any benchmark port:** today a tvec receiver is a **VM boundary on every element access**. A port without this step would be slower than the boxed-array original.
- Control is `BENDER_NATIVE_TVEC=1`, off until review.

### 5.3 Region-local residency: the source of SBCL parity

This step extends the `native-scalar-loop` lowering, which works on original PCs and has `plan(d)`/`emit-head` and type and range verifiers, with typed-vector element operations, in a new module `tools/native-tvec-loop.ben`. Admission for version 1:

- **Shape:** one innermost single-backedge loop, as `native-scalar-loop.ben:92` already requires. The body may contain:
  - `+ - *` and comparisons on numbers;
  - tvec loads and stores through `JOP_TVEC_GET/PUT` or `in`/`get`/`put`, on receivers held in **loop-invariant slots**;
  - integer induction variables;
  - direct calls to the existing pure-C list (`math/sqrt`, ... in `s4b-pure-names`, `loop-executor-call.ben:39`). `sqrt` is correctly rounded, so it is bit-exact.

  The body may not contain allocation, Bender calls or other effects. **Division** is admitted only under the existing `BENDER_NATIVE_DIVIDE` gate, which is a recorded NO-GO (`native-division-restoration-design.md`; decision **D6b**).
- **Entry guards** come before any write. Each receiver slot must be a `core/tvec` of the planned kind. The planned kind comes from a `:hint`, from PGO, or from a two-way dispatch emitted for f64 and s32. The guards also check that i0 and n are exact integers, `0 ≤ i0`, and that `n ≤ length` for every receiver indexed by `i + c` with `c` constant (`n + c ≤ length`). On refusal, control falls through to the untouched generic executor at the same PC, which is the existing `goto nxnr_generic2_` pattern.
- **Hoisting.** Under those guards, every in-loop bounds check disappears. Other index expressions keep a per-access check that exits at the **original PC** with exact state.
- **Locals.** Doubles and integers stay in C locals. `data` pointers are C locals, valid because (a) the loop-invariant slot keeps the header rooted, (b) the region has no GC point, and (c) `data` and `length` are immutable. No pointer is kept across a region exit. Each entry re-reads the header.
- **Polls are exact and strip-mined.** Per strip of `m ≤ K` iterations (K = 4096), call `bender_native_poll_room(m)`, run `m` iterations with no poll, then `bender_native_poll_consume(m)`. When there is not enough room, fall back to one exact `bender_native_poll(1)` per iteration (`vm.c:293-311`; the S1-a precedent for exact inline poll accounting).
  - The quantum-expiry iteration and the interrupt PC are identical to the unbatched code.
  - Only the observation of an asynchronous `auto_suspend` is delayed, by at most K iterations. That is indistinguishable from a later arrival (decision **D8**).
  - Per-PC retirement telemetry is added in bulk, `m ×` each PC.
- **Materialization:** every live boxed slot, temporaries included, is written to `s[]` before every poll that fires, every refusal, every exit and the region end, as `numeric-loop` and Mandelbrot `resident` already do. f64 values are boxed with the §2.4 NaN rule only if they were loaded from a vector. Arithmetic results are boxed exactly as the VM would box them, with no canonicalization (`native-division-restoration-design.md`: canonicalizing would change VM output).
- **Aliasing:** no `restrict`. Two receivers may share a block. The C compiler's own runtime overlap checks keep vectorization of element-wise loops correct. Payload access uses only the element's C type, so there is no strict-aliasing exposure.
- **FP:** the existing executor prelude applies: `#error` under `__FAST_MATH__`, `FP_CONTRACT OFF`, `-ffp-contract=off`, and the generic path when `FLT_EVAL_METHOD != 0` (`loop-executor.ben:461`, `boot.ben:7212-7216`). Reductions are not reassociated, the same as SBCL and C without fast-math.

Version 2 lifts nested loops, so a region can span `advance`'s pair loops. Version 3 adds known calls to admitted pure Tier-A kernels inside a region, such as spectralnorm's `A`. That is pure C with no GC, allocation or poll (`native_known_call.c`, `tools/native-pure-leaf.ben`).

### 5.4 Native admission and verification rules that apply unchanged

- Runtime descriptor validation of exact bytecode words stays authoritative. Arbitrary-PC entries use the generic executor.
- Descriptors never embed GC pointers, and `&bender_tvec_type` is a link-time constant.
- Exits happen before effects, at the original unexecuted PC, so the VM performs each operation exactly once (`loop-executor.ben:1-6`).
- Poll count, poll PC and fairness are preserved. Raw locals are not authoritative across resume.
- The strict-FP prelude applies, and division stays quarantined unless D6b is decided.
- Opt-in switches, default off.
- The acceptance standard of `typed-unboxed-roadmap.md:13`:
  - exact output versus the boxed path;
  - mixed-width, GC, forced-quantum and exception tests;
  - `make NATIVE_EXECUTORS=1` with `BENDER_NATIVE_EXECUTORS=1`;
  - paired A/B at ±3%.
- The gate list of `fannkuch-numeric-array-design.md` §Gates: alias partitions, invalid receivers, GC stress, forced interrupts at every poll, error PC and trace parity.
- An independent strong-tier review before any default-on promotion (AGENTS.md).

### 5.5 Scratch C model of the lowering shapes (estimate input, not Bender code)

`/tmp/ftv/shapes2.c` is an AI-authored model: NaN-box layout, frame slots in memory, Bender's poll condition, compiled with `-O3 -fwrapv -fno-math-errno -fno-trapping-math -ffp-contract=off`. It ran 10M f64 elements, 10 reps, three runs.

| Shape | sum (latency-bound) | axpy `y=a*x+y` (throughput-bound) |
|---|---:|---:|
| today's executor shape: boxed slots, guards, bounds, poll per iteration | 57.7–58.3 ms | — |
| resident region over a **boxed array** (tag check per element), strip polls | 9.06–9.07 ms | 10.1–10.3 ms |
| resident region over an **f64 vector**, poll per iteration | 9.2–9.6 ms | 5.95–6.17 ms |
| resident region over an **f64 vector**, strip-mined exact polls | 9.01–9.09 ms | **2.59–2.81 ms** |
| plain C | 9.03–9.07 ms | 2.67–2.88 ms |

What the model shows:

- **Residency is the main lever.** It gives about 6.4× on the sum shape, and it works on boxed arrays too.
- **The typed payload adds** branch-free, vectorizable inner loops: 3.8× over boxed residency on axpy, matching C. It also adds O(1) GC, 1–8 byte density and exact 64-bit storage.
- **Strip-mining matters** for throughput-bound loops: 2.2× on axpy.

This is a model, not a measurement of Bender. Real regions add entry guards, materialization and telemetry.

### 5.6 Does this need the deferred Phase C/D reopened?

**No, for the minimal subset:** §5.1, §5.2 and §5.3 version 1. Raw f64 and integer values live only inside one region that has no GC-capable point, and they are materialized before every poll and exit. This is the same class as the existing opt-in resident experiments, which were built without reopening, and it needs neither the Stage0 root publication, nor the sole-root oracle, nor the strict-FP capability bit. That bit governs deferred-publication typed production, not C arithmetic, which generic executors already perform.

The minimal subset still needs user authorization for two things:

- **D6a:** generalizing region lowering from exact-witness patterns to a planned typed-vector loop class. This is new native-codegen semantics, default-off, with strong-tier review.
- **D6b:** division inside regions, which is a separate, existing NO-GO.

Reopening **would** be needed for any of these, and is recommended against until §5.3 is measured:

- raw values live across calls, allocation or collections (Stage0 publication, E2);
- a typed native-to-native ABI or typed frame slots (E1/E2);
- **raw u64 locals** carried across VM-visible boundaries. A u64 region would need wrapping `int/u64` operator lowering, and boxing at exit, which allocates and is classed as a VM boundary today;
- FP trap-state semantics beyond the current prelude (E0).

## 6. GC interaction

- **Finalization and free.** The header is a normal abstract. The sweep runs `type->gc`, which decrements `block->refcount`; at zero the block is `free`d or `munmap`ped.
  - Threaded (shared) headers finalize on their home VM (`BenderAbstractHead.home_vm`, `bender.h:1252-1268`), and the block refcount handles readers on other VMs.
  - Process exit runs the existing teardown finalizers (`gc_teardown.c:345-353`).
- **Quarantine delays payload free by one drain.** Dead non-string blocks are quarantined, and `deinit` runs at the next drain (`gc_sweep.c:290-319`, `:348`). A loop that allocates a new 800 MB vector while the previous one sits in quarantine therefore peaks at twice that size.
  - **Proposal:** a VM counter `tvec_quarantined_bytes`, plus a drain when it exceeds `BENDER_TVEC_QUARANTINE_BYTES_CAP` (64 MiB by default), alongside the existing count cap (`gc_sweep.c:363-370`).
  - Releasing the payload at quarantine *entry* is unsafe without an audit. Weak-drop only reads headers, but the header must stay intact, so an early-payload-release hook would be a GC change requiring strong-tier review.
- **Collection triggers.**
  - Construction charges `bender_gcpressure(bytes)` (`gc.c:107-109`), as buffers do. A large allocation then makes the next safepoint run a major collection (`vm_gc_gate_impl.h:9-10`), which costs nothing for the vector itself, so dead big vectors are reclaimed promptly.
  - The major threshold scales with live **blocks** (`gc_collect.c:281-283`), not with live external bytes. With a large live vector, many short-lived medium vectors cause a major collection every `gc_interval` bytes. That is correct, but potentially frequent.
  - A follow-up policy commit could add `tvec_live_bytes` to the threshold, giving heap-doubling behaviour for external memory. It changes GC policy and must be measured on the existing GC suites, so it is not in the first commit.
  - Minor collections ignore external pressure, which is acceptable: a dead young header is still swept and finalized by a minor collection.
- **Fragmentation.** Headers are uniform small slab objects, so the non-moving heap does not fragment further. Payloads at or above the threshold are mmapped and fully returned. Medium payloads churned through malloc can leave RSS above the live set; the risk is documented and the threshold is tunable. There is no explicit `tvec/free!`. It would break length immutability, and with it every hoisted check, and would dangle views and shared readers. It is a non-goal unless a refcount-checked `release!` is specifically requested.
- **Diagnostics.** Add live, quarantined and mmapped byte counts to the GC statistics. Tests should assert that major-collection time with one 100M-element vector equals the time with a 10-element vector, within noise (compare §1.9).

## 7. Benchmarks

Bender, SBCL-best and C times are from `cross-language-results-2026-11-25.md`, which is load-caveated. Gains are **estimates**, conditional on the named steps being admitted and correct. Ports are fair because SBCL-best itself uses specialized double arrays and declarations (`bench/benchmarksgame/README.md:192-197`). SBCL's own shipped nbody, with boxed vectors and safety 3, is 33× slower than SBCL-best (9.68 s against 0.293 s). Keep the boxed ports as separate arms and report both.

| Program (perf size) | Today: best Bender / SBCL-best | Typed port | After §5.2 only | After §5.3 v1 | Full: v2/v3 + D6b |
|---|---|---|---|---|---|
| spectralnorm (5500) | native 32.1 s / 1.93 s (19.2×) | `u v tmp` → `:f64` | 1.0–1.3× (call ladder becomes a guarded load) | inner `j` loop resident, but `A` is a call, so it is excluded: ≤1.2× | inner loop resident with `A` as a known C call (`A` already runs C division in its Tier-A kernel): **8–15×, about 2–4 s** |
| nbody (5M) | native 11.8 s / 0.293 s (41×) | seven `:f64` vectors of 5 | 1.1–1.5× | the pair loop has a division, so VM boundary per pair; ≤1.3× | `advance` as one nested region with `sqrt` and division: **10–30×, about 0.4–1.2 s** |
| fannkuch (10) | plain 3.9 s / 0.282 s (13.7×) | `perm1 count q` → `:s32` (or `:u8`) | 1.0–1.3× | copy, flip and rotate loops resident (int locals): 1.5–3× | nested `count-flips` region: 3–6× |
| mandelbrot (16000) | 2.19 s / 0.235 s | **not ported**: no numeric array in the hot loop; output is already a byte buffer | 1× | 1× | 1× |
| fasta (perf) | 1.41 s / 0.136 s | cumulative probability tables → `:f64` | ≈1× | 1.0–1.3× | modest; the hot cost is the LCG and output |

Typed ports in the VM and plain-AOT arms should be about neutral, 0.9–1.2×.

Two cautions belong next to these figures:

- **Most of the speedup comes from residency, not from the element type.** Boxed-array residency would recover most of the spectralnorm and nbody gains as well (§5.5, latency-bound loops). Attribute gains to their steps with per-step A/B runs.
- **Divisions and known calls are gates for nbody and spectralnorm,** not details.

Add three typed-only workloads that show the memory and GC property:

1. 100M-element `:f64` sum and axpy, with RSS and GC pause, against a boxed array.
2. A sieve of Eratosthenes over a 100M `:u8` vector.
3. A `:u64` xorshift fill and histogram, using `get64`.

## 8. Small-commit plan

Each commit is atomic and has its narrow tests. Runtime modules are new files wired through the Makefile, `meson.build` and the amalgamation (AGENTS.md).

1. **Runtime type** (`src/core/tvec.c` and `tvec.h`; public struct in `bender.h`): kinds, construction, `length`, `kind`, `in`/`get`/`put` and `call` methods, `next`, `tostring`, the NaN rule, D2 and D3 semantics, the allocator (calloc or mmap), the finalizer, gcpressure.
   - Tests in `test/suite-tvec.ben`: every kind's range, rounding, NaN and error behaviour; u64 above 2^53; out of bounds; iteration.
   - A C test proving that the payload is never scanned: major-collection time is n-independent, and 100M lazily zeroed elements give low RSS.
   - Run under ASan.
2. **Bulk and conversions:** `fill`, `copy`, `slice`, `clone`, `resize`, `->array`, `from-bytes`, `bytes`, `bits`, `get64`, `deep=`/`equal?`, printing, and the user doc `docs/tvec.md`.
3. **Marshal:** round-trip tests, AOT image constants, the `ev/thread` copy path, and the rejection above 2 GiB.
4. **FFI:** the `bender_ffi_getpointer` special case, `tvec/pointer`, `tvec/wrap-pointer` (sandbox-gated), and libc `memcpy`/`qsort` tests. A **separate, independent fix commit** applies the §2.4 NaN rule to `ffi/read :double/:float`.
5. **GC accounting:** live, quarantined and mmap byte counters, the quarantine byte cap, GC statistics, and GC stress (minor, major, scoped, proc) under the existing suites.
6. **VM inline fast paths** (`vm_tvec.h` hooks in the existing opcodes). Differential tests run against a force-slow switch, with error message and PC parity checks.
7. **Dedicated opcodes** `JOP_TVEC_GET/PUT` with funopts, asm and disassembly names, and bytecode-types facts. Tests for marshalled-bytecode compatibility and disassembly.
8. **Tier-B executor lowering** (`tools/loop-executor-tvec.ben`, `bender_native_tvec_put_fast`), behind `BENDER_NATIVE_TVEC=1`. Native differential, forced-quantum, GC and alias suites, run under `make NATIVE_EXECUTORS=1`.
9. **Region v1** (`tools/native-tvec-loop.ben`): innermost single-backedge loops, hoisted bounds, strip-mined exact polls, materialization. Opt-in. Forced-deopt at every guard and poll, tiny quantum, sanitizers. Strong-tier independent review.
10. **Hint vocabulary** (`:f64vec`, `:u8vec`, ... as entry-guarded `:hint` params) for the planner, with Tier-A guards that fail closed.
11. **Benchmark ports** (`*-tvec.ben` beside the originals, the same oracles, new arms in `compare-languages.py`, a results doc), plus the three typed-only workloads.
12. **Region v2 and v3** (nested loops; known pure-kernel calls), each with its own review.
13. **Shared read-only vectors**, then **views**. Mutable shared vectors only if D5 is decided.

### Decision points for the user

- **D1 — Names:** module `tvec/`, the kind keywords (§2.2), and whether to add Clojure-style sugar such as `f64vec` or `double-array`.
- **D2 — Reading a u64/s64 element above 2^53:** recommended option C (raise, with `tvec/get64` for full range); alternatives A and B in §3.
- **D3 — Integer stores out of range or fractional:** raise (recommended, SBCL safety 1) or wrap (the buffer precedent).
- **D4 — Views:** whether to include them, and whether marshal copies the window (recommended) or preserves aliasing.
- **D5 — Sharing:** copy by default plus read-only `tvec/share` (recommended), and whether mutable shared vectors come later.
- **D6a — Generalize native region lowering for typed-vector loops** (§5.3; default-off, strong review). No Phase C/D reopening is needed.
- **D6b — Division inside regions:** lift the existing native-division NO-GO through its restoration design. This gates the nbody figures and part of the spectralnorm figures.
- **D7 — Reopen Phase C/D** for raw values across GC points, a typed ABI, or raw u64 locals: recommended **not now**; reassess after commit 9's measurements.
- **D8 — Accept strip-mined polls:** exact quantum, asynchronous interrupt observation delayed by at most K = 4096 iterations.
- **D9 — mmap threshold and platform policy** (iOS, Switch fallback).
- **D10 — Fixed size only** (recommended); no growable typed vectors.
