# Performance attribution campaign (Phase 4.0; provisional)

**AI-authored measurements and report, at the user’s direction.** **Validity limitation: external workloads resumed during measurements. These are contaminated exploratory results, not valid idle-machine campaign medians, causal attributions, or final prioritization.** No runtime source was changed or committed.

## Method and limits

Clean `git archive HEAD` 9becd458ee44179d96e17899a13790c8ca53954e, which contains 58404330c, built in `/private/tmp/bender-attribution-campaign.W2ubRaht` with `make -j4 NATIVE_EXECUTORS=1`. The archived compare-tuples.py built both AOT arms and SBCL-best FASLs at perf size. The copied FASTA input matched its committed SHA-256. Three serial rounds per case used order plain/native/SBCL-best, reversed on the second round; all 81 outputs and exit codes passed the perf oracle. There were no warmups; three runs do not establish confidence intervals or stable arm choices. SBCL-best means the named harness arm, not the faster of every SBCL implementation. Ratios compare implementations, not isolated runtime cost.

The user approved excluding harness and WindowServer from the idle check. Two preflight checks 60 seconds apart passed with all other processes below 15%: Anton WebContent PID 29648 was identified by `lsof` files in `dev.antoncode.anton/WebKit`; PID 29646 GPU was below 15% at both checks, with no matching cache path established. However later pre-run snapshots show other activity, including Brave 100.8% and corespotlightd 184.9%. Snapshot checks are not continuous. Alternating order does not remove such contention. Per-run load and top-five process snapshots are in [campaign.json](perf-attribution-evidence/campaign.json); raw images, outputs, scripts and samples remain in the temporary root. No claim of idle execution is made.

Each best-arm binary was directly launched and sampled with `sample PID 30 -mayDie` until exit; four independent short revcomp runs were merged. Every sampled output passed the oracle. Counts are all main-thread wall-stack samples including `kevent`, not CPU time. macOS reports only top symbols with at least five observations per sample; the unreported remainder is retained explicitly. Shares are self-symbol counts / total stacks, rounded; `nx_*` is opaque generated code and `run_vm` includes inlined operations. Bucket assignments are approximate symbol-name classifications, not causal costs. Plain best-arm samples are not the same arm as native work profiles. Samples include startup, and coverage varies substantially.

## Exploratory timing (invalid as idle benchmark)

| Program | Best arm | Best Bender s | SBCL-best s | Ratio | Sample stacks |
|---|---|---:|---:|---:|---:|
| fasta | plain | 1.321 | 0.131 | 10.12 | 567 |
| binary-trees | plain | 2.168 | 0.131 | 16.50 | 1662 |
| k-nucleotide | plain | 2.112 | 2.040 | 1.04 | 1551 |
| mandelbrot | native | 0.883 | 0.184 | 4.79 | 621 |
| spectralnorm | native | 23.324 | 1.488 | 15.68 | 20786 |
| nbody | native | 10.675 | 0.314 | 34.02 | 9327 |
| fannkuch | native | 3.132 | 0.259 | 12.11 | 2645 |
| revcomp | plain | 0.361 | 0.090 | 4.01 | 460 |
| regex-redux | native | 1.123 | 0.616 | 1.82 | 727 |

## Self-stack bucket shares (%)

Columns: D dispatch, N native executor, T transition, C call/return, G GC, A allocation, W barriers, M arithmetic, I I/O/string/buffer, P PEG, L libc/system, O other, U unreported. Percentages include scheduler polling and waits, and therefore are not on-CPU percentages. Allocation includes slab lookup and libc allocation/free.

