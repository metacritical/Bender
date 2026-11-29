# Typed vectors

This guide documents the AI-authored typed-vector implementation.

## Serialization and transfer

`marshal`/`unmarshal` copy typed vectors, including constants in AOT images.
Thread channels and cross-lane messages likewise copy: mutating the received
vector never mutates the sender's vector. Repeated references to the same vector
within one serialized object retain their identity in the decoded object.
No shared mutable storage or `tvec/share` API is provided.

The abstract payload is version byte 0, a kind byte (0–9 in the canonical order
below), an existing marshal int64 element count, and raw little-endian elements.
Float NaN payloads and all integer bits survive exactly; element reads still
apply the safe NaN rule. Payloads exceeding the marshal buffer's signed 32-bit
byte limit raise. Unknown versions/kinds, invalid lengths and truncated payloads
raise before allocating vector storage.
AOT's generated C image hex-encodes each byte as five source characters under
an INT32 buffer cap: practical image constants must be substantially below
INT32_MAX / 5 bytes (about 409 MiB), including all other image/source overhead.
Large constants can therefore fail image generation before the marshal limit.

A `core/tvec` is a mutable, fixed-length, GC-opaque numeric collection. Canonical
kinds are `:u8 :s8 :u16 :s16 :u32 :s32 :u64 :s64 :f32 :f64`.
`tvec/new kind length &opt fill` allocates zero-filled storage; `tvec/from kind xs`
copies an array, tuple or vector. `double-array`, `float-array`, `long-array`,
`int-array`, `short-array` and `byte-array` select f64, f32, s64, s32, s16 and s8
respectively, accepting a size with optional fill or a collection.

`tvec/kind` and `tvec/length` inspect shape. `tvec/get v i`, `(v i)` and ordinary
indexed access return numbers. For s64/u64, values outside [-2^53, 2^53] raise
rather than silently round. `tvec/get64` returns exact signed/unsigned integer
boxes for integer kinds (requires integer-type support; floats raise).
`tvec/set v i x` and indexed assignment mutate elements. Integer stores reject
fractions, non-finite numbers and out-of-range values; integer boxes are accepted.
Floating stores require numbers; f32 rounds to binary32, including overflow to
infinity. Bounds and kind errors raise, rather than wrap or resize storage.

`tvec/fill` fills an optional half-open range; `tvec/copy` copies same-kind ranges
with overlap support. `tvec/slice` copies slice-style bounds (nil defaults, -1
means length). `tvec/reverse!` and stable `tvec/sort!` mutate in place; sorting puts
NaNs last. `tvec/index-of` returns the first converted match or nil (NaN never
matches). `tvec/convert` copies to another kind using store conversion rules.
`tvec/to-array` and `tvec/to-tuple` copy using get rules. `tvec/to-buffer` and
`tvec/from-buffer` copy raw little-endian bits; input byte lengths must be a
multiple of the element size.

Printing uses `<core/tvec :f32 [0.1 2 3]>`, with exact decimal 64-bit integers and
shortest significant-digit round-trip f32 values. f64 values use the core number
formatter; both floating kinds print negative zero as `0`, consistent with core
numbers. This follows the angle-bracket
abstract-description convention (as with int/s64), not reader syntax: unlike
`@[...]` arrays and `@"..."` buffers, it does not claim to be a constructor literal.
`pp`, `%q` and `describe` truncate lengths over 160 to first/last three elements;
pp depth hides elements just as for arrays. `%m` disables length truncation.
`%j` rejects vectors, since they are not reader data.

`=` and hashing retain identity semantics, like arrays. `deep=` (and
`tvec/equal?`) compare kind, length and every numeric element, without converting
wide integers to numbers. Different kinds are unequal; signed zeros are equal;
NaN is unequal even to itself, matching numeric `deep=`. Structural comparison
also works when vectors are nested in arrays, tables, tuples or structs.
