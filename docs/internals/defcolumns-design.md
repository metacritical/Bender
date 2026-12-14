# Design: `defcolumns`, struct-of-arrays column sets (Goose #3, packed columns)

AI-authored design (agent-generated, 2026-12-14). Status: proposal for owner and strong-tier review; nothing here is built. API shape approved by the user on 2026-12-12: `defcolumns` with a builder, `push!` and `freeze`; numeric columns are typed vectors (tvec); string columns are one byte buffer plus `u32` offsets. Goose #8 Form B (index pools) is folded in as a library feature (section 8; background in `goose-narrow-index-links-design.md`, section 3).

## 1. What exists today

On master (checked 51b986ae8):

- tvec (`src/core/tvec*.h`, `docs/typed-vectors.md`): fixed-length unboxed numeric vectors of `u8..u64`, `s8..s64`, `f32`, `f64`. External storage (`BenderTVec{data,length,kind,block}`), store/load rules in `num_kind.h`, `tvec_store.h`, `tvec_load.h`; native loop strips already read and write tvec receivers (`tools/native-loop-strip-typed.ben`, `-array.ben`, `loop-executor-tvec.ben`).
- `defrecord` (`docs/records.md`, `docs/internals/records-design.md`, `src/core/record*.c`, macro at `src/boot/boot.ben:3250`): array-of-structs. A record is one GC object with unboxed numeric fields and a pointer map for `:value` fields. Field access has VM fast paths (`record_fast.h`) and a native-loop path (`tools/loop-executor-record.ben`).
- Packed columns are **not** a feature. Only the measurement exists. The prior Goose session's experiment (parked, read-only: branch `experiment/goose-memory-phase5` @ `15ffa1af4`, `bench/micro/aot-parity/feature-batches/`) packed 32,000 records into `:f64`/`:u8` tvecs, two `:u32` offset/length tvecs and one label buffer, all as explicit user code. VM-only results from that work (AI-authored):
  - compute time 28.63 ms to 16.81 ms (about 41% less); end-to-end only 7.9% faster when the columns were *copied from records* (copy 3.03 ms, extra result materialisation 4.63 ms), and peak RSS was higher in that arm.
  - building columns *directly* (no source records) was faster end to end and lower in peak RSS (the 31% faster / 19% less RSS figure; one workload, bounded VM experiment).
  - Consequence for this design: the builder must be the primary construction path and `records->columns` is a convenience that is documented as costing a copy and a transient 2x footprint.
- `docs/internals/goose-memory-status.md` records the gap: no managed fixed-layout array, no packed string column, no validated index handles. The library must own its bytes and define bounds, encoding and offset overflow. This document does that.

## 2. Surface API

Idiomatic Clojure-style Bender. `defcolumns` is a macro in a new library module (section 9) and defines two bindings, like `defrecord`:

```bender
(defcolumns Particles [x :f64 y :f64 mass :f32 id :u32 name :string])
```

| Binding | Meaning |
|---|---|
| `Particles` | the column-set type; calling `(Particles n)` is shorthand for `(builder Particles n)` |
| `Particles?` | predicate (true for builders and frozen sets) |

Field kinds: any tvec kind keyword (`:u8 :s8 :u16 :s16 :u32 :s32 :u64 :s64 :f32 :f64`), `:string`, and `:link` (section 8). There is no `:value` kind in v1: a boxed-value column is just an array, which loses the point. Duplicate names, unknown kinds and zero fields raise at macro expansion: `defcolumns Particles: unknown kind :f65 for field x`.

### Build, push, freeze

```bender
(def b (columns/builder Particles 1000))          # capacity hint; growable
(columns/push! b 0.0 1.5 2.0 7 "sun")             # positional, all fields required
(columns/push! b {:x 1.0 :y 2.0 :mass 1 :id 8 :name "earth"})   # map form
(def ps (columns/freeze b))                       # b is dead after freeze
```

```bender
(defn make-particles [n]
  (let [b (columns/builder Particles n)]
    (doseq [i (range n)]
      (columns/push! b (* 0.5 i) (* 0.25 i) 1 i (string "p" i)))
    (columns/freeze b)))
```

