# Spawn batching: creation-fenced wave diagnostic

Runtime source: `eb5117ed`; fresh `make clean; make -j12`, default `-O2 -g`, native executors disabled. `BENDER_LANES=11`, `BENDER_NO_PROFILE=1`; no inherited BENDER profiling variables were set. No runtime behavior changes in this experiment.

Three fresh-process runs per setting, rotating batch order 1/4/16 each replicate; original followed by fenced. Raw stdout/stderr, result validation, RSS and swap-before are in `runs.json`. Values below are independent medians per column, NOT one selected run, so rounded phase medians need not add to median total. Ranges are min–max, not confidence intervals. Timing excludes lane shutdown; external RSS includes the process lifetime.

## Original one-shot wave (unchanged)

| N | batch | spawn ms | wave ms | total ms (range) | RSS MiB median |
|---:|---:|---:|---:|---:|---:|
| 100,000 | 1 | 854.0 | 142.0 | 996.0 (975–1002) | 327.1 |
| 100,000 | 4 | 485.0 | 169.0 | 654.0 (617–802) | 351.1 |
| 100,000 | 16 | 249.0 | 398.0 | 647.0 (630–668) | 362.2 |
| 200,000 | 1 | 1498.0 | 480.0 | 2006.0 (1788–3046) | 631.6 |
| 200,000 | 4 | 1012.0 | 365.0 | 1377.0 (1317–1564) | 706.0 |
| 200,000 | 16 | 732.0 | 370.0 | 1130.0 (1102–1151) | 725.2 |
| 500,000 | 1 | 5311.0 | 1147.0 | 6691.0 (5749–6740) | 1329.3 |
| 500,000 | 4 | 2617.0 | 1199.0 | 3816.0 (3634–4729) | 1414.7 |
| 500,000 | 16 | 2366.0 | 1233.0 | 3554.0 (3492–4148) | 1426.5 |

## Construction-fenced sibling

One extra sentinel lexically captures the final head PID. We check same nominal lane/control channel and exclude `:steal`. FIFO dispatch plus sentinel execution means previous chain spawn requests were constructed. `submit_ms` ends at producer spawn returns; `fence_ms` includes sentinel spawn/dispatch/ack overhead and any outstanding work; `ready_wave_ms` starts afterward. The fence does NOT establish every actor has reached recv or completed lazy setup. Original chain actor bodies/capacities remain unchanged. This is a separate diagnostic, not a substituted cross-runtime benchmark.

| N | batch | submit ms | fence ms (range) | post-fence wave ms (range) | total ms |
|---:|---:|---:|---:|---:|---:|
| 100,000 | 1 | 839.4 | 0.109 (0.101–0.114) | 131.9 (127.1–137.5) | 970.9 |
| 100,000 | 4 | 482.9 | 28.394 (27.840–28.547) | 140.0 (126.8–188.1) | 651.3 |
| 100,000 | 16 | 251.6 | 230.259 (216.493–250.363) | 147.6 (143.3–156.5) | 629.5 |
| 200,000 | 1 | 1469.0 | 0.107 (0.096–0.122) | 307.0 (295.9–360.6) | 1776.1 |
| 200,000 | 4 | 1083.1 | 40.535 (34.795–107.458) | 366.2 (329.1–384.7) | 1542.5 |
| 200,000 | 16 | 659.4 | 118.828 (83.778–513.148) | 346.0 (317.1–357.7) | 1092.5 |
| 500,000 | 1 | 5070.8 | 0.142 (0.125–1.537) | 1128.0 (854.3–1344.8) | 6415.7 |
| 500,000 | 4 | 2542.0 | 35.013 (28.974–60.260) | 1164.9 (816.3–1216.6) | 3716.8 |
| 500,000 | 16 | 2505.3 | 93.033 (0.562–98.226) | 1198.5 (1092.2–1235.4) | 3741.2 |

## Interpretation and limits

