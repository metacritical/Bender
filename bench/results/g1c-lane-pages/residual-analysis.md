# Untimed 400K residual inventory (follow-up, not a timing gate)

The standalone `test/c/probe-g1c-residual.c` includes the amalgam in its own
translation unit, registers a private `residual-dump` C function and runs
[residual400k.ben](residual400k.ben). No shipping source/build/probe switch
changes. Counts are per-VM TLS, PID directory and malloc-zone stats are
process-global, so do NOT add those repeated values across lanes. Snapshots
are sequential on the owning lane threads: start, peak, after two majors.
Main's final snapshot is after both VMs have collected. `malloc_zone_statistics`
reports allocated virtual zone size, not resident/footprint; do not add it to
footprint. Native reserved C-stack bytes likewise are not resident bytes.

Accepted untracked inventory raw: residual-inventory.stdout/stderr.
Earlier residual400k*.stderr experiments omitted threaded registry/TLS and
are kept only as exploratory evidence, not the table's source.

## Process reconciliation, bytes (one normal-semantics untimed run)

| stage | physical footprint | malloc blocks live | malloc bytes in use | malloc zone allocated VA | slab arena hw minus trimmed, both VMs |
|---|---:|---:|---:|---:|---:|
| start | 5,063,136 | 4,932 | 1,830,416 | 16,777,216 | 790,528 |
| peak after400K | 31,752,696 | 418,067 | 15,444,592 | 37,748,736 | 13,291,520 |
| after both trim passes | **19,890,680** | **386,121** | **14,391,680** | 37,748,736 | **1,384,448** |

The post-trim footprint is approximately **13.73MiB malloc in-use +1.32MiB
untrimmed arena +0.75MiB native committed stack +3.17MiB runtime/allocator/
image/other accounting =18.97MiB**. The3.17MiB is an explicit reconciliation
residual, not attributed bytes: malloc in-use, committed and footprint are
different OS accounting metrics. Arena untrimmed estimate is hw−trimmed units,
not all committed chunks. The arithmetic rules out unreturned slab pages as
the dominant19MiB item; ~14.3MiB of the16.4MiB handed-out arena prefix returned.

## Live candidate counts AFTER trim, both VMs unless process-global noted

| candidate | exact count/size | live bytes / interpretation |
|---|---|---:|
| PID directory, global |1 chunk×16,384×8B |131,072B (fixed128KiB) |
| PID free indices, global |capacity1024×4B, fresh highwater430 |4,096B; slots reused, NOT400K directory entries |
| BenderProcess GC abstracts |proc112B+head64B=176B,4 remaining |704 requestedB,slab class192; NOT a separate malloc per proc |
| Live channels |9,total256B including head |2,304B objects;2 supervisor references;queues below |
| Channel payload capacities |all9 channel items/read/write queues |6,496B |
| P2 mailbox |1×88B,no allocated ring/writer capacity |88B;nil churn bodies never recv,anchor only |
| Queued marshal buffers |0 |0B at final snapshot |
| Lane registry |count2/cap8×16B |128B |
| C inbox slots |lane count1/cap4×32B |128B;main cap0 |
| Threaded abstract registries |cap8 each×16B |256B |
| Active-task tables |cap16+8,24×16B |384B |
| Fiber census vectors |cap4096+16,4112×8B |32,896B |
| Spawn queues |cap766+4,770×24B |18,480B |
| C-function registries |450/450 worker,450/512 main,40B/entry |38,480B (mostly start-state baseline) |
| Detached closure-env payload |9 copies,94Bender values×8B |752B;function objects themselves slab-managed |
| GC array/table/buffer payload |304B/214,592B/4B |214,900B,mostly boot env tables |
| Malloc value stacks+G0a scratch |0B (small stacks pooled) |0B |
| Small value-stack pool |16 raw pages,15 slots |65,536 backingB,already INCLUDED in arena estimate |
| Native C stacks |12 mappings,25,952,256 reservedB |786,432 committedB,not25.95MiB resident |

These candidates do NOT explain14.39MiB malloc-in-use. They rule out a
mailbox/directory pool as the next large win in THIS workload.

## Separate live-malloc attribution run: dominant queue storage

`probe-g1c-allocsites.c` plus `g1c-allocation-tracker.h` wraps Bender malloc/
realloc/free only in a standalone untimed binary. Tracker metadata increases
footprint substantially and changes scheduling; **do not compare its footprint
or timings**. It identifies requested LIVE allocations by original file/line.
Raw: allocsites400k.stdout/stderr. At the final main snapshot:

| site | live allocations | requested live bytes | births |
|---|---:|---:|---:|
| ev.c:353 `bender_q_maybe_resize` |**352,869** |**11,313,440** |400,021 |
| util.c:1221 `array_allocate` |3,747 |684,060 |1,773,156 |
| symcache.c:122 hash storage |2 |67,584 |9 |
| gc.c:3529 largeGC malloc |65 |60,272 |97 |
| buffer.c:127 growth |1 |36,612 |800,025 |
| gc.c:3171 census vector |2 |32,896 |10 |

Sites with >4KiB live total12,382,352B. Remaining smallsites,raw allocations
not routed through Bender wrappers,allocator rounding and tracker overhead
are not included in that sum. The11.31MiB queue allocation site is by far the
largest residual — roughly353K32-byte blocks even though the surviving
channels' queues total only6.5KiB. This is **live/unfreed queue storage**, not
merely allocator retention of already-freed blocks, and not stack pool/slab
fragmentation. Eager supervisor item queues allocate4×8B at first completion;
400K births and32B blocks strongly match that path.

### Separate suspected pre-existing finalizer bug (not fixed here)

`gc.c`'s abstract deinitializer tests
`head->gc.flags & BENDER_MEMORY_THREADED_ABSTRACT` rather than equality on
masked type bits. The enum is13 and a plain abstract is10; `10 &13` is8,
so the test is also true for a plain abstract. It then uses
`head->teardown_started`, but `bender_abstract_begin` initializes only size
and type, not this threaded-only field. A recycled slab slot may therefore
skip the ordinary channel finalizer and lose its malloc queue pointer.
This is a source-supported hypothesis that fits the independently measured
queue leak; this branch does NOT change it or claim a completed bug fix.
A focused finalizer-count/free regression should establish causality next.

## Recommendation

**Defer G1c-2 mailbox/directory conversion.** PID storage is132KiB and P2
mailboxes88B here; investigate/fix the supervisor-channel finalizer/queue
lifetime first. Pooling those queue blocks before establishing proper release
would just move a leak into the arena. A lazy-supervisor optimization can be
considered after lifecycle correctness, preserving late-monitor semantics.