- `push!` returns the builder; `(columns/push-all! b rows)` takes a sequence of tuples/maps/records.
- Capacity doubles on overflow (new tvec, `tvec/copy`, old one garbage). With a correct capacity hint `freeze` is zero-copy; otherwise it trims once with `tvec/slice` so every column has exactly `count` elements (callers and native strips can rely on `(length column) = rows`).
- A builder is single-owner and mutable; a frozen set is a different object, so no flag test sits on hot paths.

### Frozen sets: access

```bender
(columns/count ps)                 # rows; also (length ps)
(ps :x)                            # the :f64 tvec itself (no copy), same as (columns/column ps :x)
((ps :x) 3)                        # element
(columns/row ps 3)                 # => {:x .. :y .. :mass .. :id .. :name ".."} (new table)
(columns/get ps 3 :name)           # one cell; string cells are sliced out as new strings
(columns/name-bytes ps :name 3)    # [start end] byte span, no allocation of the string
```

`(ps :field)` mirrors record field access (`(n :l)`), so existing keyword-lookup style works.

### Iteration

```bender
(doseq [i (columns/indices ps)]               # lazy range over rows
  (tvec/set (ps :x) i (+ ((ps :x) i) (* dt ((ps :vx) i)))))

(reduce + 0.0 (ps :mass))                      # a column is a tvec: ordinary reduce works
(->> (columns/indices ps) (filter #(> ((ps :x) %) 0.0)) (map #((ps :id) %)))
(columns/each-row ps (fn [i x y] ...) [:x :y])   # callback over chosen columns, no table per row
```

Hot loops should read columns into locals once (`(let [xs (ps :x) ys (ps :y)] ...)`) so the native strip planner sees tvec receivers (section 7).

### Mutation after freeze

Numeric elements stay updatable in place (`tvec/set`, indexed assignment, native strips): the main use is simulation state. What freeze fixes is **structure**: row count, set of columns, and all string columns. There is no `push!`/`pop!` on a frozen set and no `put` on string cells. Updating a string means building a new set (or `columns/with-string` producing a new buffer; open question 3).

### Slicing, sort, filter

All of these return new objects; none aliases the source (views are out of scope; `scoped-borrow-experiments.md` gates any later view design).

```bender
(columns/slice ps 10 20)                      # new set, rows [10,20) (copies)
(columns/take-rows ps idx)                    # gather by a :u32 tvec of row indices
(columns/where ps :x pos?)                    # :u32 index tvec of matching rows
(columns/filter ps #(pos? ((%1 :x) %2)))      # sugar: (take-rows ps (where ...)) for a row predicate
(columns/sort-index ps :x)                    # stable :u32 index tvec; NaN last (as tvec/sort!)
(columns/sort-by ps :x)                       # (take-rows ps (sort-index ps :x))
```

Index vectors are the primary currency: they compose (`sort-index`, then `where` on the sorted view) with no row materialisation, and gather is one typed pass per column.

### Records interop

```bender
(defrecord Particle [x :f64 y :f64 mass :f32 id :u32 name :value])
(columns/row->record ps 3 Particle)            # fields matched by name; kinds checked
(columns/->records ps Particle)                # array of records (copy)
(columns/records->columns Particles recs)      # builder-based: one pass, one allocation per column
(columns/push! b rec)                          # a record of matching field names is accepted as a row
```

Matching is by field name; kinds must agree numerically (a `:u32` column accepts an `:f64` record field only if the conversion is exact, using the `num_kind.h` rules, otherwise the `push!` error below). Documented cost: `records->columns` holds both representations until the source is dropped; prefer the builder when generating data (section 1).

### Printing

`print` shows one level: `<Particles 1000 rows [x :f64 y :f64 mass :f32 id :u32 name :string]>`; `pp` shows the first 8 rows in table form with a `... N more` trailer. A builder prints as `<Particles/builder 37/1000 rows>`. A type prints as `<core/columns-type Particles [...]>` (mirrors the record type print).

## 3. Semantics and errors

