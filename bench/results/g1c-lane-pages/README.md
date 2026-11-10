# G1c lane pages + small fiber value stacks

Base0fdb2fd9, branch feat/g1c-lane-pages, worktree tmp/wt-g1c.
Design: [g1c-lane-pages.md](../../../docs/internals/g1c-lane-pages.md).
Exact source commits and correctness gates: [verification.md](verification.md).

Scope: non-slab lane page runs plus ONE consumer, fiber value stacks, with
256/512/1024/2048B classes and malloc fallback above2KiB. Ordinary construction,
resizing, debug-refresh, unmarshal and destruction use explicit ownership
handles. No mailbox/PID/registry conversions. `BENDER_LANE_PAGES=0`, read once
per VM, restores original malloc/realloc stack behavior. Arena-off raw provider
uses aligned malloc/free. Pool/free/trim bitmaps exclude raw pages BEFORE slab
header inspection, including forged magic and trimmed Windows mappings.

## Method

Same normal -O2 -g binary in both arms, only BENDER_LANE_PAGES=0 vs UNSET
changes. BENDER_GC_ARENA=1,BENDER_NO_PROFILE=1 in both. No count/heap-audit
instrumentation in timing. Provenance includes revision and binarySHA256.
Fresh process per arm, alternating pair order, sequential load gate<=6 on
12CPUs (actual2.415–3.396), no samples discarded. All commands exit0.
Three pairs for churn/flat/density, seven wave pairs. Scripts are unchanged
G1b/PID-review/density workloads. PeakRSS from /usr/bin/time -l; churn footprint
from debug/arena-stats (macOS phys_footprint, not maximumRSS).

Quiet wave confirmation uses another7pairs, gate<=4 (actual recorded in
../g1c-wave-confirm/runs.json). No other Bender process was live before it;
untimed residual probe completed first. General host processes cannot be
fully enumerated by this sandbox (`ps` denied), so load gating and isolated
own workloads are the verified quietness evidence.

## Memory results: median [min,max],n=3/arm

| case | pages=0 | pages unset | ratio |
|---|---:|---:|---:|
| churn100K after/baseline |2.535 [2.522,2.568]|2.395 [2.303,2.429]|0.9448 |
| churn200K after/baseline |3.253 [3.142,3.267]|3.074 [3.052,3.102]|0.9450 |
| churn400K after/baseline |4.565 [4.480,4.705]|4.331 [4.265,4.335]|0.9487 |
| flat100K peakRSS,bytes |27,295,744 [27,213,824,27,328,512]|27,181,056 [27,131,904,27,394,048]|0.9958 |
| flat200K peakRSS,bytes |30,261,248 [30,064,640,30,408,704]|30,375,936 [30,310,400,30,654,464]|1.0038 |
| flat400K peakRSS,bytes |36,667,392 [35,913,728,36,732,928]|36,536,320 [36,405,248,36,732,928]|0.9964 |
| parked100K footprint,bytes |177,668,648 [177,308,200,178,962,984]|177,848,872 [177,848,872,177,930,816]|1.0010 |
| parked300K footprint,bytes |528,155,440 [528,089,904,528,286,512]|530,400,048 [529,285,912,531,006,280]|1.0042 |

Actual churn after-footprint medians:10.6→10.2MiB,13.7→13.0MiB,19.5→19.1MiB.
The consistent5.1–5.5%ratio improvement is real but modest: **does not meet the
materially-lower-RSS target**, let alone baseline+10%. FlatRSS and live density
are effectively unchanged; marginal parked density1752.4→1762.8B/proc (+10.3B,
0.59%), consistent with explicit stack handle and page metadata overhead.
The flat workload retains bounded registries/PID slots after death; its peak
still increases across100K→400K, unchanged by this stack-only step.

## Wave:1M,single VM,7pairs +7quiet confirmation

