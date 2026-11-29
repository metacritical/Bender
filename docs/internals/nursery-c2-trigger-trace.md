# C2 actual trigger trace (AI-authored)

Baseline f7e13e2ad; isolated git archive with local metadata. Experimental compile flag `BENDER_GC_TRIGGER_POLICY=1`; runtime `BENDER_GC_TRIGGER=legacy|object|object+backing|object+backing+fiber`. Both defaults retain legacy. Explicit gcpressure is included in every experimental mask; wrap/external excluded. No nursery exists, promotions zero. Invalid mode falls back to legacy. Checked overflow forces collection rather than reporting not-due.

## Measurement contract

Single-VM BENDER_LANES=0, same immutable /tmp/c2-policy executable. TASK_VM_INFO samples each 4096 spawned procs and at exit; phys_footprint peaks are sampled lower bounds, not guaranteed lifetime maxima. RSS is getrusage maximum. Concurrent builds/compression can affect RSS; no wall-clock acceptance metric. Plain parked, spawn-exit and wave N=1,000,000; isolated parked N=100,000 per orchestrator instruction to avoid ~18GB resident footprint. Thus isolated results are NOT a 1M acceptance result. Parked fixtures append os/exit after resident observation to avoid hanging event loop.

Minor column is global minor entry count only. Existing scoped owned counters are printed before each major but do not provide final count or positions; full scoped-minor schedule remains an unmet evidence requirement. Tree major position is expressed by legacy pressure because spawned count is zero.

| Mode / panel | Global minor | Major | Peak RSS B | Sampled physical footprint B | Physical B/proc (absolute) | Major spawned positions |
|---|---:|---:|---:|---:|---:|---|
| legacy-isolated | 0 | 3 | 1783300096 | 1800701608 | 18007.02 | 1821,16383,89344 |
| legacy-parked | 0 | 4 | 1453981696 | 1745077928 | 1745.08 | 2285,19653,103406,512940 |
| legacy-spawn | 0 | 4 | 1545715712 | 1745159824 | — | 2300,19719,103729,514581 |
| legacy-tree | 1 | 3 | 449806336 | 284066488 | — | 0,0,0 |
| legacy-wave | 0 | 4 | 1796227072 | 1748108992 | — | 2197,20018,115990,616940 |
| object+backing+fiber-isolated | 0 | 2 | 1804288000 | 1804535488 | 18045.35 | 2206,19788 |
| object+backing+fiber-parked | 0 | 4 | 1709342720 | 1736885952 | 1736.89 | 2957,25954,147042,794489 |
| object+backing+fiber-spawn | 0 | 4 | 1700282368 | 1744094888 | — | 2972,26024,147404,796430 |
| object+backing+fiber-tree | 1 | 3 | 457621504 | 228360912 | — | 0,0,0 |
| object+backing+fiber-wave | 0 | 4 | 1843298304 | 1746077328 | — | 2819,26243,163525,977303 |
| object+backing-isolated | 0 | 2 | 1798144000 | 1803912896 | 18039.13 | 2640,25941 |
| object+backing-parked | 0 | 3 | 1729003520 | 1745503912 | 1745.50 | 3787,37425,255487 |
| object+backing-spawn | 0 | 3 | 1809268736 | 1746011816 | — | 3803,37516,256066 |
| object+backing-tree | 1 | 3 | 457703424 | 218235600 | — | 0,0,0 |
| object+backing-wave | 0 | 3 | 1819213824 | 1757677200 | — | 3687,39785,304998 |
| object-isolated | 0 | 2 | 1805189120 | 1804388032 | 18043.88 | 2666,26279 |
| object-parked | 0 | 3 | 1734361088 | 1741276840 | 1741.28 | 3823,38189,262161 |
| object-spawn | 0 | 3 | 1762885632 | 1757447824 | — | 3839,38280,262740 |
| object-tree | 2 | 2 | 425672704 | 558695216 | — | 0,0 |
| object-wave | 0 | 3 | 1781743616 | 1760954024 | — | 3688,39790,305035 |

