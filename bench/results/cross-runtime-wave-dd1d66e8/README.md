# Trampoline wave: Bender vs Go, Erlang, Python, Ruby (dd1d66e8)

A chain of N actors: actor i receives v and sends v+1 to actor i+1, and the
sink's value **must equal N**. Because the chain is serial, this measures spawn
cost plus per-hop message latency and scheduling. It does **not** measure
parallel speedup: more cores cannot help, and a lower time does not mean a
runtime is "more parallel". For arm semantics see
[bench/cross-runtime/README.md](../../cross-runtime/README.md) and the header
of each source file.

## Method

- **Runner:** [run.py](run.py) wrote [trials.jsonl](trials.jsonl) (one JSON object per trial, plus `meta` rows). [summarize.py](summarize.py) produced [summary.md](summary.md) and the tables below. Per-trial stdout and stderr are in [logs/](logs/), and the full console output is in [runner.log](runner.log). `run-wave-scale.py` was not reused because it samples RSS through `ps`, which the sandbox blocks, and it has no reps, rotation or `/usr/bin/time`.
- **Execution:** strictly sequential, one fresh process per trial, 3 reps per size. The arm order rotates between reps. Wall cap is 600 s; on breach the runtime is SIGKILLed so that `/usr/bin/time -l` still reports. A memory guard kills a run if `kern.memorystatus_level` drops below 8. It never fired; the lowest level seen was 28.
- **Timings:** spawn, wave and total ms are each runtime's own in-process phase timers, split the same way as `wave.ben`. Wall s and peak RSS (`maximum resident set size`) come from the external `/usr/bin/time -l`.
- **Pass criteria:** a trial passes only if it exits 0, does not time out, and reports `result=N`. Failures and timeouts stay in the data. After a timeout, that arm's remaining reps at the same size are recorded as `skipped` and not re-run, but every larger size is still attempted once. Medians and min–max use only passing, non-noisy samples.
- **Environment:** every `BENDER*`/`JANET*` variable is cleared. Bender arms set `BENDER_NO_PROFILE=1`, and `wave.ben` also sets `BENDER_LANES=0` or `11`. `ruby-fiber-eager` sets `WAVE_RB_EAGER=1`.
- **Quiet check:** before every trial the runner reads load1 from `uptime` and runs `pgrep` for foreign benchmark or test processes (`runsuites.sh`, `tmp/wt-*/build/bender`, `make -j`). If either fails, it waits up to 5 min, then runs anyway and flags the sample `noisy`. One sample was flagged (go, 500K rep 1, load1 8.39). It is kept in the data, excluded from medians, and was re-run quietly (`--rerun-noisy`, load1 3.45). No foreign process was present before any trial. An unrelated test matrix in `tmp/wt-p3b` was running earlier; it was stopped before the run began, and no sample was taken while it ran. Across trials load1 ranged 1.9–8.4. The machine's idle baseline was about 4–5, from processes not visible to this user's `pgrep`.
- **Machine:** Apple M2 Pro (12 cores), 16 GiB RAM, macOS 26.6.2. **Swap was heavily used throughout:** 10.7 GB used of 11.3 GB at the start; macOS grew the swap file to 13.3 GB during the Ractor runs, and it ended at 11.0 GB used of 12.3 GB. Treat cross-runtime differences under about 1.5× as within machine noise.
- **Window:** 2026-11-09 11:03–12:02 +05:30.

| component | version |
|---|---|
| Bender | `build/bender` at HEAD dd1d66e8 (binary prints `1.43.0-dev-15c9c412`; `git diff 15c9c412 dd1d66e8 -- src Makefile tools` is empty, so its sources equal HEAD) |
| Go | go1.27.3 darwin/arm64 (`wave-go` built with go1.27.3, newer than `wave.go`, not rebuilt) |
| Erlang | OTP 29.1.2, ERTS 17.1.1 (`wave.beam` newer than `wave.erl`, not recompiled), `+P 8000000` |
| Python | Python 3.15.2, stdlib asyncio, default GC, no uvloop |
| Ruby | ruby 4.0.9 (2026-10-23 revision 3e93b23afc) +PRISM [arm64-darwin25], stdlib only, **no gems** |

