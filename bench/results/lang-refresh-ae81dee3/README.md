# Trampoline wave refresh at Bender ae81dee3: Bender vs Go, Erlang, Python, Ruby

A chain of N actors: actor i receives v and sends v+1 to actor i+1, and the
sink's value **must equal N**. The chain is serial, so this measures spawn cost
plus per-hop message latency and scheduling. It does **not** measure parallel
speedup: extra cores cannot help any arm, and a lower time does not mean a
runtime is "more parallel". Arm semantics are in
[bench/cross-runtime/README.md](../../cross-runtime/README.md) and in the header
of each source file.

This refreshes [cross-runtime-wave-dd1d66e8](../cross-runtime-wave-dd1d66e8/README.md)
(Nov 9) on current master, to answer two questions: **did Bender regress**, and
**how do Python and Ruby compare**. The user asked for a benchmark run only, so
no Bender, test, or existing benchmark file was modified.

## Who did what

- The wave sources (`wave.ben`, `wave.erl`, `wave.go`, `wave.py`, `wave-gen.py`,
  `wave.rb`, `wave-thread.rb`) and the runner/summarizer are existing repository
  files. This report does not attribute their authorship. The Bender, Erlang and
  Go sources are byte-identical to the Nov 9 comparison; the Python and Ruby
  sources are unchanged since their only commit, 92fb367b.
- In this session an AI agent (Blueant) ran the benchmark, checked the results
  against the raw data, computed the comparison, and wrote this report. The
  user directed the task and set the constraint that nothing be modified.
  An AI subagent audited the lane/handle source history (read-only); its
  findings are used in the context section only.

## Method

- **Runner:** the existing [run.py](run.py) from the Nov 9 comparison, copied
  verbatim ([run.py.orig-verbatim](run.py.orig-verbatim), sha256 in
  [provenance.txt](provenance.txt)). Output is
  [trials.jsonl](trials.jsonl) (one JSON object per trial), tables in
  [summary.md](summary.md) via the unchanged [summarize.py](summarize.py),
  per-trial logs in [logs/](logs/), console in [runner.log](runner.log).
- **One deliberate change to the runner**, the noise gate only
  ([gate-changes.diff](gate-changes.diff)): `LOAD_MAX` 6.0 -> 9.0,
  `LOAD_WAIT_S` 300 -> 60, and the `make .*-j` pattern removed from the
  foreign-process check. Reason: before the run, this shared machine sat at
  load1 5.3-8.1 with other agents' builds and test suites running
  continuously, so the original gate would have flagged essentially every
  trial and then waited 5 minutes before each. The gate only decides whether a
  sample is *flagged* noisy; it does not change what is measured. Result: 0 of
  111 trials were flagged, **which here means the gate was loosened, not that the
  machine was quiet.** load1 before trials: median 7.7, range 6.1-8.8.
- **Execution:** strictly sequential, one fresh process per trial, 3 reps per
  size, arm order rotated between reps, wall cap 600 s, memory guard never
  fired (lowest `memorystatus_level` 31). A trial counts only if it exits 0,
  was not capped, and reports `result == N`. All 108 counted trials were
  re-checked from the raw data against exactly that rule: 0 violations.
- **Build under test:** a fresh worktree at `ae81dee3` (HEAD at the time),
  separate from the shared main tree, which holds other agents' uncommitted
  edits. Binary `1.43.0-dev-ae81dee3`, sha256 `0e08b370...efaa`, built with
  `make -j12`, no `BENDER*`/`JANET*` variables. The worktree has no tracked
  modifications. Bender arms set `BENDER_NO_PROFILE=1` and an explicit
  `BENDER_LANES`.
- **Ruby-ractor was not re-run.** It took 117 s at 100K on Nov 9 and timed out
  at 500K and 1M. See the Nov 9 report for those results.

| component | version |
|---|---|
| Bender | `ae81dee3`, 489 commits after the Nov 9 source rev dd1d66e8 |
| Go | go1.27.4 (Nov 9 used go1.27.3; `wave-go` was rebuilt) |
| Erlang | OTP 29.1.2 (`wave.beam` recompiled), `+P 8000000` |
| Python | 3.15.2, stdlib asyncio, GIL on, default GC, no uvloop |
| Ruby | 4.0.9 +PRISM, YJIT off, stdlib only, no gems |
| Machine | Mac14,10, 12 cores, 16 GiB, Darwin 25.6.0 |

## Results at N = 1,000,000

Median over 3 passing trials, min-max in parentheses. Per-unit is
`total_ms / N`. RSS is the median peak resident set from `/usr/bin/time -l`;
**under heavy swap, RSS understates true memory**, so read it only roughly.

