# Fiber value stacks: windows and the parked shrink

AI-authored note for the agent-implemented completion of G2 ("value stacks
carved from zone K", item 6 / §1.2 of
[goose-derived-design.md](goose-derived-design.md)). The user directed the
work; the design came from that document. Base: master `31703a613`.

## What already existed (G1c)

[G1c](g1c-lane-pages.md) pools small value stacks: classes of 32, 64, 128 and
256 slots (256 B to 2 KiB) carved from 16 KiB lane-page runs
(`src/core/gc_stack.c`), with growth by copy into the next class. Above
2 KiB, stacks used `malloc`/`realloc`, and no stack ever got smaller.

## What this adds

1. **Large tier: 1 MiB windows** (`src/core/gc_stack_window.c`,
   `gc_stack_window.h`). A stack that outgrows 2 KiB moves once into a
   fixed 1 MiB window of reserved address space. Growth inside the window
   raises the usable size with no copy, so the stack address is stable.
   Windows come from 64 MiB chunks reserved on demand (at most 256 chunks,
   16 GiB of address space, per VM). There is one mapping per chunk, never one
   per fiber. A stack beyond 1 MiB, or any stack once the reservation is
   refused or exhausted, uses `malloc` as before.
2. **Shrink while parked** (`src/core/gc_stack_shrink.c`). At the end of
   every major collection, after the sweep, each census fiber is checked. A
   fiber qualifies when it is parked (status `PENDING` or `USER0`-`USER9`),
   has `suspend_mode == 0` (it returned to its trampoline, so no C frame
   holds a pointer into its stack), is not the running fiber, and has a
   capacity above 4 × max(stacktop, 32). Its stack is resized to the next
   power of two at or above 2 × stacktop (at least 32 slots). That target is
   a pooled class when it is 256 slots or fewer. Otherwise the stack stays in
   its window, at the same address, and the pages above the new size go back
   to the OS.
3. **Release.** A freed window keeps up to 64 KiB resident for quick reuse
   and gives the rest back at once. The next major gives back the head too.

OS methods match the slab arena (`arena.c`). On POSIX, a chunk is one
`PROT_READ|PROT_WRITE`, `MAP_NORESERVE` mapping and pages become resident on
first touch. Linux trims with `MADV_DONTNEED`. macOS uses
`MADV_FREE_REUSABLE`, then `MADV_FREE_REUSE` before reuse. On Windows a chunk
is `MEM_RESERVE`, a window commits as it grows and `MEM_DECOMMIT`s on trim.

## Why moving a parked stack is safe

- Only `[0, stacktop)` is live. GC marking, marshal and `debug/stack` read
  nothing beyond it. Every reference into the stack is an index (`frame`,
  `stackstart`, an environment's offset), exactly as for growth, which
  already moves stacks.
- `suspend_mode == 0` excludes swap-suspended fibers, whose frozen C frames
  (a cfunction `argv`, a native executor, a peg `cmt` callback) may hold
  interior pointers. The running fiber and its resume chain are `ALIVE`.
  `NEW`, `DEBUG`, `DEAD` and `ERROR` fibers are skipped.
- Collections run only at VM and native safepoints, the inbox drain and
  explicit collects. None of these happens inside a C helper that indexes
  another fiber's stack, so no such helper can see the move.
- The resize reuses the growth path (pool class or window or `malloc`), so
  allocation handles, HEAP_VERIFY's audit and ASan poisoning stay consistent.
  The audit now also checks every live window against exactly one census
  fiber (`data == base`, capacity within the usable size), and that free
  windows are not live.
- No new GC allocation, collection or yield happens on these paths.

## Switches

All of this is default-on. `BENDER_LANE_PAGES=0`, the existing per-VM G1c
switch, turns off the pooled classes and windows; stacks then use
`malloc`/`realloc` as before G1c. The shrink still runs, as a `realloc`
down. Compile-time switches: `-DBENDER_NO_STACK_WINDOWS` keeps `malloc` for
large stacks, and `-DBENDER_NO_STACK_SHRINK` removes the pass. Windows are
compiled out where the arena is (32-bit targets and iOS). Under ASan, window
memory beyond the usable size is poisoned.

## Introspection

`debug/arena-stats` adds `:stack-shrinks`, `:stack-shrink-bytes`,
`:stack-windows` (live), `:stack-window-allocs`, `:stack-window-grows`
(in-place growths) and `:stack-window-trimmed` (bytes given back).

## Tests

- `test/c/test-fiber-stack-tiers.c` (`make test-fiber-stack-tiers`, part of
  `make test`): growth through each class, into a window at a stable address
  with zero copies, past 1 MiB to `malloc` and back down; shrink after
  parking, to a pooled class, then regrowth; shrink in place within a window;
  ineligible fibers untouched. It runs with tiers on and off, and under
  `BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1` with the arena both off and on.
- `test/suite-fiber-stack-shrink.ben`: results across classes and windows,
  shrink then regrow, `debug/stack` after a shrink, 200 parked shrunk fibers
  across collections, marshal/unmarshal of a shrunk fiber, a yield through C
  frames left unmoved, stack-overflow limits and messages, errors after a
  shrink, and `ev` fibers and processes parked after deep excursions.

## Measurements

See the [footprint results](../../bench/results/fiber-stack-shrink/README.md).

## Remaining work and risks

- **Window exhaustion.** A VM holds at most 16K live windows (16 GiB of
  address space). With 1M processes that each go deep, majors are far apart
  and most deep stacks between majors fall back to `malloc`. The shrink still
  runs, but macOS `malloc` keeps many freed ~40 KB blocks resident (4.4 KB
  per process after, against 1.8 KB when windows cover every stack). Options:
  a larger per-VM cap where the address space allows it (it must stay inside
  the Linux VA budget that `arena.c` applies), or a multi-page lane-page run
  instead of `malloc` for the overflow.
- **Pacing.** The shrink runs only at majors. A burst of deep excursions
  between majors still peaks high (528.6 MB peak against 184.1 MB after, at
  100K × depth 300).
- **Timing.** This work made no timing measurements. The shrink pass is
  O(census) per major, and moving into a window copies a stack once. The
  coordinator's A/B panel decides whether that is neutral.
- **Platforms.** Only the macOS path was built and tested here. The Linux
  (`MADV_DONTNEED`) and Windows (`MEM_RESERVE`/`MEM_COMMIT`/`MEM_DECOMMIT`)
  paths mirror `arena.c` but were not compiled on those systems.