The Bender build includes **P2** (mailbox + C inbox + runq; see
[p2-handoff](../../../docs/internals/p2-handoff.md)) and **P3a** (8dd6b6f7:
an unattached proc skips its completion minor GC). Before P3a, single-VM
waves grew quadratically; here `lanes=0` scales roughly linearly, at 129 ms
for 100K and 1.7 s for 1M.

### Arms

| arm | file | primitive |
|---|---|---|
| bender-procs-l0 | wave.ben, `BENDER_LANES=0` | procs + mailboxes, one VM |
| bender-procs-l11 | wave.ben, `BENDER_LANES=11` | procs + mailboxes, routed over 11 worker lanes |
| bender-fibers | wave-fiber.ben | `ev/go` fibers + `ev/chan 1` (VM-local) |
| go | wave-go | goroutines + unbuffered channels |
| erlang | wave.erl | `spawn` + `receive` / `!` |
| python-asyncio | wave.py | asyncio Task + `Queue(maxsize=1)` |
| python-gen | wave-gen.py | plain generators + driver loop: **not actors**, a floor baseline |
| ruby-fiber | wave.rb | Fiber + one-slot mailbox, run-queue scheduler, **lazy start** |
| ruby-fiber-eager | wave.rb, `WAVE_RB_EAGER=1` | same, every fiber parked at its receive (10K, 100K only) |
| ruby-ractor | wave-ractor.rb | Ractor + `Ractor.receive` / `Ractor::Port` |
| ruby-thread | wave-thread.rb | Thread + `Thread::SizedQueue(1)` (1K, 4K, 10K only) |

## Results

Each cell is the median, with min–max in parentheses, over passing quiet
samples. The pass column is passes / attempted, where `+1 rerun` means a noisy
sample was replaced. Peak RSS is the median `maximum resident set size`.

### N = 1,000,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 1371 (1335–1445) | 323 (316–787) | 1687 (1658–2232) | 2.05 | 1769 |  |
| bender-procs-l11 | 3/3 | 5063 (5016–5070) | 499 (492–692) | 5562 (5509–5762) | 5.58 | 2095 |  |
| bender-fibers | 0/3 | — | — | — | — | — | timeout (21.1 s CPU in 600 s wall, 1087 MiB RSS at kill); 2 skipped after timeout |
| go | 3/3 | 738 (664–1562) | 505 (469–669) | 1207 (1170–2231) | 1.26 | 2721 |  |
| erlang | 3/3 | 690 (630–750) | 970 (714–1115) | 1660 (1343–1865) | 1.83 | 2607 |  |
| python-asyncio | 3/3 | 7575 (7496–8489) | 19251 (19068–21989) | 26747 (26643–30478) | 27.11 | 3681 |  |
| python-gen | 3/3 | 188 (187–193) | 33 (33–33) | 221 (221–226) | 0.26 | 238 |  |
| ruby-fiber | 3/3 | 3345 (3330–3464) | 2489 (2459–3176) | 5834 (5789–6640) | 5.99 | 1358 |  |
| ruby-ractor | 0/3 | — | — | — | — | — | timeout (134.3 s CPU in 601 s wall, 3832 MiB RSS at kill); 2 skipped after timeout |

### N = 500,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 599 (594–641) | 154 (148–161) | 748 (747–802) | 0.93 | 890 |  |
| bender-procs-l11 | 3/3 | 2759 (2739–2823) | 212 (209–269) | 2970 (2947–3093) | 2.99 | 1060 |  |
| bender-fibers | 0/3 | — | — | — | — | — | SIGSEGV: `error: invalid upvalue environment` |
| go | 3/3 (+1 rerun) | 426 (377–462) | 249 (221–268) | 648 (626–730) | 0.68 | 1368 | 1 noisy excluded (1 rerun) |
| erlang | 3/3 | 306 (304–410) | 470 (469–601) | 775 (774–1011) | 0.93 | 1457 |  |
| python-asyncio | 3/3 | 3798 (3646–3853) | 9405 (9106–9411) | 13209 (12752–13257) | 13.48 | 2369 |  |
| python-gen | 3/3 | 70 (67–77) | 17 (16–21) | 86 (84–98) | 0.11 | 127 |  |
| ruby-fiber | 3/3 | 1053 (1034–1080) | 1260 (1239–1553) | 2313 (2273–2633) | 2.43 | 662 |  |
| ruby-ractor | 0/3 | — | — | — | — | — | timeout (133.5 s CPU in 602 s wall, 3711 MiB RSS at kill); 2 skipped after timeout |