Physical B/proc above is absolute footprint/N, not a baseline-subtracted marginal slope. Exact raw stdout and stderr: `/tmp/c2-panels/<mode>-<panel>.out` and `.err`. Timings in original benchmark output are preserved as raw evidence but not used.

## Gate decision and mechanism

| Policy | Spawn / parked / wave major counts | Isolated 100k major count | Largest measured 1M RSS change | Isolated physical B/proc change | Default gate |
|---|---|---:|---:|---:|---|
| legacy | 4 / 4 / 4 | 3 | baseline | baseline | Retain existing default; no new-policy acceptance claim |
| object | 3 / 3 / 3 | 2 | +19.28% (parked) | +0.20% | FAIL: counts and RSS |
| object+backing | 3 / 3 / 3 | 2 | +18.92% (parked) | +0.18% | FAIL: counts and RSS |
| object+backing+fiber | 4 / 4 / 4 | 2 | +17.56% (parked) | +0.21% | FAIL: RSS; isolated count mismatch at 100k |

All modes successfully constructed the plain million-proc panels and wave returned 1,000,000. This preserves reachability of the million-proc property, not the user's exact-schedule/resource acceptance gate. The 100k isolated comparison cannot certify the 1M isolated hard gate. No new default is justified.

Object-only charges roughly 66–70% of legacy pressure, so thresholds are crossed later. Fewer majors and different survivor snapshots then change subsequent thresholds too; this is a real feedback schedule, not an oracle projection. Object-only tree16 runs two majors/two global minors instead of three/one. Its measured RSS falls 5.37%, but sampled physical footprint rises 96.68% (558,695,216 versus 284,066,488 B). Compression/resident-page eviction under concurrent builds explains why RSS alone must not be read as total memory improvement; the experiment does not establish a stable magnitude or isolated causal RSS cost.

Array backing matters strongly on binary-trees: including it restores three majors/one global minor (though boundaries differ). Spawn's backing is a small driver-array contribution; including backing without fiber bytes still leaves three majors at 1M. Fiber stack/frame charges restore four majors on the plain 1M panels, but do not restore positions. WRAP allocations remain excluded by all experimental masks: at the legacy first spawn major they account for 795,632 of 4,194,464 bytes (~19%), and at the fourth 58,033,984 of 547,629,305 (~11%); around 14% is a useful mid-run characterization, not a constant. Thus even object+backing+fiber omits a substantial legacy charge. Explicit pressure remains included as a separate compatibility choice in this scratch arm.

Parked procs are deliberately alive; their extra residency is not evidence of dead-proc accumulation. Spawn-exit completes without a post-exit forced major. Fewer majors can defer reclamation of dead procs on churn workloads, but these panels do not directly establish a dead-proc retention bound. No such bound should be inferred from them.

**Recommendation / C2 resolution: keep legacy pressure as the trigger.** Do not land the experimental policy-switch code. Backing, stacks/frames, wrap and explicit pressure retain their current next_collection charges. For N7a, nursery allocations should still charge next_collection when born even if nursery pages are reclaimed before promotion; do not subtract reclaimed bytes or switch to promotion-only pressure without a new explicit user decision and schedule proof.

## Verification and evidence limits

