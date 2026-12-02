# One-million-fiber trampoline wave

AI-authored benchmark screen under user direction. It runs the unmodified
[`wave-fiber.ben`](../../cross-runtime/wave-fiber.ben). The script creates *N*
VM-local `ev/go` fibers and *N* upstream capacity-one channels, plus the sink
channel. One token starts at zero; each fiber takes it, increments it and gives
it to the next channel. The script asserts the exact output
`fibers=1000000 result=1000000`. This is a serial dependency chain, not a
parallelism test, a `proc/spawn` mailbox wave or a tight loop in one fiber.

## Results

All 16 timed runs and both untimed witness runs exited cleanly with the
exact million-hop result. The specialized driver was selected, but the
counter witness recorded **zero frame restarts**.

| Metric | Off median | On median | Paired on/off (exploratory 95% interval) |
|---|---:|---:|---:|
| Spawn | 1,039.5 ms | 1,033.5 ms | 0.973 (0.932–1.016) |
| Wave | 538.5 ms | 449.5 ms | 0.824 (0.621–1.094) |
| Script total | 1,574.5 ms | 1,478.5 ms | 0.919 (0.814–1.037) |
| Process wall | 1.830 s | 1.636 s | 0.906 (0.820–1.002) |

On had the lower script total in six of eight pairs: all four off-first
pairs and two of four on-first pairs. The intervals include no change.
Neither the lower on median nor any plausible difference between the
ordinary and specialized driver bodies measures a frame-reuse speedup.

| Untimed witness, one million fibers | Off | On |
|---|---:|---:|
| Root driver calls | 1 | 1 |
| Specialized C function entries | 0 | 15,076 |
| Scheduler resumes | 2,015,077 | 2,015,077 |
| Event-wait returns | 1,000,001 | 1,000,001 |
| Normal completions | 1,000,001 | 1,000,001 |
| Quantum requeues | 15,075 | 15,075 |
| Uncontested quantum requeues | 0 | 0 |
| C-frame restarts | 0 | 0 |

The panel took 32 seconds on a 16 GiB Mac14,10. Highest per-process RSS
was 1,871,872,000 bytes (1.74 GiB); the host's memory-pressure free
indicator stayed at or above 35% before launches and swap usage stayed
at 6,128.31 MiB. [Raw trials, counters, build hashes and host samples](results.json).

### Separate proc wave witness (unscored)

[`wave.ben`](../../cross-runtime/wave.ben), the exact source from
[`wave-aot-9ec05ede`](../../results/wave-aot-9ec05ede/README.md), uses
`proc/spawn` and capacity-eight mailboxes for one million incrementing actors
plus a sink proc, rather than `ev/go` and capacity-one channels. With lanes
disabled, the same diagnostic CLI returned `procs=1000000 result=1000000` and
exited cleanly in both modes. On entered the specialized driver body 30,152
times, but all 30,151 quantum requeues were contested in each mode, so
neither mode restarted a frame. The [proc receipt](proc-witness.json) contains
only diagnostic counts, correctness and resource evidence, not timings.
Reproduce with `python3 -I bench/micro/trampoline-wave-screen/run.py --proc-witness`.

## What the toggle does

The CLI enters `bender_loop_fiber`. A build with `BENDER_ROOT_TURN_REUSE`
uses the ordinary loop with `BENDER_ROOT_TURN_REUSE=0` in the environment or
the specialized root driver with `=1`. That driver can reuse a scheduler C
frame after an uncontested quantum requeue and its poll epilogue; it does
not eliminate a fiber switch or coalesce channel operations. In the wave,
the spawning fiber shares the queue with the newly started fibers, and a
channel wait or completion is not a quantum expiration. Selecting the
specialized driver and performing a frame restart are different events.

The [quiet-pi scratch prototype](../pi-sum/quiet-renewal.md) instead avoids
physical fiber-to-host-to-fiber switches while replaying the original quantum.
It requires a privately designated AOT root, an authenticated terminal native
poll and no competing ready work. This interpreted script has no private
entry or tagged native poll. Neither a channel wakeup nor a fiber completion
qualifies. No timing is attributed to that scratch optimization, and no
substitute workload is used.

## Reproduce

From the repository root on macOS, using an up-to-date `build/bender_boot`
for the source revision (or use `build.py --boot /path/to/bender_boot`):

```sh
make build/bender_boot
python3 -I bench/micro/trampoline-wave-screen/build.py
python3 -I bench/micro/trampoline-wave-screen/run.py --smoke
python3 -I bench/micro/trampoline-wave-screen/run.py --out bench/micro/trampoline-wave-screen/repeat.json
```

The private build uses the Make CLI's `-O2` flags with both build options
enabled. Artifacts are local to `.build/`; tracked runtime sources and the
regular CLI are not replaced. Timed arms use the very same executable with
`BENDER_NO_PROFILE=1` and `BENDER_LANES=0`. Each pair receives the same
`BENDER_HASHSEED` (only used in PRF builds). Eight pairs alternate order,
with no concurrent trials. A separate instrumented binary
runs once per setting at the same size; its timings are not scored. Counters
are lane-zero scheduler dispatch outcomes and restart decisions, not a
separate measure of VM stack switches.

The unchanged script prints rounded milliseconds; the wave phase includes
channel handoff, dispatch and any initial starts/parking not done in spawn.
Wall time includes CLI startup and exit. The median and exploratory paired
95% log-*t* interval summarize each metric independently. Darwin `wait4`
supplies per-process maximum RSS; a 100 ms sampler enforces a 3 GiB guard.
The runner also checks the host memory-pressure indicator before each launch,
caps each process at 120 seconds and verifies exact output and clean exit.

The repository's [post-fix evidence](../../results/cross-runtime-wave-dd1d66e8/README.md#wave-fiber-regression)
already recorded 1.852 s and 1.77 GB peak at this size. The earlier
[wall-cap failure](../../cross-runtime/wave-scale-results.md#two-distinct-failures-not-one)
was not a current memory requirement. The upgrade to one million was gated
by the separate [100,000-fiber smoke test](smoke.json).