### N = 100,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 101 (97–113) | 28 (25–33) | 129 (122–146) | 0.17 | 185 |  |
| bender-procs-l11 | 3/3 | 535 (506–563) | 37 (33–46) | 572 (539–609) | 0.58 | 231 |  |
| bender-fibers | 0/3 | — | — | — | — | — | timeout (2.5 s CPU in 600 s wall, 139 MiB RSS at kill); 2 skipped after timeout |
| go | 3/3 | 57 (55–77) | 33 (33–40) | 91 (89–117) | 0.10 | 279 |  |
| erlang | 3/3 | 52 (52–66) | 88 (87–110) | 140 (139–175) | 0.29 | 440 |  |
| python-asyncio | 3/3 | 503 (498–556) | 1639 (1628–1645) | 2143 (2142–2185) | 2.28 | 499 |  |
| python-gen | 3/3 | 11 (11–12) | 3 (3–3) | 15 (15–15) | 0.03 | 36 |  |
| ruby-fiber | 3/3 | 122 (120–124) | 263 (260–280) | 384 (383–402) | 0.45 | 143 |  |
| ruby-fiber-eager | 3/3 | 2947 (2726–4358) | 1128 (1127–1286) | 4074 (3853–5644) | 4.33 | 3181 |  |
| ruby-ractor | 3/3 | 114946 (111239–126628) | 1964 (1901–2021) | 116911 (113139–128648) | 117.44 | 3256 |  |

### Small N (context; Ractor and Thread feasibility)

### N = 10,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 11 (10–11) | 3 (3–3) | 14 (13–14) | 0.02 | 24 |  |
| bender-procs-l11 | 3/3 | 48 (48–48) | 4 (3–4) | 52 (51–52) | 0.05 | 33 |  |
| bender-fibers | 0/3 | — | — | — | — | — | SIGSEGV: `error: invalid upvalue environment` |
| go | 3/3 | 5 (4–6) | 3 (3–4) | 9 (8–10) | 0.01 | 32 |  |
| erlang | 3/3 | 6 (6–6) | 10 (10–10) | 16 (15–17) | 0.15 | 211 |  |
| python-asyncio | 3/3 | 26 (24–26) | 162 (161–179) | 188 (185–204) | 0.31 | 76 |  |
| python-gen | 3/3 | 1 (1–1) | 0 (0–0) | 1 (1–2) | 0.02 | 16 |  |
| ruby-fiber | 3/3 | 14 (13–14) | 28 (26–30) | 42 (40–43) | 0.07 | 31 |  |
| ruby-fiber-eager | 3/3 | 158 (121–167) | 43 (37–47) | 202 (158–213) | 0.27 | 503 |  |
| ruby-ractor | 3/3 | 2420 (2340–2503) | 42 (40–43) | 2461 (2382–2544) | 2.55 | 533 |  |
| ruby-thread | 0/3 | — | — | — | — | — | exit 1: `wave-thread.rb:47:in 'Thread#initialize': can't create Thread: Resourc` |

### N = 4,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| ruby-thread | 3/3 | 458 (444–471) | 53 (53–58) | 511 (498–529) | 0.56 | 301 |  |

### N = 1,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| ruby-thread | 3/3 | 27 (26–45) | 22 (22–23) | 49 (48–68) | 0.08 | 89 |  |

### Ranking at 1M (median total ms; lower is better)