- **Kinds.** Stores reuse `num_kind_store` (`src/core/num_kind.h`) verbatim: integer kinds reject non-integers and out-of-range values; `:f32` rounds with the existing overflow rule; `:u64`/`:s64` accept the abstract 64-bit integer types and read back through `tvec/get64`; `:link` is `:u32` plus a bounds rule. The macro never re-implements conversion. `push!` maps the status code to a word:

  | Status | Message |
  |---|---|
  | arity | `columns/push!: Particles expects 5 values (x y mass id name), got 4` |
  | `EXPECTED_NUMBER` | `columns/push!: field x (:f64) expects a number, got "a"` |
  | `EXPECTED_EXACT_INTEGER` | `columns/push!: field id (:u32) expects an exact integer, got 1.5` |
  | `OUT_OF_RANGE` | `columns/push!: field id (:u32) value -1 is out of range [0, 4294967295]` |
  | map key missing / extra | `columns/push!: missing field mass` / `unknown field z` |
  | frozen/used builder | `columns/push!: builder was frozen` |

  Errors name the field and row (`row 37`) and leave the builder unchanged: all columns are validated before any is written (stores go into the next slot, and the count bumps last), so a failed `push!` cannot leave columns of unequal length.
- **nil.** Rejected everywhere in v1 (numeric kinds reject it through `EXPECTED_NUMBER`; `:string` says `expects a string, got nil`). Nullable columns are open question 2. This avoids a validity bitmap in v1 and keeps columns pointer-free and strip-friendly.
- **Strings.** Accepts Bender strings and buffers (bytes, no re-encoding; UTF-8 and embedded NULs preserved, as in the feature-batches test). Total bytes must stay below 2^32 - 1: `columns/push!: field name: string data would exceed 4 GiB`; the builder checks before appending, so nothing is partly written.
- **Bounds.** `(columns/row ps i)` / `(columns/get ps i f)` raise `index 5 out of range for 3 rows` (negative indices are not supported, matching tvec `in`). `slice` uses tvec slice bounds (nil defaults, -1 means length); `take-rows` validates every index before gathering. Column element access keeps tvec's own errors and fast paths.
- **Equality.** `=` compares kind, names and every element like `tvec/equal?` plus byte-wise string columns; a builder never equals a frozen set. Hash and `deep-not=` follow records (type id plus content).
- **Thread/lanes.** A frozen set is transferable by marshal (section 6); no sharing of live storage (the tvec rule "no shared mutable storage" applies per column).

## 4. Representation and GC

A column set is **a record** (reusing `defrecord`, `src/core/record*.c` and `gc_record.c`), generated by the macro, not a new C object type:

```bender
(defrecord Particles/set [n :u64                # row count
                          x :value y :value mass :value id :value   # tvecs
                          name-bytes :value name-off :value])        # buffer + u32 tvec (n+1)
```

- Why a record: one GC object per set with the existing pointer map (exactly the `:value` fields are traced), existing typed write-barrier entries, marshal, `deep-not=`, print and native record reads (`bender_record_native_get`). No new memory type and no GC change. A builder is the same shape plus `cap`, `bytes-len` and a state byte.
- **Numeric column.** One `tvec` of the declared kind: external storage, accounted as external pressure like any tvec; the elements are never traced. `n` columns cost `n` tvec objects plus the set, constant in the row count; GC marking of a set is O(columns), not O(rows).
- **String column.** One `buffer` holding all bytes (read-only by convention after freeze) and one `:u32` tvec of `n+1` offsets; string `i` is bytes `[off[i], off[i+1])`. The explicit end offset replaces the lengths vector used in the experiment (4 bytes/row less, and `slice` needs no length fix-ups). Cell read `(columns/get ps i :name)` allocates one string; `name-bytes` allocates nothing.
- **Write barriers (G1 Step 5 typed entries).** The only heap references stored into a set are its column objects. They are stored when the builder is created and when a column is grown (`tvec` reallocation replaces the field); both go through the record store path that Step 5.1 audited and routes to the typed barrier entries (`docs/internals/gc-generational-step5-design.md`). After `freeze` there are no reference stores at all: element writes into tvec storage are raw numeric stores with no barrier (a tvec holds no references), which is the reason numeric update stays cheap under generational minors. A builder that is old when a younger tvec is stored into it hits the normal OLD-container remembered-log path; that is correct by construction and needs a stress test (section 10), not new code. The builder's grow step must store the replacement column **before** dropping its own reference to the old one.
- **Footprint.** Live payload is `sum(kind bytes) * n` plus `4*(n+1)` and string bytes, plus about 3 headers per column; compare 811,224 logical bytes in the feature-batches arm against roughly `32,000 x 56 B` for per-row tables.

