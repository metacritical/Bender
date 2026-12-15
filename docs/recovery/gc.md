# Garbage collection and process spawn

AI-authored recovery notes. [Branch map and common gates](README.md).
Start with the [GC module map](../internals/gc-module-map.md), [nursery
design](../internals/gc-nursery-design.md) and [generational design §6.6](../internals/gc-generational-step5-design.md#66-kill-criteria).

## G1

**Landed boundary:** unlisted nursery pages, per-class bump allocation,
generational minors and second-survival tenure through `dcb3e29de`. The 5.5
verification covered 290 suites/examples, barrier mutants and ASan. It does
not certify the next pacing policy. Keep the generational kill switch and
both arena settings as controls.

### 3a

`a2e621240` admits young tables and function environments. The old
`suite-native-fiber` failure was fixed at `4e8a3b7f0`; the remaining failure
is fresh-claim attribution in `test/suite-process-heaps.ben` near line 44.
Run that suite first with `BENDER_LANES=0` and `11`. Trace the table's
allocation owner, transfer to the claiming fiber, cursor synchronization
and later promotion in `gc_young_alloc.h` and `gc_young_pages.c`. Include
a preexisting shared table as a negative control. Require correct ownership
and lifetime through minor, major and owner death before repeating the
neutral performance comparison. Do not weaken the owner assertion.

### 3b

Wait for [G2](#g2). Start buffers separately from callback-bearing
abstracts. Identify backing storage, growth, external-memory charging and
release paths in `src/core/` and give each an explicit eligibility rule.
Keep unsupported owners on the listed path. Test empty, grown, spilled,
surviving, dead and resurrected cases; require exactly one teardown and
matching live/charged bytes in both arenas, including failed construction.

### 4

After Step 5, extend the proven nursery path to proc and strict fibers.
Audit ownership in `proc_spawn.c`, `fiber.c`, `gc_collect_scoped.c` and
`gc_teardown.c`. Publish cursors before a switch or collection; never
inherit an old process's slots, log or page ownership on PID reuse.
Exercise `suite-proc-strict-recycle.ben`, `suite-gc-strict-slot-reuse.ben`,
`suite-process-heaps.ben` and `suite-gc-proc-chain-depth.ben` under
`test/`, then require the [spawn](#spawn) fences and K5 again.

## 5.6

The [comparison runner](../internals/gc-qualification.md) is available
independently of the runtime at `7a56b8382`. The AI-run smoke check at
`56e5d9411` used the same `baa58271b` compiler and archive on both sides.
Nsieve and print passed in native and VM modes, as did the separate 100K
RSS-flat registry and PID witness. This checks the runner, not GC 5.6 costs.

**Do first.** Recover the measured candidate `834482ced` and its evidence
with `git show 8e7bb75ca:docs/internals/gc-qualification.md`. The old
`74e566d9c` is a reproducer only. `gc_trigger.h` and `vm_gc_gate_impl.h`
must saturate arithmetic, use 3 MiB plus work for full scoped pacing
and retain 8 MiB plus live pressure in global mode. Tenure and pacing are
independent. Keep cross-fiber remembered roots, reread relocated callback
vectors, prune OLD containers only when logs cover their young children,
and drain pending weak lists after quarantine.

From a fresh candidate on macOS with Python 3.10+, command line developer
tools, `/usr/bin/time -l` and at least 3 GB free for process tests:

```sh
base="$PWD/../gc-55"
git worktree add --detach "$base" baa58271b
make -C "$base" -j2 NATIVE_EXECUTORS=1 </dev/null
make -j2 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 test-nursery-pacing-policy test-nursery-pacing-variants </dev/null
make NATIVE_EXECUTORS=1 test-vm-gc-gate-live test-vm-gc-gate-global test-gc-xfb-asan </dev/null
make NATIVE_EXECUTORS=1 check-gc-pair GC_BASE="$base" GC_OUT=build/gc-kernels </dev/null
make NATIVE_EXECUTORS=1 check-gc-pair GC_BASE="$base" GC_OUT=build/gc-procs ARGS=--processes </dev/null
```

Use **new output directories** each time. `results.json` indicates a
completed output/witness check. Read individual rows before deciding:

* **K2 passed at `834482ced`.** Native trees 117.08→66.69 MiB and Merkle
  trees 142.83→85.77 MiB, below the design's 85/110 MB limits. Across
  48 pairs summed instructions fell 3.03%. Thirty extended pairs fell
  3.07%, or 3.82% excluding record variants. Native/VM extended peak
  sums fell 28.82%/28.13%. Native tree instructions rose 3.01–6.45%
  alongside minor counts rising 10→98/99 and 15→153. Isolate survivor
  stamping; preserve the RSS gain when changing cadence.
* **K3 initial outlier.** Native Fibonacci +4,996,290 instructions (+5.00%);
  identical `6765`, five majors, zero minors, 956,016 promoted bytes,
  11,869 tenured blocks. Five matched repeats with
  `ARGS='--only perf-recursion_fibonacci'` did not reproduce it. If a
  >3% regression recurs, alternate warmed
  retained images ABBA, repeat both arms with `BENDER_NATIVE_FORCE_DEOPT=1`,
  then count recursive admission, guard refusals and VM exits. Vary repeat
  count while keeping five majors. Separate constant startup from per-call
  work. Two extra admission instructions alone do not account for the gap.
* **K5 unresolved.** All seven output pairs passed. RSS-flat 400K rose
  29.58→51.61 MiB while 100K fell 47.47→27.09. Both ended at 139 worker
  blocks, 16 pages, one PID, but transient live blocks reached 18,077 vs
  269. Reproduce the five repeats with `ARGS='--processes --only rss-flat-100000
  rss-flat-200000 rss-flat-400000'`. Align peaks with spawn/kill buckets,
  queue depth, major count and retained pages. If regression persists apply
  the design's root/`ev/go` restriction until Step 4, then remeasure.

### GC-only repeats

The AI-run 2026-12-15 follow-up compared `834482ced` to `baa58271b`
without the spawn branch. All 25 pairs passed the runner. Percentages are
medians of five individual tip/base changes; the initial panel is excluded.

| Case | Instructions Δ | Peak RSS Δ | Range of peak RSS changes |
|---|---:|---:|---:|
| Fibonacci native | +0.03% | +0.43% | −1.01% to +1.31% |
| Fibonacci VM | +0.41% | +0.26% | −0.67% to +1.34% |
| RSS-flat 100K | −0.23% | −8.94% | −9.19% to −8.17% |
| RSS-flat 200K | −0.52% | −8.80% | −9.32% to +72.99% |
| RSS-flat 400K | −0.60% | −8.65% | −10.54% to −8.48% |

Native Fibonacci instruction changes ranged from −2.55% to +0.29%.
The 400K spike disappeared in these five repeats, but the 200K outlier
had 75 majors versus 92 in the paired control. In
`addenda/gc-repeats-834482ced/gc-repeat-rss-1/rss-flat-200000-process-tip.err`,
worker lane 1 major 59 retained 18,049 blocks on 862 pages, raising
`threshold_after` from 4,355,072 to 22,676,480 bytes. Major 60 followed
12,468 spawns later and retained 157 blocks; major 61 repeated the spike.
The other four 200K tips peaked at 157–325 post-major worker blocks.
All five ended at 139 blocks and 16 pages. Inspect queue and root ownership
around spawns 141,099–156,127 before changing thresholds. This isolates a
transient pattern, not its cause. Do not substitute these GC-only repeats
for the [combined spawn comparison](#spawn).

**Combined investigation only.** `69332199d` joins `cb3c4c8da`,
`399fae1aa` (evidence), `8e7bb75ca` (ASan fixture) and `02a4bcfad`
(first-use race). `5eb227fd8` was already present. `f92f1dfee` adds
the [backlog probe](#spawn). Qualify that combined tree:

```sh
make NATIVE_EXECUTORS=1 test-gc-scoped-mode test-gc-scoped-mode-tsan </dev/null
make NATIVE_EXECUTORS=1 test-gc-young-pages test-gc-young-pages-asan </dev/null
make NATIVE_EXECUTORS=1 test-gc-promotion-route test-gc-promotion-aging test-gc-promotion-gate </dev/null
BENDER_GC_SCOPED_FULLROOTS=0 make NATIVE_EXECUTORS=1 test-gc-promotion-aging test-gc-promotion-gate </dev/null
```

TSan reproduced the first-use race on the parent and passed corrected
full/global/narrow modes. Windows and Plan 9 runtime coverage is pending.
ASan poisoning must force zero inline births; normal builds require >900
per 1,000. Historical `suite-quantum-auto.ben:58` passed 63/63 isolated;
`test-tvec.c:209` hit `t_big <= limit` under verification. Rerun both
independently on the new tip if seen. Require full ordinary/verifier
suites, GCC, inline, goldens and all paired gates on that tip.

## 5.7

Wait for one documented default cycle with 5.6 enabled. Inventory each
page gate and dirty write against all minor, major, scoped, global and
kill-switch readers. Remove only proven inert writes in small patches.
Run barrier mutants plus `test-gc-gen-barrier`, nursery, page-cache parity
and the entire 5.6 matrix. A missed OLD→young edge or changed fallback
schedule blocks removal.

**Tenure follow-up:** handle proc handles and abstracts with no `gcmark`
separately. Audit indirect roots, external ownership and finalization
before adding either eligibility bit in `gc_gen_old.c`. Require second
survival, late-child mutation, major reset, remote PID lifetime and a
negative test for an abstract with a mark callback.

## Spawn

`862580032` covers remote supervisor delivery, listener release after
yield, driven-root unwind on panic (`c51dd1314`) and generation-checked
retirement of a dead local PID. Never retire a remote handle as local.
`cb3c4c8da` combines this with `5eb227fd8`. The 2026-12-15 AI-run
qualification passed all 26 commands: build, verifier smoke including
embedding, ten suites each at lanes 0/11, 542 byte-identical goldens
against `baa58271b`, normal and verifier `make NATIVE_EXECUTORS=1
TEST_JOBS=6 test </dev/null`, and the seven-case process comparison.
These results precede the separate first-use race and ASan fixture fixes.

**K5 blocked.** One whole-process pair per row against `834482ced`
isolates the spawn changes. RSS is the process peak, not retained memory.
All seven output witnesses passed. No quiet-time claim.

| Workload | Instructions Δ | Peak MiB base → tip | Majors base → tip |
|---|---:|---:|---:|
| RSS-flat 100K | −19.86% | 51.19 → 80.78 | 36 → 13 |
| RSS-flat 200K | −21.99% | 26.75 → 90.61 | 92 → 20 |
| RSS-flat 400K | −22.89% | 26.94 → 80.88 | 181 → 32 |
| Spawn/exit 200K | −12.09% | 354.97 → 276.00 | 3 → 3 |
| Local wave 1M | −20.45% | 1784.36 → 1370.50 | 4 → 4 |
| Routed wave 1M | −17.35% | 2057.00 → 1631.73 | 29 → 31 |
| Density 1M | −36.74% | 1812.06 → 1397.75 | 31 → 32 |

Repeat the `--processes` command above with a separately built `834482ced`
control, then against `baa58271b` for deployment. Prioritize five matched
churn pairs. Compare major cadence, backlog, live workers and retired PIDs
at the same spawn/kill boundaries. The lower major count and higher peak
occur together; causation is unproven. Isolate PID retirement from driven
root lifetime before changing policy. Check routed and density major
counts again. Receipts are in the local recovery directory under
`addenda/spawn-cb3c4c8da/`, separately checksummed from the first snapshot.

At 200K in the combined run, lane 1 major 9 left 49,205 blocks and a
54.58 MB threshold. Major 10 came 37,376 builds later. The old `baa58271b`
100K control also had the 18,049-block spike. The original spawn bisect
identified `f02166edf` (fewer producer kernel polls). Faster production
can leave more legitimately live workers at a mid-drain major, inflating
the next threshold. Test this before attributing the peak to dead roots.
On `goose/k5-backlog` run `make -j2 NATIVE_EXECUTORS=1 check-k5-backlog
GC_OUT=build/k5-first </dev/null` on macOS. Compare five rotated 200K
rounds with current pacing, the old poll and a 256-build drain. Check
unfinished, registered and queued counts at each major. If completed
workers survive at low queue depth, trace their roots. Otherwise measure
the smallest effective scheduling change against wave, fairness, delivery
and stop progress before proposing a production policy.

**AI-run 200K probe at `f92f1dfee`.** All 15 witnesses passed. Medians
of five runs per arm; queue, registered count, live blocks and next
threshold are sampled at each run's largest worker survivor count.
Instructions and RSS are whole-process measurements including diagnostics.

| Arm | Instructions | RSS MiB | Worker majors | Queue | Registered | Live blocks | Next threshold (bytes) |
|---|---:|---:|---:|---:|---:|---:|---:|
| Standard | 6,718,185,347 | 91.359 | 13 | 8,163 | 8,164 | 49,109 | 54,481,920 |
| Old producer poll | 7,741,888,522 | 26.484 | 69 | 4 | 5 | 155 | 4,353,024 |
| 256 builds | 6,745,409,700 | 30.828 | 47 | 510 | 511 | 3,191 | 7,461,888 |

All final worker collections had 140 live blocks. At the peaks, registration
tracked queued work plus the anchor. Restoring the poll costs 15.24%
more instructions; 256 builds costs 0.41% more. A drain starting just
below the limit still admits a whole additional budget. `16c954d7a`
adds 64/128 and remaining-headroom experiments and a busy-inbox witness.
Run the same Make target there with a fresh `GC_OUT`; use
`ARGS='--arms standard poll small'` to restrict it to these controls.
Do not infer a production budget or a leak fix from instrumented 200K
alone. Repeat uninstrumented 100K/200K/400K, wave and density pairs.
Scoped-mode, TSan full/global/narrow, four young-page ASan variants and
promotion route/aging/gate passed on `f92f1dfee`.

**Worker headroom candidate.** `7a0f89400` records five AI-run rounds
at `16c954d7a`. All 35 cases passed. Median 200K peak MiB: standard
76.25, producer poll 26.39, fixed 64 builds 27.56, remaining headroom
128 tasks 28.03. The last retired 0.46–1.69% fewer instructions than
standard in each pair. Fixed 64 had one +3.42% pair. All seven arms
delivered a message, fired a timer and received `:lane-stop` with 512
tasks still runnable. These probes exercise the stalled-queue escape.

`b6c6b5a20` combines that headroom with the PID repair below. An active
batch can finish past the limit. `make NATIVE_EXECUTORS=1 test-k5-inbox
</dev/null` uses Perl and bounds both the simple and FIFO cases to 20 s.
At `-O0` the worker completed 4,096 affinity spawns ahead of the ping;
the peak queue reached 639 vs 4,607 in the historical control. Both
stopped at 512. This proves progress for this workload, not latency.

**AI-run optimized comparison at `b6c6b5a20`.** All 38 process pairs
passed output/lifetime checks. Churn entries are medians of five matched
pairs each. Other rows are single pairs. Deltas are instructions / peak
RSS; the major counts agreed across both comparisons.

| Workload | vs `baa58271b` | vs `834482ced` | Majors base → tip |
|---|---:|---:|---:|
| 100K churn | −26.25% / −5.93% | −25.49% / +3.46% | 48 → 35 |
| 200K churn | −25.57% / −5.35% | −25.97% / +4.34% | 92 → 65 |
| 400K churn | −26.35% / −4.40% | −25.63% / +3.62% | 181 → 127 |
| Spawn/exit 200K | −21.27% / −22.47% | −13.26% / −22.56% | 3 → 3 |
| Local wave 1M | −31.71% / −20.07% | −23.88% / −18.44% | 4 → 4 |
| Routed wave 1M | −21.47% / −17.38% | −22.28% / −20.36% | 29 → 32 |
| Density 1M | −30.93% / −19.32% | −34.26% / −22.52% | 31 → 32 |

Churn peaks against deployment are 28.00 / 28.17 / 28.30 MiB. Explain
the roughly 1 MiB increment against GC-only. In `bender-k5-headroom/build/k5-b6c6/`
inspect `[gc-major]` in both `master-0/` and `gc-0/`: only producer lane
0 increased (routed 25→28, density 19→20); workers stayed at 4 and 12.
The same build passed the fault, FIFO, embedding, inline, focused suite,
TSan, ASan, promotion and GCC checks. This is still a major-count hold.

`e26bcd15e` stages the runtime on `26ea16f0e` with Linux runner fixes.
On Linux AArch64, Debian GCC 14.2 passed eight PID fault cases, six driver
cases, 288 assertions across lanes 0/11 and normal/verifier modes, both
inbox cases and a missing-runner negative control. Rerun with the local
`ruby:3.4` Docker image and `make NATIVE_EXECUTORS=1 test-proc-spawn-linux </dev/null`.

`e1a3ca94a` reduces each ARM64 proxy request from 192 to 160 bytes,
including its header, within the same slab class. All seven boolean
fields and the supervisor signal use separate bytes. The fault fixture
checks the actual charge and proves collecting a proxy leaves the PID
live. Sol cleared the layout. Compare three routed/density pairs with
each of `b6c6b5a20`, `baa58271b` and `834482ced` using the process runner
above. Do not tune worker headroom to mask producer pressure.

**AI-authored routed buffer experiment.** `1dd79711b` replays observed
marshal writes with alternative initial capacities. `04772e4dd` tries
28 bytes for a code-cached spawn without captured environments and 56
with captures. At 16,384 requests plus sink/fences, the actual growth
counts versus a 10-byte replay were 6 vs 32,775 (wave) and 16 vs 16,408
(density). Requested buffer capacity was 918,024 vs 950,788 bytes
(−3.45%) and 461,160 vs 461,160 bytes. No spawn parked in these probes.
Run `make -j2 NATIVE_EXECUTORS=1 CFLAGS=-O0 check-k5-wire-pressure GC_OUT=build/wire-16k </dev/null`
on a clean macOS checkout of `goose/k5-wire-reserve` with a fresh output
path. The branch also passed six spawn and lane suites normally and in
both verifier arenas, the busy inbox and heap switches. GCC-16 modular
`-Werror` and ordinary amalgamation syntax passed; strict amalgamation
reports the same 353 attribute diagnostics on the parent. Compare
optimized builds against `5c9117237` before crediting changes in
instructions, RSS or major count. Keep the wire experiment separate.

`aaba1e58f` checks the closure shape independently. With the worker gated,
four calls produced seven packs: ordinary, tail and cancelled calls
parked, then the last call completed immediately. The 16K wave and
density growth counts repeated. Optimized builds must use separate
checkouts for `5c9117237` and `aaba1e58f`, not the debug replay binaries.

**AI-authored heap ownership fixes.** At `5c9117237`, VM B looked up A's
parked process by numeric serial. Moving just the registry left lane 0's
aggregate count too high after B's teardown. `bccad4275` saves the rooted
table with its VM and subtracts remaining slot-0 entries before reset.
The VM-switch test now requires 1 → 2 → 1 → 0 and heap-local enumeration.
Independent Sol review cleared the quiescent case. `aad71550d` then
fixed an unrelated threaded push in B flushing A's pending spawn and
removed one unused five-field tuple per batched spawn. The default
remains unbatched. Rerun on `goose/k5-batch-heap`:

```sh
make -j2 NATIVE_EXECUTORS=1 CFLAGS=-O0 test-proc-spawn-vm-state \
  test-proc-spawn-batch-state test-proc-spawn-init-fault test-ev-embed-lifetime </dev/null
```

The four targets and six batch-related suites passed normally and in
both verifier arenas. The fixture uses real threaded channels without a
running pool. It does not establish that a live pool can change heaps.

**AI-authored abandonment checks.** `afaad8e10` retires PID reservations
for unsent entries before teardown. The test preserves a delivered PID
and a newer generation occupying a recycled slot. At that revision three
pending eager buffers could still hold a threaded object forever.
`42f732f8e` records actual unsafe pointer transfers per buffer, rolls
back a partial pack separately from nested marshals, transfers claims
on success and releases unsent claims at inline teardown. With and
without a source registry entry, the object now finalizes exactly once.
The ten focused suites ran in ordinary mode and both verifier arenas.
Run `suite-lane-code-cache.ben` with the default batch size 1: 75/75.
Forced size 8 bypasses its code-cache protocol and failed the same 20
assertions on both `afaad8e10` and `42f732f8e`. GCC-16 modular checks
passed with events enabled. The disabled-event fixture skips; disabling
events for the runtime gave the same 52 errors in both revisions.

**Hold `680b8cdde`.** `28cc3970b` joins the wire branch and `42f732f8e`;
`680b8cdde` also includes `9289cb5a2`. Its modular nursery build passed
the scoped positive and missing-barrier controls, the four spawn targets,
eight suites in three modes and modular GCC-16. Independent Sol review
then identified three failures reproduced on this exact revision: the
empty cached array was swept by a real narrow fiber minor, a nested
spawn in a custom marshal was sent to the outer destination, and a
closed channel left the snapshot rooted and flushing guard set. The
optimized `goose/k5-saved-wire-opt` results are historical controls only.

**AI-authored correction `0bc61ce14`.** Narrow fiber minors mark the
reusable array and the snapshot during a retry. A nested routed spawn
uses the ordinary sender. A failed flush clears the guard, root, pending
PIDs and transit claims before raising. Periodic polling precedes PID
reservation. Reproduce with the four targets above, including the new
`narrow`, `nested` and `closed` cases. The `-O0` build, all four targets
and ten focused suites passed normally and in both verifier arenas;
busy inbox/FIFO and GCC-16 also passed. See
`bender-k5-batch-reentry/build/reentry-proof/`. **Hold this revision**:
independent review found two more cases, reproduced in
`bender-k5-pack-rollback/build/pack-proof/parent.log`.

**AI-authored channel rollback `fac970888`.** A failed nested send
leaked a threaded reference. A strict sender exposed a rejected entry
in a shared batch after retiring its PID. The channel now uses the
marshal signal boundary to release partial claims and raw buffers.
Strict senders copy through the channel after older entries flush.
The batch-state fixture covers nine references across inline and
overflow storage, an independent marshal, a successful retry, a narrow
minor during a full-channel poll and closed-channel claim cleanup.
All ten fixture cases, VM swaps, embedding, PID faults and ten related
suites passed in normal and both verifier modes. GCC-16 and the inbox
and FIFO checks passed. The 16K wire replay saw six wave and 16 density
growth calls; four backpressured requests produced seven packs.

**Hold `e2630ca40` (joint staging).** Independent Sol review identified
two additional paths. A select writer can hold one channel lock while
its marshal callback takes another because channel claim tracking also
suppresses eager batching. Separate the guards or pack outside the lock.
A closed or full send currently decodes unpublished bytes for cleanup.
A throwing decoder can strand the lock, in-flight reference and later
claims. Test both refusal paths and preserve the ownership of duplicated
file and stream handles when discarding a pack. Then repeat Linux,
sanitizer and optimized gates on the corrected descendant.

**Heap ownership correction.** At `e26bcd15e`, after saving VM A and
initializing B on the same thread, B looked up `:proc-self` as nil
and `ev/all-tasks` saw A's parked proc. Both controls aborted. `70e4833a5`
stores the keyword cache and weak list in the VM. `1a58e12cc` combines
that correction with the layout. Run `make NATIVE_EXECUTORS=1 test-proc-spawn-vm-state </dev/null`
alongside the other gates. A layout-only pass cannot qualify VM switching.

`04956685d` initializes this state once in the common event-loop init,
avoiding per-spawn identity checks. The AI-authored late-track control
failed against `70e4833a5`: after abandonment a new track reopened the
weak list. The list now stays closed. At `-O0`, VM switching, PID faults,
driver lifetime and 202 suite assertions passed normally and with both
verifier arenas. Private stacks, both FIFO cases and wide GCC syntax
passed.

**Strong mailbox roots.** At `04956685d` both B's global and scoped
collection marked a `proc/recv` receiver parked on saved heap A. Tearing
down B and collecting on A crashed; the explicit root fallback passed.
`4aac4cd3c` stores the separate strong list in the VM. Sol cleared the
runtime scope. `3008ecbbe` pins fairness off for the one-post test and
checks the list is empty after wakeup. `test-proc-spawn-vm-state` passed
all six cases normally and in both verifier arenas even with an inherited
`BENDER_SCHED_FAIRTICK=1`. The event-disabled fixture compiled and skipped.
Repeat Linux and optimized gates on the final joint revision.

**AI-authored nursery checks on the same branch.** Both `04956685d` and
`4aac4cd3c` missed the two tenured chains in the debug census (9 slots,
454 errors). `b14e78d17` counts 11,676 slots on that second collection in
both arenas and makes the modular event inventory see `BenderTask`.
The minor walk still expected stamps on OLD objects (23,302 errors).
`15622fa55` walks both chains independently of the remembered log, requires
OLD headers to stay unstamped during a generational minor, checks young
children and blocks minor reclamation reports on pages with OLD slots.
The isolated one-tuple page had been reported wholly dead.

Run `make -j2 NATIVE_EXECUTORS=1 CFLAGS=-O0 test-gc-nursery-census test-gc-nursery-generations test-gc-nursery-ledger </dev/null`
on `goose/k5-parked-heap` with the default generational configuration.
The positive tests passed in both arenas; omitting log tracing exposed
`array element <- old list`, removing the OLD stop produced a stamped OLD
diagnostic, and all three ledger mutants were rejected. These checks
qualify the debug oracle only. Use the branch's
`docs/internals/nursery-c1b-mark-oracle-design.md` for the invariant.

**Scoped correction.** `a67527b55` reproduced `ledger unexpected first-stamp`
when a process minor traced a young child through an unrooted remembered
array. `f7bf5e377` independently queues children without rooting the
holder. Remembered holders also contribute OLD siblings. Sol review
cleared that change and found an inherited diagnostic destination could
hide the mutant output. `492d36a1c` isolates stderr and corrects the
narrow-mode fixture: the global minor still traverses the child because
the dirty-page scan is unavailable. `test-gc-diag-log`, census, generation
and ledger controls passed in both arenas. The linked scoped regression
passed with both library layouts; its missing-barrier control fails with
`missing dispatch` even without the remembered bit. Staging `5c9117237`
also passed a clean modular build and 13 spawn/driver cases. Use a fresh
checkout for each `BENDER_NO_AMALG=0` and `1` run with
`make -j2 NATIVE_EXECUTORS=1 CFLAGS='-O0 -DBENDER_NURSERY_COUNT=1' test-gc-nursery-scoped </dev/null`.

**Early spawn panic, AI-authored follow-up on `16c954d7a`.** `17d2710fa`
reproduces a leaked proc root on PID exhaustion and delays rooting until
allocation succeeds. Exhaustion unlocks the shard before raising, with
no intervening collector safepoint on success. `ff4dfd4b9` tests the
scheduled child's weak lifetime before the caller roots the handle for
retirement inspection. It uses `-iquote` to avoid shadowing glibc's
`<features.h>` and fails if Perl cannot launch the test. Run
`make NATIVE_EXECUTORS=1 test-proc-spawn-init-fault </dev/null`.
Local/isolated × private/shared stacks passed normally and verified on
macOS with compatible `f92f1dfee` bootstrap objects; a missing `RUN`
wrapper failed as required. Repeat from a clean build with the chosen
K5 budget, including the wider lane, heap and process gates.

```sh
make NATIVE_EXECUTORS=1 test-ev-embed-lifetime </dev/null
for lanes in 0 11; do
  for name in proc-spawn-panic proc-lazy-sup proc-yield-exit process-heaps interrupt; do
    BENDER_LANES=$lanes BENDER_NO_PROFILE=1 ./build/bender "test/suite-$name.ben" </dev/null || exit 1
  done
done
```

Include shared/private stacks, cancellation, lane shutdown and nested panic.
The language panic fixture reaches late copy failure; use controlled fault
injection for the earlier zero-init path instead of exhausting 2²⁴ slots.
In [spawn parity](../internals/spawn-parity-design.md) the unfenced wave
can include outstanding construction. Separate spawn, ready fence,
traversal, shutdown, density and RSS-flat. Batch size and poll cadence
are confounded; leave eager batching opt-in. At `834482ced` local/routed
wave and density instruction deltas were −10.75%, +0.57%, +1.86%;
major counts 4/29/31. These are GC controls, not proof of the spawn target.
Require ≤0.7 µs/local process at 1M and routed no slower on a quiet host.

## G2

Implement [nursery §6.5](../internals/gc-nursery-design.md#65-finalizers-and-abstract-types-g2)
with 3b. Account for dead resource owners on visited nursery pages and
listed objects. Clear weak entries, unlink before callbacks, quarantine
storage until return and direct new allocations to fresh cursors. Exercise
allocating, reentrant and failing finalizers, fallback pages and a later
major. Check once-only release, callback order, no premature reuse and
pressure accounting with `make NATIVE_EXECUTORS=1 test-gc-reentrant
test-gc-gen-barrier </dev/null`, ASan, verifier and paired panels.

## 7

Scoped arenas wait for Step 5. Rerun the [scope probe](../internals/goose-scoped-arenas-design.md)
at the new marking cost. Start with a single compiler-proven loop and
allocation allowlist. Reject escapes at stores and validate at all exits,
including panic, yield and interrupt, before bulk reset. Force an older
holder, callback and retained result in negative tests. Stop if binarytrees
gains **both** <3% instructions and <8% quiet time. Check Merkle trees,
JSON and LRU for displaced work.

## 13

`93fdd9c70` landed per-class tops and native inline small arrays. Three
distinct experiments remain: hoist marker TLS where no VM swap is possible;
inline eligible tuple births with exact header/hash and rooting; cache a
top across adjacent same-class births. Inspect `gc_mark.c`, `gc_young_alloc.h`
and `src/include/bender-native-alloc.h`. Publish before any slow path, poll,
GC, callback or exit; reload after reentry. Force a page boundary between
births. Compare disassembly, allocation counters and VM values with
`test-gc-alloc-fast-parity`, `test-gc-young-pages`, `test-run-vm-inline`
and matched tree/JSON counters. Keep each experiment independently reversible.