| # | runtime | total ms | peak RSS MiB | note |
|---:|---|---:|---:|---|
| 1 | python-gen | 221 | 238 | not actors (floor baseline) |
| 2 | go | 1207 | 2721 |  |
| 3 | erlang | 1660 | 2607 |  |
| 4 | bender-procs-l0 | 1687 | 1769 |  |
| 5 | bender-procs-l11 | 5562 | 2095 |  |
| 6 | ruby-fiber | 5834 | 1358 | lazy-start fibers |
| 7 | python-asyncio | 26747 | 3681 |  |
| — | bender-fibers | DNF | — | timed out at 1M (1 attempt, 2 reps skipped; see Failures) |
| — | ruby-ractor | DNF | — | timed out at 1M (1 attempt, 2 reps skipped; see Failures) |

## Failures (all kept in trials.jsonl)

- **bender-fibers: no size completes.** 10K and 500K die with SIGSEGV after `error: invalid upvalue environment`, 3/3 each; 500K takes about 35 s. 100K and 1M hit the 600 s cap while nearly idle: 2.5 s and 21 s of CPU respectively, i.e. a hang, not slow progress. Details in the wave-fiber regression section below.
- **ruby-ractor:** passes at 10K (2.5 s) and 100K (117 s, of which 115 s is spawn). It times out at 500K and 1M: the 600 s cap is reached while still spawning, with 3.7–3.8 GiB RSS at kill. Spawn cost grows superlinearly, roughly 0.24 ms per Ractor at 10K and 1.15 ms at 100K, so 1M is not feasible on this machine. Memory did not stop it; the memory guard never fired.
- **ruby-thread:** passes at 1K and 4K, then fails 3/3 at 10K with `ThreadError: can't create Thread: Resource temporarily unavailable`. Main-Ractor Ruby threads are native (1:1), and macOS caps a process at 4096 threads (`kern.num_taskthreads`). This is expected.
- **ruby-fiber-eager** is not run above 100K. At 100K it already peaks at 2.7–3.2 GiB RSS, about 30 KB per parked fiber stack, so 1M would need about 30 GB.

## Interpretation

- **Python and Ruby actors here are single-threaded coroutines, not parallel actors.** That covers asyncio Tasks and Ruby Fibers. The wave is a dependency chain, so parallelism would not help anyway. The only parallel Ruby primitive, Ractor, is by far the slowest here, because its cost is creation (about 1 ms per Ractor at 100K, own VM state) rather than hops: at 100K its wave phase is 2.0 s against 115 s of spawn.
- **python-gen is not an actor runtime.** It shows the floor for a suspended CPython frame: 221 ms at 1M. The gap to python-asyncio (26.7 s) is the cost of asyncio's Task + Queue + event-loop layer, about 27 µs per actor. Of that, 19 s is wave phase, which includes each task's first step to its `await`.
- **ruby-fiber is flattered by lazy start.** A Fiber gets its stack only when its first message arrives, and the stack returns to the pool when it finishes, so only a couple of stacks are ever live. Erlang, Go and Bender procs instead park every actor at its receive. The faithful eager form costs about 30 KB per actor and is about 10× slower at 100K (4.1 s vs 0.38 s).
- **Bender lanes=0 vs lanes=11:** the single VM is 3.3× faster at 1M (1.7 s vs 5.6 s total) and lighter (1.7 vs 2.0 GiB). Nearly all of the gap is spawn: 1.37 s vs 5.06 s, since a routed `proc/spawn` marshals the closure and sends a control message to a lane. The wave phase is also faster single-VM (323 vs 499 ms), because routing cannot help a serial token. On this benchmark lanes are pure overhead. They pay off only when there is independent work.
- **Bender vs Erlang and Go:** single-VM Bender is now in the same range. At 1M its median total is 1.69 s, against 1.66 s for Erlang and 1.21 s for Go. Its wave phase is the fastest of the three (323 ms vs 970 and 505), while spawn is about 2× theirs (1.37 s vs 0.69 and 0.74). The previous published comparison measured about 14 s for 1M with 11 lanes ([default-on-cross-comparison](../default-on-cross-comparison/README.md)). Note the semantic caveats: Go uses unbuffered rendezvous channels, Erlang `!` is async, and Bender mailboxes have capacity 8, so Bender and Erlang senders can run ahead.
- **Medians use 3 samples** on a swap-heavy machine. Read differences under about 1.5× as ties.