- All 54 recorded runs passed `result == N`; 16 small smoke cases each passed for fenced and warm diagnostics (N=0/1/17/33, batch=1/2/16/64). These are workload correctness checks, not full lifecycle/cancellation validation.
- At 100K, the large batch16 wave interval substantially shrinks when outstanding construction/scheduling is moved into an explicit fence interval. Startup phase overlap is an important contributor, not evidence of a 2.7x steady-state messaging regression.
- Post-fence traversal still includes first-resume/mailbox setup, scheduling, GC and actor completion. The residual difference and broad large-N ranges do not establish messaging parity or identify cache/GC causes.
- Batch1→4 changes both batching and polling cadence (4→16 calls). Configurations >=16 are effectively capped at 16 by forced periodic flush. They are not a clean independent batch-size-only experiment.
- Both baseline and eager batching independently marshal each spawn and reset seen_defs. Lost cross-spawn funcdef deduplication cannot explain their difference. The invalid deferred-marshal prototype is not the baseline.
- Swap was high throughout (exact values per sample); RSS/latency are noisy and no new retained-bytes-per-proc or cross-runtime ratio is inferred.
- The initial 1M original batch1 run exceeded 180s; the wrapper timeout killed `/usr/bin/time` but left the Bender child, which was then identified and terminated explicitly. No completed result was recorded for that attempt. Bounded process-group retries are stored separately in `million-retry.json`.
- An earlier two-traversal experiment is stored under `../spawn-batch-warm-eb5117ed/runs.json`. At 100K its first wave took ~3.2–3.6s, far above the original workload: actors remain live and GC/lifetime effects differ. It is explicitly not direct proof about the original wave. The sweep was stopped before larger sizes rather than expanding a distorted workload.

## 1M bounded retry (one sample per setting, not medians)

| batch | original spawn / wave / total ms | original process outcome | fenced submit / fence / post-fence wave / total ms |
|---:|---|---|---|
| 1 | 9794 / 1701 / 11496 | correct result, clean exit | 9980.7 / 29.6 / 2719.9 / 12730.3 |
| 4 | 4550 / 2167 / 6717 | timings emitted; 60s timeout after summary, not clean exit | 4840.5 / 32.6 / 2366.1 / 7239.2 |
| 16 | 4615 / 2451 / 7066 | timings emitted; 60s timeout after summary, not clean exit | 4555.7 / 151.5 / 2412.2 / 7119.5 |

All three fenced retries produced result=N and exited cleanly. Original batch4/16 emitted valid-looking phase summaries, but failed the bounded clean-exit gate; **do not treat these as fully passing benchmark runs or use their totals as an accepted speedup**. The timeout occurs after the phase summary (which is before lanes-stop); its cause needs a separate shutdown/lifecycle reproducer. The first baseline attempt had no completed result and is separately disclosed above. No 1M min-of-three claim is made.

## Verification scope

`checks.json` records passing proc-spawn-return at batch1/16, suite-lanes (density skipped) at batch16, suite-lane-chan at batch16, and 32 small diagnostic cases. The fresh default build succeeded with existing compiler warnings. Runtime C executable tokens are unchanged; proc.c edits are comments only. `git diff --check` passed.

Ripwire edit-check reports unchanged spawn signature. Quality-delta gates=0; raw measurement JSON is flagged as new-symbol verbosity and a minor self-churn comment finding remains. Test-gate cannot index .ben benchmarks and reports a broad untested C blast radius; it is **not a green full-runtime validation gate**. Focused workload checks above are the verification performed for this diagnostic/comment-only change. No general cancellation, teardown, :steal or concurrency-safety claim is made.

## Reproduce

```sh
make clean && make -j12
for batch in 1 4 16; do
  BENDER_LANES=11 BENDER_SPAWN_BATCH=$batch BENDER_NO_PROFILE=1 \
    ./build/bender bench/cross-runtime/wave.ben 100000
  BENDER_LANES=11 BENDER_SPAWN_BATCH=$batch BENDER_NO_PROFILE=1 \
    ./build/bender bench/cross-runtime/wave-fenced.ben 100000
done
```

Repeat in fresh processes with rotated order at 100000, 200000, 500000 and (with a bounded process-group timeout) 1000000. Clear explicit profiling environment variables if set. Keep every run; do not silently discard timeouts.

## Decision

Keep batching opt-in, unchanged. No production runtime optimization is justified by the prior funcdef-dedup explanation; that hypothesis is refuted by source. This change adds diagnostics and corrects interpretation, not a new spawn implementation. Next runtime work should profile outstanding lane startup versus first-resume/GC and validate pending-batch teardown/cancellation ownership before considering a default change.