- Default `make test`: PASS (exit 0).
- Nonlegacy GC suites (`test/suite-gc-*.ben` plus process-heaps), HEAP_VERIFY and GC_VERIFY together, arena=0 and 1: PASS for each of the three modes (six matrix cells).
- `make test-gc-trigger`: PASS; one actual maybe_collect major per mode after selected-category threshold crossing, with excluded-category non-trigger assertion and major reset assertion.
- Deterministic arithmetic program stdout: equal in all four modes. All tree16 stdout files match; wave returns the same exact result. Spawn benchmark stdout contains original timings and is not byte-identical by design.
- `tools/asan-arena.sh`: PASS 16/16 arena off and 16/16 arena on, default build only. Nonlegacy ASan matrix was NOT run.
- Callback generated-source correspondence: PASS. `git diff --check`: PASS.
- Compile-off default __text matches reconstructed archived baseline exactly: 700,220 bytes, SHA256 `aaadb805211211259460e37efc9cd42791fcf1bed24bf9bc942f8f0af577ec66`, both -O2. Safe-point hook physical line counts retained.
- Golden first attempt was invalidated by concurrent make artifact regeneration (truncated amalgamation); retry with immutable prerequisites and GIT_DIR set to the real repository: PASS, 492 cases byte-identical against HEAD. No source defect inferred from that artifact race.
- Unmet requirements: final scoped-minor counts and positions; exact positions of global minors beyond their entry pressure logs; marginal baseline-subtracted TASK_VM_INFO bytes/proc; isolated 1M resource acceptance; nonlegacy ASan coverage. These gaps prohibit any acceptance claim, independently of already failed gates.

## Exact stdout (including original benchmark timing text)

### legacy-isolated
```text
procs=100000 alive=100000
```

### legacy-parked
```text
procs=1000000 alive=1000000
```

### legacy-spawn
```text
=== SPAWN phase (live set growing) ===
  live=100000 per-spawn-us=4.63
  live=200000 per-spawn-us=6.28
  live=300000 per-spawn-us=4.62
  live=400000 per-spawn-us=9.43
  live=500000 per-spawn-us=5.76
  live=600000 per-spawn-us=14.80
  live=700000 per-spawn-us=7.73
  live=800000 per-spawn-us=5.71
  live=900000 per-spawn-us=4.37
  live=1000000 per-spawn-us=77.38
=== EXIT phase (live set shrinking) ===
  killed=100000 per-exit-us=4.77
  killed=200000 per-exit-us=3.31
  killed=300000 per-exit-us=5.55
  killed=400000 per-exit-us=5.20
  killed=500000 per-exit-us=5.44
  killed=600000 per-exit-us=4.53
  killed=700000 per-exit-us=3.94
  killed=800000 per-exit-us=4.66
  killed=900000 per-exit-us=4.58
  killed=1000000 per-exit-us=7.49
done
```

### legacy-tree
```text
stretch tree of depth 17	 check: 262143
65536	 trees of depth 4	 check: 2031616
16384	 trees of depth 6	 check: 2080768
4096	 trees of depth 8	 check: 2093056
1024	 trees of depth 10	 check: 2096128
256	 trees of depth 12	 check: 2096896
64	 trees of depth 14	 check: 2097088
16	 trees of depth 16	 check: 2097136
long lived tree of depth 16	 check: 131071
```

### legacy-wave
```text
procs=1000000 result=1000000
```

### object+backing+fiber-isolated
```text
procs=100000 alive=100000
```

### object+backing+fiber-parked
```text
procs=1000000 alive=1000000
```

### object+backing+fiber-spawn
```text
=== SPAWN phase (live set growing) ===
  live=100000 per-spawn-us=3.09
  live=200000 per-spawn-us=4.29
  live=300000 per-spawn-us=2.82
  live=400000 per-spawn-us=4.40
  live=500000 per-spawn-us=2.70
  live=600000 per-spawn-us=2.91
  live=700000 per-spawn-us=2.74
  live=800000 per-spawn-us=10.52
  live=900000 per-spawn-us=2.71
  live=1000000 per-spawn-us=5.97
=== EXIT phase (live set shrinking) ===
  killed=100000 per-exit-us=1.17
  killed=200000 per-exit-us=1.21
  killed=300000 per-exit-us=1.79
  killed=400000 per-exit-us=1.51
  killed=500000 per-exit-us=4.48
  killed=600000 per-exit-us=2.25
  killed=700000 per-exit-us=1.47
  killed=800000 per-exit-us=1.46
  killed=900000 per-exit-us=1.48
  killed=1000000 per-exit-us=1.43
done
```