## wave-fiber regression

> **Fixed (2026-11-09).** A bisect found the first bad commit, e8fb4781. It
> made a fresh fiber's first scoped minor collection fire about 10× sooner,
> which exposed an older GC hole: the minor marked queued, not-yet-started
> fibers only shallowly, then freed the closures and environments they still
> held. Fixed on master in ade5f77d..7d9adcd9: scoped collections now mark the
> full root set before their owner-only sweep. Post-fix, `wave-fiber.ben`
> passes at every size: 5K passes, 100K takes 178 ms and 1M takes 1,852 ms
> (1.77 GB peak), against a hang or SIGSEGV before. These are single
> measurements from the fix's benchmark pass, not this table's 3-rep method.
> The ~170 µs per hop noted below was the old hang-prone path, and is gone on
> post-fix builds. The original evidence follows unchanged.

`wave-fiber.ben` (fibers + `ev/chan`) does not complete at any benchmarked
size at HEAD. Evidence comes from small runs only (N ≤ 10K), taken after the
timing set. Raw output is in
[logs/wave-fiber-evidence.txt](logs/wave-fiber-evidence.txt).

- **Symptom:** `n ≤ 2000` passes; `n ≥ 2100` exits **139 (SIGSEGV)** with no stdout. From about 2300 up, stderr shows `error: invalid upvalue environment` (a `vm_assert` in `src/core/vm.c:2719-2740`), followed by a truncated stack trace and the segfault. The 5K run exits 139 after 0.85 s, roughly the full traversal time at the pre-existing ~170 µs per hop. The failure looks like it comes near the end of the chain, but that is an observation only, not a diagnosis. It is deterministic: identical on every repeat.
- **At larger N** the behaviour changes. 100K and 1M do not crash; they hang nearly idle until the 600 s cap (2.5 s and 21 s of CPU). 500K crashes after about 35 s.
- **Not P3a:** `BENDER_GC_LAZY_ATTACH=0` gives the same result (≤2000 pass, ≥2100 SIGSEGV).
- **Not P2:** `BENDER_P2_MAILBOX=0` and `BENDER_P2_INBOX=0` each give the same result.
- **Older builds.** Existing worktree builds were reused; nothing was rebuilt, so the timing set was not disturbed:

  | build | 1000 | 2000 | 2100 | 5000 | 10000 |
  |---|---|---|---|---|---|
  | dd1d66e8 (HEAD) | pass | pass | SIGSEGV | SIGSEGV | SIGSEGV |
  | fb62f304 (before P3a) | pass | pass | SIGSEGV | SIGSEGV | SIGSEGV |
  | 7a5a7f84 (before P2) | pass | pass | SIGSEGV | SIGSEGV | SIGSEGV |
  | c132175d (2026-10-26) | pass | pass | pass | pass | pass |

  Other prebuilt worktrees agree. 28ad738f (2026-10-18, a side branch) passes 2100, 5000 and 20000. d45b628b and 357b746d crash at 2100 and exceed a 30 s cap at 20000. e5c357da passes 2100 and crashes at 5000. So the crash entered between **c132175d and 7a5a7f84**: 326 commits, 79 of which touch `src/`. That window predates both P2 and P3a. `wave-scale-results.md` (2026-10-31) still had fibers passing at 10K and 20K, which narrows the window further if that run's build is known.
- **Per-hop cost is not new.** About 170 µs per hop, linear in N, is the same on c132175d (5000 → 849 ms) as on HEAD, and it matches the 2026-10-31 figure (~175 µs). Only the crash and the hang are regressions.
- Not fixed here, by instruction. Next step: `git bisect` over c132175d..7a5a7f84 with `wave-fiber.ben 5000` as the predicate, then an ASan build at the first bad commit.

## Reproduce

```sh
python3 bench/results/cross-runtime-wave-dd1d66e8/run.py            # full matrix (~1 h, mostly 600 s timeouts)
python3 bench/results/cross-runtime-wave-dd1d66e8/run.py --rerun-noisy
python3 bench/results/cross-runtime-wave-dd1d66e8/summarize.py
```
