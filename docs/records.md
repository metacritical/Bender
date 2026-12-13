# Records (`defrecord`)

This guide documents the AI-authored record implementation (design:
`docs/internals/records-design.md`).

A record is a GC-managed object with named fields stored in a fixed C layout:
a 16-byte GC header (8 bytes on 32-bit targets) followed directly by the
fields. There is no per-object metadata besides the header, so a two-field
record is 32 bytes on 64-bit builds, against 48 bytes for a two-element inline
array.

## Defining a record type

```
(defrecord Node [l r])                       # untyped fields hold any value
(defrecord MNode [hash value left right])
(defrecord Vec3 [x :f64 y :f64 z :f64])      # unboxed numeric fields
(defrecord Particle [pos :value mass :f32 id :u32])
```

The field list is a bracket tuple. Each field is a symbol, optionally
followed by a kind keyword:

- `:value` (the default): any Bender value, traced by the garbage collector.
- `:u8 :s8 :u16 :s16 :u32 :s32 :u64 :s64 :f32 :f64`: an unboxed number with
  the typed-vector conversion rules (`docs/typed-vectors.md`). Integer kinds
  reject fractions, NaN, infinities and out-of-range values; `:f32` rounds to
  nearest and overflows to infinity; NaN reads back as a safe NaN. A 64-bit
  integer field accepts `int/u64` and `int/s64` boxes, and reading one whose
  value lies outside [-2^53, 2^53] raises (printing shows its exact digits).

`defrecord` defines exactly two bindings:

- `Name`: the record type. Calling it constructs an instance from every field
  in declaration order: `(Node l r)`. The arity is checked, and every numeric
  argument is validated before anything is allocated.
- `Name?`: a predicate, true for instances of this type only.

## Using records

```
(def n (Node 1 nil))
(n :l)               # => 1
(get n :r)           # => nil
(get n :missing)     # => nil (unknown fields read as nil, like structs)
(put n :l 2)
(set (n :r) (Node 3 nil))
(let [{:l a :r b} n] ...)   # struct-style destructuring
```

- Every field is mutable. Putting an unknown field, or a value a numeric field
  cannot hold, is an error. `in` on an unknown field raises, as for other
  abstract types.
- `(:l n)` is a method call, as for tables and structs: it calls the value
  of field `:l` with `n` as its argument. Use `(n :l)` or `(get n :l)` to read
  a field.
- `keys`, `values`, `pairs`, `eachp`, `length` and `next` iterate the field
  names in declaration order.
- `=`, `hash` and table keys use identity, like arrays and tables. `deep=`
  compares two records of the same type field by field: integer fields by
  exact value (64-bit fields too), float fields as numbers (NaN fields are
  unequal, signed zeros are equal), `:value` fields with `deep=`.
  `(record/numeric= x y)` is the numeric half of that comparison.
- `(type n)` is `:Node`. `record?` is true for any record; `abstract?` is also
  true, because records are abstract values.
- `(record/type n)` returns the type object (`Node`); `(record/fields x)` and
  `(record/kinds x)` reflect over a record or a type.

## Printing

- `print`, `string` and `describe` show one level,
  `<Node :l 1 :r <Node 0x...>>`: nested records and containers print as their
  address, so printing a deep tree never recurses.
- `pp` and the pretty formats (`%p`, `%q`, `%m`) print records struct-like,
  `<Node :l 1 :r <Node :l 3 :r nil>>`, with the usual depth limit (`...`),
  line wrapping and cycle detection.
- A type object prints as `<core/record-type Vec3 [x :f64 y :f64 z :f64]>`.

## Type identity

A record type is identified by its module (the file being compiled, from
`*current-file*`; empty at the REPL), its name, its field names and their
kinds. Consequences:

- Re-evaluating an identical `defrecord` (a REPL reload, re-running a file,
  loading an image, another lane) yields the same type; existing instances
  keep satisfying `Name?`.
- Changing the fields makes a new type. Old instances keep their old type and
  fields.
- Two modules that each define a `Point` get two distinct types, even with the
  same fields. Both still report `(type p)` as `:Point`.

Type objects are canonical within a VM, so they compare with `=`. They
belong to the VM, not to the fiber that first asked for one, so strict
(isolated) procs can define, use and marshal record types freely.
Names that would impersonate a built-in type are refused: the core value
type names (`array`, `table`, `number`, ...) and anything under `core/`. A process
supports up to 65,535 record types; a record has at most 1,024 fields and a
payload of at most 65,528 bytes.