## 5. Why not a new C type

A dedicated `BENDER_MEMORY_COLUMNS` type would only save two indirections (set to column) and the per-column header. It would add a GC memory type (ordering is load-bearing, see `records-design.md` item 7), another marshal path and barrier switch case. Revisit only if the measurement (section 11) shows the record indirection costs at least 3% in a hot loop; the record read is loop-invariant and hoistable, so we do not expect it to.

## 6. Marshal and lanes

- A frozen set marshals as a record: its columns are `:value` fields holding tvecs (`tvec_marshal.h`, already tested by `test/suite-tvec-marshal.ben`) and a buffer. Numeric columns copy as raw little-endian blocks; the offsets tvec marshals the same way. The record marshal path (`record_marshal.c`) re-validates field kinds on load; the new check is **cross-field**: on unmarshal, verify all columns have `n` elements (`n+1` for offsets), offsets are monotone and `off[n] = (length name-bytes)`. A set failing the check raises `columns: corrupt marshalled set (name offsets)`; a mutant test corrupts each invariant (section 10).
- Type identity follows records: module + name + fields + kinds, interned, so a re-evaluated identical `defcolumns` and a lane receive the same type.
- Builders do not marshal (`cannot marshal an unfrozen columns builder`).
- AOT images: the macro expands to a record definition plus plain functions, so images need no new support beyond what `defrecord` already has in AOT.

## 7. Native tier integration points (no codegen design here)

Columns are tvecs read through a hoistable record field, so the existing machinery applies; this section only lists where the seams are.

1. **Receiver discovery.** `(ps :x)` is a record field read yielding a tvec. `tools/loop-executor-record.ben` already routes `GET` on record receivers through `bender_record_native_get`. The stage-5 integration is to let the strip planner (`tools/native-loop-strip-plan.ben`, `native-loop-strip-recv.ben`) treat a loop-invariant record read of a `:value` field from a frozen set as defining a receiver slot of the field's column kind, by consulting the type descriptor: the kind of each column is statically known from the `defcolumns` declaration, so `tools/native-typed-arrays.ben` can type the slot as `core/tvec` of that kind and reuse `native-loop-strip-typed.ben`/`-array.ben` unchanged.
2. **Hoisting legality.** A frozen set's column fields never change after construction (section 4), which is the invariant the planner needs to hoist the field read and the tvec data pointer out of the strip. For a builder this does not hold (grow replaces columns); builders are never strip receivers.
3. **Bounds.** Row count `n` and column lengths are equal by construction; `tools/native-loop-strip-bounds.ben` can use `n` as the range fact for every column of the set (one fact, many receivers). That requires the planner to see `(columns/count ps)` as the loop bound; sugar `(columns/indices ps)` should lower to `(range (columns/count ps))` in `loop-executor-plan.ben`.
4. **String columns** are not strip receivers (buffers are not tvecs); loops over them stay in the VM or use `name-bytes` spans.
5. **Native tvec runtime** (`tvec_native.h`, `bender_tvec_native_get/put/length`) is unchanged.

## 8. Index pools (Goose #8 Form B)

A pool is a column set whose `:link` columns point into the same set; background and measurements are in `goose-narrow-index-links-design.md` section 3. API consequences, as a library feature:

```bender
(defcolumns Tree [l :link r :link])             # row 0 is the reserved nil row
(def pool (columns/pool Tree 1000))             # a builder that is never frozen: grow-only
(def leaf (columns/alloc! pool 0 0))            # => row index (u32); 0 is nil
(def root (columns/alloc! pool leaf leaf))
((pool :l) root)                                # => leaf
(columns/link-ok? pool root)                    # validity of an index
```