| runtime | total ms | per unit | spawn ms | wave ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| python-gen | 239 (238-251) | 0.24 us | 204 | 35 | 0.29 | 238 | **not actors**; generator floor |
| bender-fibers | 1637 (1603-2446) | 1.64 us | 1127 | 510 | 2.21 | 1775 | `ev/go` fibers + `ev/chan` |
| erlang | 2221 (2121-4245) | 2.22 us | 768 | 1453 | 2.42 | 2073 | |
| go | 2363 (2235-3159) | 2.36 us | 1456 | 998 | 2.43 | 2415 | |
| **bender-procs-l0** | **2380** (2239-2500) | 2.38 us | 1735 | 693 | 2.65 | 1742 | single VM; what an unset `BENDER_LANES` runs |
| **bender-procs-l11** | **7257** (7069-7263) | 7.26 us | 6059 | 1204 | 7.31 | 1962 | 11 lanes, opt-in |
| ruby-fiber | 7408 (7301-7801) | 7.41 us | 3846 | 3562 | 7.70 | 1225 | single thread, **lazy start** |
| python-asyncio | 33027 (32820-35933) | 33.0 us | 9348 | 23924 | 33.55 | 2602 | single thread |

Python and Ruby thread/eager arms, where they run:

| size | arm | total ms | note |
|---:|---|---:|---|
| 100K | ruby-fiber (lazy) | 468 | |
| 100K | ruby-fiber-eager | 6584 | every fiber parked at its receive: **14x slower** than lazy, 2.7x slower than asyncio |
| 100K | python-asyncio | 2477 | |
| 4K | ruby-thread | 571 | native threads |
| 10K | ruby-thread | **fails 3/3** | `can't create Thread`: macOS 4096-thread cap |
| 10K | ruby-fiber-eager | 245 | |

Full per-size tables (10K, 100K, 500K, 1M, plus 1K/4K for threads) are in
[summary.md](summary.md).

## Did Bender regress since Nov 9?

Raw medians are slower for every arm, Bender included, so the raw delta alone
cannot answer the question:

| arm (1M total ms) | Nov 9 | now | change |
|---|---:|---:|---:|
| bender-procs-l0 | 1687 | 2380 | x1.41 |
| bender-procs-l11 | 5562 | 7257 | x1.30 |
| ruby-fiber | 5834 | 7408 | x1.27 |
| python-asyncio | 26747 | 33027 | x1.23 |
| erlang | 1660 | 2221 | x1.34 |
| go | 1207 | 2363 | x1.96 |
| python-gen | 221 | 239 | x1.08 |

The machine was much more loaded: median load1 7.7 now against 4.7 then, swap
in use 15.8 GB at start and 25.3 GB at the end (of 25.6 GB) against 10.7 GB
then. The non-Bender arms, which no Bender change can affect, slowed by 8% to
96% (median 27%). Bender's 30-41% sits inside that band.

Normalizing to Go and Erlang measured in the same session removes most of the
load effect:

| 1M total, ratio to | Nov 9 | now |
|---|---:|---:|
| bender-procs-l0 / erlang | 1.02 | 1.07 |
| bender-procs-l0 / go | 1.40 | 1.01 |
| bender-procs-l11 / erlang | 3.35 | 3.27 |
| bender-procs-l11 / go | 4.61 | 3.07 |

**Conclusion: this run shows no regression distinguishable from machine
pressure, and no improvement either.** Single-VM Bender stays level with Erlang
and Go (within about 7%). The 11-lane arm stays about 3.3x Erlang. I would not
read the Go ratios closely, because Go moved the most (1.96x) and has a wide
spread (2235-3159 ms), so it is the weakest control; the Erlang ratios are the
steadier comparison. The Go toolchain also differs by one patch version
(1.27.3 -> 1.27.4). On Nov 9 the same caution applied: that report treated
differences under about 1.5x as ties on this swap-heavy machine, and this
run's noise is larger.

### On the "6 to 8 seconds" recollection

At 1M, the opt-in 11-lane arm took **7.3 s** now (3 trials, 7.07-7.26 s), inside
the 6-8 s range the user recalled. The slower figures earlier in this session
(about 11.5 s and 14 s) came from a different, since-superseded build: a
default-on-lanes candidate whose handle path was later reworked on master
(P1 pid directory, C inbox, per-lane code cache). Those numbers do not describe
master today. This run did not re-measure that older build, so it does not
quantify the difference beyond this contrast.

### The pre-handle baseline arm was not run