| Program | D | N | T | C | G | A | W | M | I | P | L | O | U |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| fasta | 45.1 | 0.0 | 0.0 | 3.4 | 0.0 | 0.0 | 0.0 | 7.8 | 1.4 | 0.0 | 32.3 | 3.2 | 6.9 |
| binary-trees | 33.5 | 0.0 | 0.0 | 4.7 | 5.5 | 16.1 | 1.4 | 0.0 | 0.0 | 0.0 | 29.8 | 6.0 | 3.1 |
| k-nucleotide | 27.1 | 0.0 | 0.0 | 2.2 | 7.4 | 15.7 | 3.5 | 0.0 | 2.5 | 0.0 | 20.2 | 18.1 | 3.2 |
| mandelbrot | 4.5 | 22.2 | 1.1 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 62.8 | 5.2 | 4.2 |
| spectralnorm | 0.5 | 16.2 | 0.4 | 0.0 | 0.0 | 0.0 | 0.0 | 0.1 | 1.7 | 0.0 | 69.0 | 12.1 | 0.1 |
| nbody | 2.7 | 13.7 | 1.2 | 0.2 | 0.0 | 0.0 | 2.3 | 0.5 | 0.1 | 0.0 | 68.4 | 10.5 | 0.4 |
| fannkuch | 1.5 | 11.5 | 1.6 | 0.3 | 0.0 | 0.0 | 2.9 | 0.0 | 0.0 | 0.0 | 70.7 | 9.8 | 1.7 |
| revcomp | 29.1 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 58.5 | 1.3 | 11.1 |
| regex-redux | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 1.8 | 66.0 | 28.1 | 3.0 | 1.1 |

## Native perf-size work profiles

Counters are instrumentation counts in native arm, not best-arm activity when plain won. GC counts are advisory. Continuations are continuation refusals; vm_exits and native_boundary_exits are distinct reported fields.

| Program | Dispatch | Entries | VM exits | Boundary exits | Continuation refusals | Native ops | Allocations | Barrier calls | Major/minor/fiber/process GC |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| fasta | 137,876,467 | 28,879,284 | 28,703,203 | 5,617,245 | 0 | 236,101,541 | 101,681 | 13,448 | 1/1/4/0 |
| binary-trees | 285,370,985 | 0 | 0 | 0 | 0 | 0 | 14,993,630 | 14,911,666 | 3/1/7/0 |
| k-nucleotide | 150,587,972 | 16,091,282 | 15,979,888 | 8 | 0 | 154,660,019 | 14,007,784 | 28,013,139 | 25/2/140/0 |
| mandelbrot | 51,613,760 | 2,866,388 | 2,560,000 | 2,560,000 | 0 | 1,133,818,616 | 7,719 | 13,142 | 0/0/0/0 |
| spectralnorm | 18,243,189 | 18,242,516 | 66 | 41 | 0 | 12,102,265,768 | 7,728 | 233,146 | 0/0/0/0 |
| nbody | 168,316,810 | 65,276,427 | 54,748,786 | 54,723,649 | 0 | 3,567,790,161 | 7,764 | 375,013,180 | 0/0/0/0 |
| fannkuch | 15,225,862 | 18,857,227 | 13,492,902 | 3,628,801 | 0 | 1,229,541,492 | 7,725 | 177,235,270 | 0/0/0/0 |
| revcomp | 8,288,635 | 8,127,759 | 8,026,583 | 5 | 0 | 108,815,683 | 7,784 | 13,429 | 2/0/0/0 |
| regex-redux | 425 | 33 | 33 | 5 | 0 | 197 | 7,998 | 15,022 | 5/0/0/0 |

## Candidate hotspots per program

Ordered by observed symbol counts, excluding the `kevent` polling path already discussed below; these are investigation candidates, not demonstrated speedups. `nx_*` requires mapping the executor to generated code before claiming a particular numeric bottleneck. See JSON for the top 15 symbol counts and full work profiles.

- **fasta:** `run_vm` 250/567 (44.1%); `fmod` 44/567 (7.8%); `bender_fiber_funcframe` 19/567 (3.4%).
- **binary-trees:** `run_vm` 529/1662 (31.8%); `bender_slab_page_for` 117/1662 (7.0%); `bender_fiber_funcframe` 78/1662 (4.7%).
- **k-nucleotide:** `run_vm` 380/1551 (24.5%); `bender_slab_page_for` 181/1551 (11.7%); `bender_equals` 104/1551 (6.7%).
- **mandelbrot:** `nx_1` 138/621 (22.2%); `run_vm` 28/621 (4.5%); `bender_native_poll` 18/621 (2.9%).
- **spectralnorm:** `nx_3` 1359/20786 (6.5%); `nx_2` 1336/20786 (6.4%); `bender_native_poll` 1211/20786 (5.8%).
- **nbody:** `nx_3` 1223/9327 (13.1%); `bender_native_poll` 348/9327 (3.7%); `native_structure_matches` 264/9327 (2.8%).
- **fannkuch:** `nx_1` 223/2645 (8.4%); `bender_native_poll` 112/2645 (4.2%); `nx_2` 81/2645 (3.1%).
- **revcomp:** `run_vm` 134/460 (29.1%); `bender_equals` 6/460 (1.3%).
- **regex-redux:** `peg_rule` 454/727 (62.4%); `_platform_memcmp` 195/727 (26.8%); `DYLD-STUB$$memcmp` 22/727 (3.0%).