- `:link` is `:u32`; every `alloc!` and `tvec/set` into a link column through the library checks `0 <= v <= count`; raw `tvec/set` on the column is the user's responsibility (documented; a debug build can sweep with `columns/verify`, which checks all links).
- Rows are never freed individually: the pool lives and dies as one GC object (O(columns) marking, not O(nodes)). Stale handles cannot exist because indices are never reused; this is the "no-reuse contract" from `goose-memory-status.md`. A `columns/clear!` resets the count only if the caller asserts no live handles.
- A pool differs from a builder only by staying growable with readable columns; `freeze` of a pool is allowed (it then becomes an ordinary set whose links are validated once).
- Not for the binary-trees panel rows (rules forbid custom pools). A merkle/lru pool panel variant needs the owner's decision (open question 4).
- Depends on the base feature; if `defcolumns` is not built, Form B waits.

## 9. Implementation plan (staged commits)

All new files are at most 500 lines. `boot.ben` (8,545 lines) is oversized and must not grow beyond a one-line import hook; the code lives in a library module, `lib/bender/columns.ben`, split into `lib/bender/columns/*.ben` if it passes 500 lines. It is wired into the existing install lists (`Makefile` near the `lib/bender/thread.ben` install line, `meson.build`, amalgamation). Default-on: the module is imported by name (`(import bender/columns :as columns)`) and `defcolumns` is also exported to the prelude once stage 3 lands. No env flags.

| Stage | Content | Gate |
|---|---|---|
| 0 | docs: this file; extend `records.md` / `typed-vectors.md` with cross-links (docs only) | review |
| 1 | `lib/bender/columns.ben`: macro layout engine (kind validation, name checks, generating the record type), builder, `push!`, `freeze`, `count`, `column`, errors. Pure Bender over `defrecord`, `tvec/*`, `buffer/*`; no C. `test/suite-columns.ben` for error messages, nil, 4 GiB guard (simulated by a lowered limit hook in tests only), builder atomicity | `make test < /dev/null`; no C change, so benchmarks must be bit-identical on instructions (a no-op check) |
| 2 | access and iteration: `row`, `get`, `name-bytes`, `indices`, `each-row`, `=`, print/pp via the existing hooks, `slice`, `take-rows`, `where`, `sort-index`, `sort-by`, `filter` | `suite-columns` plus `test/suite-record*.ben` unchanged |
| 3 | records interop (`row->record`, `->records`, `records->columns`, `push!` from a record); marshal validation and the lane test (`suite-columns-marshal.ben`); prelude export; docs `docs/columns.md` | marshal mutants; `make test-callgraph-golden` explained; AOT image round trip |
| 4 | GC stress `test/suite-columns-gc.ben`: young/old builder under forced minors with G1 Step 5 verifiers (V1/V2) on, column growth during minors, `gcstats` mark counts constant in rows | verifier builds, `-DBENDER_GC_ALLOC_VERIFY` |
| 5 | native integration (`tools/loop-executor-record.ben`, `native-loop-strip-plan.ben`, `native-typed-arrays.ben`, `native-loop-strip-bounds.ben`), only if the stage-1 measurement says the VM version is not already within 3% of the raw-tvec SoA program | native suites, the A/B in section 11, VM-bit-exact outputs |
| 6 | index pools (`:link`, `pool`, `alloc!`, `verify`) and a pool example; no panel use | tests including link-range mutants |

Each stage is a separate scoped commit on its own task branch; the strong tier reviews stages 4 and 5 (GC/barriers and native codegen), the mid tier the rest.

## 10. Tests