## Serialization and transfer

`marshal`/`unmarshal` copy records, including constants in AOT images.
Thread channels, `ev/thread` arguments and cross-lane messages likewise copy:
mutating the received record never mutates the sender's. Repeated references
to one record within a serialized object keep their identity, and cycles
survive.

A record travels as an abstract named `core/record`: version byte 0, its type
object, then each field in declaration order (`:value` fields as marshalled
values, numeric fields as raw little-endian bytes, so NaN payloads and all
integer bits survive). The type object (`core/record-type`) travels by its
structural key (module, name, field names and kinds) and is interned again
when it is read, so an image or a message from another lane yields this VM's
canonical type object. Decoding validates the key as untrusted input (field
names, kinds, duplicates, limits) and raises on truncated or invalid data.
Marshal data can create at most 16,384 new record types per process, and
never the last 4,096 ids, so hostile input cannot stop `defrecord` from
working.
As with other values, very deep nesting (a chain of a few thousand records)
exceeds the marshal recursion limit.

## Memory and garbage collection

Records live in the GC heap like arrays and tables. Records up to 512 bytes
(header included) use the slab size classes; larger ones use the large-object
path. Every `:value` store into an existing record goes through the
generational write barrier; numeric stores never do. Records are mutable, so
messages between procs and lanes always copy them.

## Performance

Field reads and writes with a keyword written at the access site take a
fast path in the interpreter: `(n :l)`, `(get n :l)`, `(in n :l)` and
`(put n :l v)` (also `(set (n :l) v)`). The field is found through a small
perfect hash built when the type is defined, then loaded or stored with the
same conversion rules as everywhere else. Unknown fields, rejected numeric
stores and 64-bit reads past 2^53 fall back to the ordinary path, so results
and error messages are the same either way.

In `--native` images, loops that read or write record fields stay in native
code (`bender_record_native_get`/`put`, the same code as the interpreter's
fast path). This is automatic for programs that define records; it needs no
flag or hint. A loop that meets a non-record value at a field access returns
to the interpreter for that access.

Numeric fields are still boxed on every read: unboxed record slots in
native numeric kernels are planned (records design, step 9).


## Benchmark record variants (Goose #2 step 10)

AI-authored `<name>-records.ben` variants sit beside the existing sources in
`bench/micro/extended/{binarytrees,merkletrees,lru,nbody}/bender/`. The existing
files are unchanged. Outputs are byte-identical to `expected/` at check and
bench sizes (nbody included). They are not in `manifest.json` (the panel's Bender
variants are keyed by configuration, not source file); run
`bench/micro/extended/records-compare.sh REPO_ROOT [check|bench]`.

Instructions retired (bench size, single thread, `--native --no-auto-pgo --no-jit`
AOT vs plain interpreter) and max RSS, one run each:

| bench | mode | current insns | records insns | records/current | RSS cur -> rec (MB) |
|---|---|---|---|---|---|
| binarytrees 16 | native | 24.91G | 24.08G | 0.967 | 118.8 -> 84.2 |
| binarytrees 16 | interp | 22.45G | 21.76G | 0.969 | 118.0 -> 84.9 |
| merkletrees 16 | native | 27.57G | 37.59G | 1.364 | 151.3 -> 96.7 |
| merkletrees 16 | interp | 25.06G | 34.38G | 1.372 | 154.6 -> 98.7 |
| lru 1000 1e7 | native | 98.27G | 102.03G | 1.038 | 33.9 -> 26.9 |
| lru 1000 1e7 | interp | 93.88G | 96.45G | 1.027 | 33.1 -> 27.4 |
| nbody 8e6 | native | 27.47G | 357.47G | 13.0 | 11.3 -> 11.6 |
| nbody 8e6 | interp | 273.21G | 415.70G | 1.52 | 12.0 -> 12.0 |

Native skip reasons for the record variants (`BENDER_EXEC_DEBUG=1`): record
parameters are "not in the ABI set: unknown" (`item-check`, `cal-hash`,
`get-hash`, `make-lru`, `unlink`, `push-back`); record-returning functions have
"return type not proven" (`bottom-up-tree`, `make-tree`); loops report
"requires resumable VM quantum polls" (`main`, `check`, and all of nbody's
`offset-momentum`, `advance`, `energy`). The record nbody therefore loses the
array/`:hint` kernelised `advance` (27G native) and runs as VM bytecode in the
native executor (357G). Memory drops 20-35% for the tree benchmarks.
