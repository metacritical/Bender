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
| 1M, D=300 | not run (est. ~34 GB) | 4,731.8 MB (4,732 B/proc) | — | 5,519.0 MB |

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
  4.7 KB/proc rather than 1.8 KB. See "remaining work" in the design note.
- macOS `ps` RSS stays higher than footprint after a shrink in a window
  because `MADV_FREE_REUSABLE` pages count in RSS until the OS reclaims
  them. They do not count in `phys_footprint` (the same method and trade-off
  as the slab arena's trim, G1b).

## Reproduce

```sh
/usr/bin/time -l ./build/bender bench/results/fiber-stack-shrink/park-probe.ben 100000 300
/usr/bin/time -l ./build/bender bench/cross-runtime/wave-fiber.ben 1000000
```

## Revision after review of 2c95c1afa

The first revision put every stack above 2 KiB in a window. It issued one
`madvise` per free window at every major and `MADV_FREE_REUSE` on every reuse.
The review reproduced a ~2.7x slowdown on a 200K-fiber spawn loop and up to
+68% memory for modest parked stacks. The revision changes three things:

- windows only for stacks of at least max(32 KiB, 2 OS pages); stacks
  between 2 KiB and that size use `malloc`/`realloc` as on master;
- freed windows keep pages until they have been idle through a whole major,
  with at most 64 resident heads, and REUSE goes only to pages actually
  trimmed;
- stacks above 1 MiB are not shrunk. macOS kept a freed 16 MiB block resident
  even after `malloc_zone_pressure_relief`, so a shrink followed by regrowth
  raised peak footprint by 5.5 MiB on the reviewer's `t1.ben`.

The table compares master `31703a613` (`/private/tmp/bender-panel-1211`)
with the revised branch. These are the reviewer's reproducers plus mine;
`real` is wall seconds. There are three alternating runs per row and the
range is shown. They ran while another agent was building, so the times
are indicative only.

| test | master real | branch real | master peak footprint | branch peak footprint |
|---|---:|---:|---:|---:|
| spawn.ben (200K × depth 20) | 0.21–0.24 | 0.22–0.24 | 24.4–24.5 MiB | 24.3–24.4 MiB |
| spawn.ben N=50K D=200 | 0.29–0.30 | 0.28–0.31 | 23.7–23.9 MiB | 23.5 MiB |
| spawn2.ben (major ms) | 0.21–0.23 (31–33) | 0.21–0.22 (30–36) | 24.5–24.6 MiB | 24.3–24.4 MiB |
| stress.ben | 0.04 | 0.04 | 33.6 MiB | 21.8 MiB |
| t1.ben | 0.02 | 0.02 | 27.1 MiB | 26.6 MiB |
| thrash.ben (N=20000) | 3.21 | 3.21 | 22.0 MiB | 21.9 MiB |
| thrash N=300/1000/3000/8000, IT=4000 | 0.12/0.33/0.95/2.52 | 0.12–0.13/0.33/0.94/2.54 | 16.0/16.6/18.0/21.5 | 16.0–16.1/16.6/17.9/21.3 |

`mem.ben` resident delta per fiber, master vs branch, over four alternating
runs:

| N, depth | master | branch |
|---|---:|---:|
| 5K, 20 | 20,858–20,894 B | 20,858–20,904 B |
| 20K, 20 | 20,856 B | 20,865 B |
| 5K, 40 | 23,359 B | 23,395 B |
| 20K, 40 | 23,374–23,377 B | 23,375–23,380 B |

The probe after the revision: 100K, D=0 gives 1,803 B/proc (peak 181.1 MB).
100K, D=300 gives 1,848 B/proc (peak 526.2 MB). 1M, D=0 gives 1,693 B/proc
(peak RSS 1,698.8 MB). `wave-fiber.ben 1000000` peaked at 1,904.5 MB RSS and
1,922.3 MB footprint, against 1,901.7–1,926.3 MB and 1,923.2 MB on master.

## Second revision: hot and cold window lists

The re-review of `7e24bc0b6` found three problems. First, windows trimmed at
release sat on top of hot ones on the single LIFO free list, so allocation
took cold windows first. Second, the major trim walked the whole free list.
Third, a released window kept only a 64 KiB head, so churn with large stacks
refaulted its pages. Released windows now go on a hot list. Within 16 MiB
and 256 windows per VM, each keeps every resident page, and allocation takes
hot windows first. A major walks only the hot list and moves windows idle
through a whole major to a cold list, trimmed. HEAP_VERIFY checks the hot
list against its counters and bounds.

The re-reviewer's `churn.ben`, against master `ffc13d302`
(`/private/tmp/bender-panel-1211`). Five alternating runs; script time in
seconds:

| config | master time | branch time | master peak footprint | branch peak footprint |
|---|---:|---:|---:|---:|
| K=50 D=3000 | 0.525–0.534 | 0.509–0.514 | 33.1–33.3 MiB | 31.4–31.5 MiB |
| K=200 D=600 | 0.499–0.518 | 0.500–0.524 | 34.1–46.8 MiB | 32.2–32.5 MiB |

`spawn.ben`, `spawn2.ben` and `mem.ben` are unchanged against master (within
run-to-run noise). The park probe is unchanged too: 1,804 B/proc at D=0 and
1,848 B/proc at D=300 for 100K processes.
