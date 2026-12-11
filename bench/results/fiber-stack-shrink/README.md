# Fiber value stacks: windows and parked shrink — memory results

AI-authored measurement of the agent-implemented change described in
[fiber-stack-shrink.md](../../../docs/internals/fiber-stack-shrink.md).
Base: master `31703a613` (binary built from it, unchanged); candidate: branch
`perf/fiber-stack-finish`. Apple Silicon macOS, default `make` build
(`-O2 -g`), lanes default. Memory only: a timing panel was running on the same
host, so **no timing claims are made here**. The host was swapping
(about 4.3 of 5 GiB swap in use), which makes `ps` RSS mid-run noisy. The
in-process number used below is `debug/arena-stats :os-resident` (macOS
`phys_footprint`), read after two `gccollect`s. Peak values come from
`/usr/bin/time -l`. One run per cell.

Probe ([park-probe.ben](park-probe.ben)): `N` processes, each `(fn [] (deep D) (proc/recv))`, where `deep` is a
non-tail recursion of depth `D`. It parks after returning from the
excursion. `D = 0` is the ordinary parked shape (`bench/proc-footprint.ben`).

| case | base footprint after | candidate footprint after | base peak footprint | candidate peak footprint |
|---|---:|---:|---:|---:|
| 100K, D=0 | 180.2 MB (1,802 B/proc) | 180.2 MB (1,802 B/proc) | 180.2 MB | 180.3 MB |
| 100K, D=300 | 3,448.9 MB (34,489 B/proc) | 184.1 MB (1,841 B/proc) | 3,450.2 MB | 528.6 MB |
| 1M, D=0 | 1,688.7 MB (1,689 B/proc) | 1,689.7 MB (1,690 B/proc) | 1,695.1 MB | 1,697.1 MB |
| 1M, D=300 | not run (est. ~34 GB) | 4,356.1 MB (4,356 B/proc) | — | 6,603.1 MB |

Per-process figures divide the whole-process footprint by `N`, including the
roughly 5 to 10 MB of runtime baseline.

One-million-fiber trampoline wave (`bench/cross-runtime/wave-fiber.ben
1000000`, `ev/go` fibers on channels, the existing million-fiber test):
peak RSS was 1,901.7 MB and 1,926.3 MB in two base runs and 1,926.3 MB for
the candidate. Peak footprint was 1,923.2 MB (base) and 1,921.2 MB (candidate). That is unchanged, as expected: those fibers never
outgrow their 64-slot pooled class.

## Reading

- The ordinary parked process is unchanged at ~1.7-1.8 KB. Its stack is already
  one 256 B pooled slot (G1c). The ~1.1-1.2 KB target in the Goose-derived
  design also depends on P3b (`BenderFiberGC` side struct) and other
  non-stack savings, which are not part of this change.
- A process that parks after a 300-frame excursion went from ~34 KB to
  ~1.8 KB at 100K (18.7x less footprint, peak 6.5x lower): the shrink copies
  each parked stack back to a 256 B pooled slot at the next major.
- At 1M, D=300, about 419K stacks got windows; the rest fell back to `malloc`
  because a VM holds at most 16K live windows (16 GiB of address space) and
  majors are spaced far apart on a 1M-process heap. The shrink still ran for
  all 1M processes (`:stack-shrinks` = 1,000,000). But macOS `malloc` keeps
  many of the freed 40 KB blocks resident, so the footprint after is
  4.4 KB/proc rather than 1.8 KB. See "remaining work" in the design note.
- macOS `ps` RSS stays higher than footprint after a shrink in a window
  because `MADV_FREE_REUSABLE` pages count in RSS until the OS reclaims
  them. They do not count in `phys_footprint` (the same method and trade-off
  as the slab arena's trim, G1b).

## Reproduce

```sh
/usr/bin/time -l ./build/bender bench/results/fiber-stack-shrink/park-probe.ben 100000 300
/usr/bin/time -l ./build/bender bench/cross-runtime/wave-fiber.ben 1000000
```
