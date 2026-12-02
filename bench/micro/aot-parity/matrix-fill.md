# Explicit matrix fill experiment

The AI-authored transform `fill.py` exports `transform(source: str) -> str`.
It changes only the two fill loops in `buffer-rand!` and `randmatmul` in
canonical or row-offset `perf.ben`. The source must opt in; the canonical
workload, BLAS call, and VM/compiler defaults are unchanged.

- `buffer/push-rng-float64 buf rng n` appends the native-endian bytes of `n`
  consecutive `bender_rng_double` draws, exactly as a scalar loop of
  `math/rng-uniform` and `buffer/push-float64` with `:native` would.
- `buffer/push-zero-float64 buf n` appends `n` native binary64 positive zeros.
  This includes overwriting any stale bytes past the buffer's logical end.

Both calls require a growable buffer with enough remaining capacity. Both
return that same buffer. Integral counts from 0 through 4096 are supported,
including unaligned appends and an empty append at capacity. Invalid calls
change neither the buffer nor the RNG. `buffer/new` reserves space without
setting its length or zeroing the whole destination in one C call.

Each successful primitive call does at most 4096 draws or zeroes (32 KiB of
appends), without allocation, yielding, or polls inside C. The Bender loops
leave calls and back edges to the ordinary scheduler. With quanta enabled,
other runnable tasks can run before a multi-chunk fill completes; a same-VM
`ev/interrupt` is delivered at the next resume boundary. The chunk limit is
not an end-to-end time limit or a forced yield per chunk. The scalar loop and
the chunked loop need not stop after the same number of draws; a peer sharing
the RNG or buffer can therefore observe a different interleaving. With quanta
disabled the chunked loop remains cooperative and does not itself yield.

Run `make NATIVE_EXECUTORS=1 test-matrix-fill` for the AI-authored untimed
checks. These compare scalar and bulk bytes and the next RNG draw, check
atomic failures, and use a ready peer and supervisor to check interrupt
delivery and complete-chunk visibility without a wall-clock threshold.