## Event-loop polling and quantum hypothesis

In nbody, the sole sampled main thread contains `bender_loop_fiber → bender_loop1 → bender_loop1_poll_now → bender_loop1_impl → kevent` (6,002/9,327 stacks at `kevent`); spectralnorm similarly has 13,368/20,786, mandelbrot 369/621, fasta 177/567. These are not separate idle worker threads. `src/core/vm.c:330–339` decrements quantum at eligible poll points; `src/core/state.h:489–493` sets 200 call/back-edge polls, not 200 arbitrary dispatches. An exhausted quantum returns INTERRUPT; `src/core/ev.c:2923–2943` requeues and breaks from scheduled execution. The fairness check at `src/core/ev.c:2800–2809` can invoke `bender_loop1_poll_now`; its deadline is `ts_now()` (`src/core/ev.c:3035–3049`), and the kqueue implementation clamps expired intervals (`src/core/ev.c:3665–3696`). This establishes a plausible route from yields to zero-deadline polling, **not one syscall per quantum**: the fair-tick/time gate mediates it. `BENDER_TIMESLICE=0` disables the default quantum (`src/core/vm.c:4293–4303`), changing scheduling fairness. The requested five-pair causal toggle and corresponding samples were not run after external activity was detected; no effect size or CI is claimed.

## Provisional bucket × gap ranking

The requested product is computed mechanically below from contaminated ratio × wall-stack share; it is **not a valid campaign ranking** and is not a predicted payoff. Excludes libc/system, other, and unreported because they are heterogeneous; this exclusion also hides the large scheduler/kevent issue. The pairing uses unlike implementations, and executor/dispatch symbols do not identify root cause. Numeric-specialization hypotheses (Phase C/D) are indicated where numeric executors dominate, but require attribution within generated code.

| Rank | Program | Bucket | Share % | Gap | Product |
|---:|---|---|---:|---:|---:|
| 1 | binary-trees | VM dispatch | 33.5 | 16.50 | 5.52 |
| 2 | nbody | native executors | 13.7 | 34.02 | 4.67 |
| 3 | fasta | VM dispatch | 45.1 | 10.12 | 4.57 |
| 4 | binary-trees | allocation | 16.1 | 16.50 | 2.66 |
| 5 | spectralnorm | native executors | 16.2 | 15.68 | 2.53 |
| 6 | fannkuch | native executors | 11.5 | 12.11 | 1.39 |
| 7 | regex-redux | PEG engine | 66.0 | 1.82 | 1.20 |
| 8 | revcomp | VM dispatch | 29.1 | 4.01 | 1.17 |
| 9 | mandelbrot | native executors | 22.2 | 4.79 | 1.06 |
| 10 | nbody | VM dispatch | 2.7 | 34.02 | 0.93 |
| 11 | binary-trees | GC | 5.5 | 16.50 | 0.90 |
| 12 | fasta | arithmetic/boxing | 7.8 | 10.12 | 0.79 |
| 13 | binary-trees | call/return ladder | 4.7 | 16.50 | 0.77 |
| 14 | nbody | write barriers | 2.3 | 34.02 | 0.77 |
| 15 | nbody | VM/native transitions | 1.2 | 34.02 | 0.40 |

**Investigation priorities, not validated targets:** (1) scheduler quantum/fair-tick polling: large `kevent` wall-stack shares across numeric cases, causal toggle still needed; (2) generic binary-trees VM dispatch/allocation: high sampled `run_vm` and `bender_slab_page_for`, zero native entries; (3) numeric executor internals in nbody/spectralnorm: likely Phase C/D typed/unboxed execution candidate, but generated-symbol self samples alone cannot distinguish arithmetic from guards and other executor work; (4) regex-redux PEG and memcmp; (5) generic fasta VM dispatch and `fmod`. Re-run the entire campaign on a genuinely quiet machine, record load around each trial, and run the quantum intervention before drawing causal conclusions.
