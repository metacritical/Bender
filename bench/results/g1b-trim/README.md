# G1b: returning arena pages to the OS

The plan is [g1-arena-implementation-plan.md](../../../docs/internals/g1-arena-implementation-plan.md) §3.
Measured on macOS arm64 (16 KiB OS pages) with the arena on
(`BENDER_GC_ARENA=1`).

## macOS trim method (G1b-4, plan §3.5)

Runner: [bench-gc-arena-trim.c](../../../test/c/bench-gc-arena-trim.c),
built with `cc -O2` and run as `bench-gc-arena-trim 1024 5 100`, at a load
average of about 5. Each method commits and touches 1 GiB, trims all of it,
re-touches it, then runs 100 trim/reuse cycles over 64 MiB trimming every
other 16 KiB unit (a fragmented heap).

| method | trim 1 GiB | footprint after trim / +5 s | resident after trim / +5 s | re-touch 1 GiB | 100 cycles | VM map entries |
|---|---|---|---|---|---|---|
| (a) `MADV_FREE_REUSABLE` + `MADV_FREE_REUSE` | 33.8 ms | 0 / 0 MiB | 415 / 16 MiB | 402.9 ms | 333.7 ms | 8 |
| (b) `MAP_FIXED` replace | 26.2 ms | 0 / 0 MiB | 0 / 0 MiB | 291.1 ms | 865.1 ms | 2056 |

The raw output is in [trim-method.txt](trim-method.txt).

### Decision: (a) `MADV_FREE_REUSABLE` is the macOS default

The plan picks (b) only if its footprint drop is immediate **and** its entry
count stays bounded after 100 cycles.

- Both methods drop `phys_footprint` immediately. That is the number
  `:os-resident` reports, and the one the kernel's memory pressure and
  Activity Monitor use. (a) gives the resident pages back lazily: 16 MiB
  were left after 5 s.
- (b) does not stay bounded. Every trimmed run becomes its own VM map entry
  (2056 after 100 fragmented cycles, against 8 for (a)), and a 64 GiB lane
  reservation can fragment much further.
- (a) cycles 2.6× faster. It re-touches about 38% slower, but only for
  units brought back from a trim, beyond the hot reserve.

`BENDER_GC_ARENA_TRIM_METHOD=fixed` selects (b). Linux always uses
`MADV_DONTNEED` and Windows `MEM_DECOMMIT`.

## RSS after a peak (suite-gc-arena-rss)

The child builds ~256 MiB of small tables, drops them and runs 2 majors.

| mode | peak resident | resident after | trimmed | hw before → after rebuild |
|---|---|---|---|---|
| trim, (a) reusable | 380 MiB | 20 MiB | 256 of 257 MiB | 257 → 257 MiB |
| trim, (b) fixed | 380 MiB | 20 MiB | 256 of 257 MiB | 257 → 257 MiB |
| `BENDER_GC_ARENA_TRIM=0` | 380 MiB | 276 MiB | 0 | 257 → 257 MiB |