| run | pages0 total median[min,max],ms | unset total median[min,max],ms | paired median on/off |
|---|---:|---:|---:|
| first7 |1860 [1816,1957]|1897 [1844,2274]|**1.00217** |
| quiet7 |1862 [1770,1984]|1875 [1814,1910]|**1.01227** |

First paired ratios, in order:
`0.9640,1.0655,1.0199,1.0022,1.2433,0.9896,0.9499`.
Quiet paired ratios:
`0.9627,1.0095,1.0123,1.0297,0.9828,1.0249,1.0282`.

The first ratio-of-medians+1.99%is NOT the paired median: rank/outlier effects
matter. Firstpair4 has wave352→677ms while spawn1477→1597ms; all samples stay.
Quiet set has no pair>3%,but its paired median+1.227%does not satisfy a strict
<=1%neutral gate. Both sets point to small~0–1.2%typical overhead rather than a
large regression; retain them separately. Descriptive combined14paired median
is1.01090 (+1.09%),not an excuse to relabel the gate as neutral.

Phase medians first:spawn1502→1539ms,wave360→359ms.
Quiet:spawn1517→1522ms,wave353→357ms. No clear dominant phase; any~1%cost is
small but should be disclosed rather than claimed zero. See quiet raw evidence
[../g1c-wave-confirm/](../g1c-wave-confirm/).

## Verification

make exit0; clean env-i make test129suite summaries8612tests,0skips; affected
8suites×lanes unset/0/2=24/24; standard unique lane matrix552/552;GC_VERIFY
15suites×arena0/1=30/30;ASan8suites×arena0/1=16/16 plus provider/stackC4/4.
Explicit HEAP_VERIFY audits and TRIMalways tests prove occupied slots map
one-to-one to census fibers; no list/free-slot pointers survive last return.
Debug-refresh isolated build also passes kill0/1. Detailed gates and commits
are in verification.md. HEAP_VERIFY's intentional O(census) sweep audit is kept
separate from scoped-minor timing suites.

## Residual attribution and recommendation

[residual-analysis.md](residual-analysis.md) reconciles an untimed400K run:
19.89MBafter footprint,14.39MBmalloc-in-use,1.38MBuntrimmed arena,.79MBnative
committed,remaining3.33MBother/accounting. PID directory is only128KiB+4KiB
indices,live mailbox88B,queuedmarshal0;pool pages64KiB already in arena totals.
A separate live-allocation tracker finds **11.31MB in352,869 unfreed channel
queue allocations** despite only6.5KiBreachable channel queue capacity.
The strongest follow-up is a suspected pre-existing plain/threaded abstract
finalizer discriminator bug, documented with file/line and exact sizes; NOT
fixed here. This changes the original hypothesis: residual is not mostly PID
chunks,mailbox ring capacity or unreturned slab pages.

**Recommend merge stack-only G1c with disclosure of a possible~1%wave cost;
defer G1c-2.** Full correctness gates pass,ownership interface is reusable,and
churn improves~5%. Investigate/fix channel finalizer/queue release first:
pooling memory whose destructor is skipped only moves a leak into the arena.
No mailboxes/directories/registries were added to this branch after the stop
scope; the residual probes are standalone untimed tools,not shipping hooks.

## Wave cost: PROVISIONAL, not a measured cost

The two paired wave A/B runs (+0.22% and +1.23% paired medians, combined
+1.09%) were taken while the machine was swapping heavily: 3.46 GiB of a
4 GiB swap file in use, 5-minute load average 10.26 on 12 cores. Under
sustained swap, allocation-heavy phases are dominated by page-fault and
reclaim latency, so a sub-2% difference cannot be attributed to the stack
pool. Treat the wave number as **unmeasured** until it is rerun on a
non-swapping host. The churn, flat-peak and density results are ratios
between two arms of the same workload and are less sensitive to this, but
they were also taken on the same host and should be re-confirmed at the
same time.