### object+backing+fiber-tree
```text
stretch tree of depth 17	 check: 262143
65536	 trees of depth 4	 check: 2031616
16384	 trees of depth 6	 check: 2080768
4096	 trees of depth 8	 check: 2093056
1024	 trees of depth 10	 check: 2096128
256	 trees of depth 12	 check: 2096896
64	 trees of depth 14	 check: 2097088
16	 trees of depth 16	 check: 2097136
long lived tree of depth 16	 check: 131071
```

### object+backing+fiber-wave
```text
procs=1000000 result=1000000
```

### object+backing-isolated
```text
procs=100000 alive=100000
```

### object+backing-parked
```text
procs=1000000 alive=1000000
```

### object+backing-spawn
```text
=== SPAWN phase (live set growing) ===
  live=100000 per-spawn-us=2.97
  live=200000 per-spawn-us=3.03
  live=300000 per-spawn-us=4.74
  live=400000 per-spawn-us=3.69
  live=500000 per-spawn-us=2.64
  live=600000 per-spawn-us=2.93
  live=700000 per-spawn-us=2.68
  live=800000 per-spawn-us=2.71
  live=900000 per-spawn-us=2.69
  live=1000000 per-spawn-us=10.14
=== EXIT phase (live set shrinking) ===
  killed=100000 per-exit-us=1.20
  killed=200000 per-exit-us=1.28
  killed=300000 per-exit-us=1.23
  killed=400000 per-exit-us=1.16
  killed=500000 per-exit-us=1.17
  killed=600000 per-exit-us=1.16
  killed=700000 per-exit-us=1.15
  killed=800000 per-exit-us=1.14
  killed=900000 per-exit-us=1.13
  killed=1000000 per-exit-us=1.74
done
```

### object+backing-tree
```text
stretch tree of depth 17	 check: 262143
65536	 trees of depth 4	 check: 2031616
16384	 trees of depth 6	 check: 2080768
4096	 trees of depth 8	 check: 2093056
1024	 trees of depth 10	 check: 2096128
256	 trees of depth 12	 check: 2096896
64	 trees of depth 14	 check: 2097088
16	 trees of depth 16	 check: 2097136
long lived tree of depth 16	 check: 131071
```

### object+backing-wave
```text
procs=1000000 result=1000000
```

### object-isolated
```text
procs=100000 alive=100000
```

### object-parked
```text
procs=1000000 alive=1000000
```

### object-spawn
```text
=== SPAWN phase (live set growing) ===
  live=100000 per-spawn-us=3.37
  live=200000 per-spawn-us=4.10
  live=300000 per-spawn-us=4.52
  live=400000 per-spawn-us=3.89
  live=500000 per-spawn-us=2.72
  live=600000 per-spawn-us=2.95
  live=700000 per-spawn-us=2.80
  live=800000 per-spawn-us=2.74
  live=900000 per-spawn-us=2.74
  live=1000000 per-spawn-us=16.43
=== EXIT phase (live set shrinking) ===
  killed=100000 per-exit-us=1.14
  killed=200000 per-exit-us=1.11
  killed=300000 per-exit-us=1.20
  killed=400000 per-exit-us=1.16
  killed=500000 per-exit-us=1.19
  killed=600000 per-exit-us=1.23
  killed=700000 per-exit-us=1.28
  killed=800000 per-exit-us=1.23
  killed=900000 per-exit-us=1.17
  killed=1000000 per-exit-us=1.22
done
```

### object-tree
```text
stretch tree of depth 17	 check: 262143
65536	 trees of depth 4	 check: 2031616
16384	 trees of depth 6	 check: 2080768
4096	 trees of depth 8	 check: 2093056
1024	 trees of depth 10	 check: 2096128
256	 trees of depth 12	 check: 2096896
64	 trees of depth 14	 check: 2097088
16	 trees of depth 16	 check: 2097136
long lived tree of depth 16	 check: 131071
```

### object-wave
```text
procs=1000000 result=1000000
```