- `suite-columns.ben`: every error message in section 3; per-kind store bounds (copy the table from `suite-tvec.ben`); nil everywhere; empty set; zero rows; one row; capacity hint 0, exact, too small, too large (freeze is zero-copy only for exact); duplicate and unknown fields at expansion; map-form vs positional; atomic failed `push!` (counts and every column length unchanged after a rejected value in the last field).
- Strings: empty string, UTF-8, embedded NUL, 1 MiB value, the 4 GiB guard via the test hook, offset monotonicity after `slice`/`take-rows`/`sort-by`.
- Equivalence: a randomised oracle compares every set operation against the same operation on an array of tables (a reference implementation in the test file, agent-written).
- Marshal: round trip; mutants corrupting `n`, a column length, an offsets entry; builders refuse.
- GC: stage 4 above; plus a test that a frozen set of 1e6 rows has the same `gcstats` marked-object count as one of 10 rows.
- Native: the stage-5 strip must produce bit-identical output to the VM for the section 11 programs at check size.

## 11. Measurement plan and kill criterion

Extend the benchmarks next to the existing variants (follow `bench/micro/extended/records-compare.sh`, which currently runs array and record variants):

1. `bench/micro/extended/nbody/bender/nbody-columns.ben`: the same algorithm and output as `nbody.ben` (array) and `nbody-records.ben`, bodies held as `defcolumns Bodies [x :f64 y :f64 z :f64 vx :f64 vy :f64 vz :f64 mass :f64]` read into locals once per call. Output hash must equal the other two at check size. Built through the builder, not a conversion.
2. `bench/micro/extended/feature-batches-columns.ben`: the string-column workload ported from the parked experiment (value, gain, label), with the **direct builder** arm and a `records->columns` arm, against records. This is the RSS-sensitive row.
3. Protocol per the standing rules: VM and `--native` AOT (`--no-auto-pgo`, `BENDER_NO_PROFILE=1`), instructions retired from `/usr/bin/time -l` and peak RSS for the extended programs; ratios per row against the array, record and raw-tvec-SoA versions of each program. The raw-tvec SoA program (`bench/benchmarksgame/nbody-tvec.ben`) is the zero-overhead floor: the library must not cost more than 3% above it.
4. Gate: the default build must not change instructions on any existing row (the library is not loaded unless imported; stages 1-4 are library only).

**Kill criterion.** Stop (keep tvec SoA as the documented idiom, and drop Form B with it) if, at stage 2 completion:

- nbody-columns is more than 3% worse than the raw-tvec SoA nbody-tvec by instructions in VM, or does not beat nbody-records by instructions in VM; or
- the direct-builder feature-batches arm is not at least 10% better than records on end-to-end instructions **and** at parity or better on peak RSS (the earlier session saw 31% faster / 19% less RSS); or
- a frozen set's `push!` cost per row is more than 2.5x a hand-written `tvec/set` plus count increment in the same loop (library overhead too high to build on).

Stage 5 (native) additionally dies if native nbody-columns is not within 3% of native nbody-tvec by instructions, since native strips for tvec receivers already exist and the integration would not be earning anything.

## 12. Open questions

1. **Freeze semantics for numerics.** The design keeps numeric elements updatable after freeze (needed by simulations) and freezes structure and strings only. Does the owner want a stricter `(columns/freeze b :readonly)` that returns an immutable view? That needs a tvec read-only flag (C change) and is deferred.
2. **Nullable columns.** v1 rejects nil. Options: a validity bitmap column, or a sentinel for floats (NaN) and none for integers. Leave until a user workload needs it.
3. **String updates.** v1 offers no in-place string edit; `columns/with-string` (copy the buffer) is proposed. Alternative: allow same-length overwrite. Which?
4. **Pool panel use.** May merkletrees or lru panel variants use pools (`goose-narrow-index-links-design.md` open question 2)?
5. **Namespacing.** `columns/` functions (proposed, mirrors `tvec/`, `buffer/`) versus unprefixed Clojure-like names exported by the prelude (`push!`, `freeze`) that would collide with future collection protocols.
6. **Capacity growth factor.** 2x doubling is assumed; the old column becomes garbage, so a young builder under heavy growth doubles transient external memory. Whether to grow by 1.5x is a measurement, not a design point.
7. **Offsets width.** `u32` offsets cap a string column at 4 GiB; an optional `:string64` is possible later without changing the API.