An earlier plan included the saved pre-handle binary (`1.43.0-dev-d230b9bb`) at
batch 16 as an extra arm. It was dropped because the existing runner has no
batch-size arms and the instruction was to run the benchmark, not change it. A
smoke at 20K gave `procs=20000 result=20000 total_ms=135` for that binary, which
is not a timing claim. So this report cannot say whether batch 16 recovers the
older 6.5 s figure on current master. Opt-in batch 16 remains untested here.

## What the data does show

- **Bender single-VM matches Erlang and Go; the 11-lane arm does not.** At 1M,
  l0 is 2.4 s against 2.2 s (Erlang) and 2.4 s (Go). l11 is 7.3 s, three times
  slower, almost all of it spawn (6.1 s against 1.7 s), because a routed
  `proc/spawn` marshals the closure and posts a control message to a lane. On a
  serial chain lanes are overhead, not help. They pay off only with independent
  work, which this benchmark does not contain.
- **`bender-fibers` now works.** On Nov 9 it failed at every size (SIGSEGV or a
  hang to the 600 s cap). Now it passes 3/3 at 10K, 100K, 500K and 1M, at 1.64 s
  for 1M, the fastest actor-style arm. This matches the fix recorded on master
  (ade5f77d..7d9adcd9).
- **Python:** `python-asyncio` is the slowest arm that finishes, 33 s at 1M,
  about 15x Erlang and 14x Go. `python-gen` shows the cost is not the Python
  frame: a bare suspended generator does the same chain in 0.24 s. The remaining
  ~33 us per actor is asyncio's Task, Queue and event-loop layer.
- **Ruby:** `ruby-fiber` takes 7.4 s at 1M, about 4.5x faster than asyncio and
  level with Bender's 11-lane arm. This is flattered by **lazy start**: a Fiber
  gets its stack only when its first message arrives, so almost none are ever
  parked. The faithful eager form is much slower (6.6 s against 0.47 s at 100K)
  and uses about 26 KiB of RSS per fiber at 100K (2.5 GiB), so 1M is not
  feasible on this machine. Threads fail at 10K on the OS thread cap, and
  Ractors (not re-run) time out at 500K and 1M.
- **Memory** at 1M is 1.2-2.6 GiB for every actor-style arm; only `python-gen`
  (a generator floor, not actors) is far lower at 0.24 GiB, and `ruby-fiber` is
  low (1.2 GiB) partly because of lazy start. Per actor, Bender single-VM uses
  about 1.8 KiB, Erlang 2.1, Go 2.5, asyncio 2.7. These RSS figures are affected
  by swap and should not be quoted as exact.

## Comparability caveats

- `spawn_ms` measures different work per runtime. Compare **total** and
  per-unit cost, not spawn alone.
- `python-asyncio` and `ruby-fiber` use one thread: concurrent, not parallel.
  The chain is serial, so cores would not help them anyway.
- `ruby-fiber` is lazy-start (a disclosed advantage); `python-gen` is a floor,
  not actors; thread and ractor arms run at small N only.
- Semantics differ: Go uses unbuffered rendezvous channels, Erlang `!` is
  asynchronous, Bender mailboxes have capacity 8, Python and Ruby use one-slot
  queues. Senders can run ahead in some arms and not others.
- Medians use 3 samples on a machine under heavy swap and load. Treat
  differences under about 1.5x as ties; the l0-vs-Erlang/Go comparison falls in
  that band, the l11 and Python/Ruby gaps do not.
- The loosened noise gate means the "0 noisy" count is not evidence of a quiet
  machine. The per-trial `load1_before` values are in
  [trials.jsonl](trials.jsonl).
- Stock interpreters only: no YJIT, PyPy, uvloop, or free-threaded Python.

## Context from the source audit (read-only, agent-produced)

At HEAD, an unset `BENDER_LANES` is a single VM, because default-on lanes was
reverted by 9bcd95a8. The default spawn batch is 1; batch 16 is opt-in.
Handles carry (lane, pid) with no channel pointer and no per-copy reference
claim, which resolves the ownership defect recorded in the lanes release
decision (P1, ba57d0bf and 7746a1fd). That document still describes the earlier
state in places. Per-spawn cost was not profiled in this run; any statement
about what dominates it would be inference.

## Reproduce

```sh
git worktree add --detach /tmp/bender-wave ae81dee3 && cd /tmp/bender-wave && make -j12
mkdir bench/results/lang-refresh && cp <this dir>/run.py <this dir>/summarize.py bench/results/lang-refresh/
cd bench/results/lang-refresh && python3 run.py --arms bender-procs-l0,bender-procs-l11,bender-fibers,go,erlang,python-asyncio,python-gen,ruby-fiber,ruby-fiber-eager,ruby-thread
python3 summarize.py
```

Use the `run.py` in this directory (with the loosened gate) or the `.orig-verbatim`
copy on a quiet machine.
