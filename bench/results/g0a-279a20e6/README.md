# G0a string scratch: allocation and timing evidence

Base: 279a20e6. Branch: feat/g0a-scratch. Worktree: tmp/wt-g0a.
Implementation: 6636843d. Design and full site inventory:
[docs/internals/g0a-scratch.md](../../../docs/internals/g0a-scratch.md).
Verification details and exact source/test commits: [verification.md](verification.md).

## Method

No concurrent correctness jobs or other benchmark arms. Every command passes
an initial 1-minute-load gate <=6 on this 12-CPU host; actual timing-run load
2.367–3.202. Same binary in both arms, **only scratch=0 vs switch UNSET**.
Both arms have BENDER_NO_PROFILE=1, BENDER_LANES=0. Alternating arm order per
pair (off/on, on/off); no samples discarded. Raw stdout/stderr, per-command
records, load samples and summaries are committed. Application exits all 0.

Allocation counts are a SEPARATE explicit -DBENDER_ALLOC_COUNT build, 3 pairs.
The debug-only probe counts every GC birth and buffer birth, with no sampling.
Its private append file avoids contaminating exact subprocess-output tests.
[Counted timings](counts-file/summary.json) are NOT performance claims.

Wall timings use a NORMAL -O2 -g build with no count probe, 7 pairs.
Forced objects to rebuild after the counted run (make does not track CFLAGS).
Normal binary SHA256:
`c1b1356d581847a2090e6432f7f32ff876736c82fd88a730753c2cecb8d34896`.
Setting BENDER_ALLOC_COUNT=1 on this normal binary emits zero diagnostic bytes.
The repeatable scratch C harness also passes on the final normal archive.

Workloads:
- Census strings.ben, 20,000 iterations, unchanged.
- Same 24 census suites, each its own process, total elapsed time per batch.
- ttfx janet-port CLI decrypt, 22 lines, seed42, --bench, unchanged census input;
  external checkout `/Users/pankajdoharey/Development/Projects/ML/ttfx/janet-port`.

## Exact allocations (3 identical count pairs)

| workload | GC births off → unset | removed | reduction | total GC buffer births off → unset |
|---|---:|---:|---:|---:|
| Strings 20K | 428,006 → 348,005 | 80,001 | **18.6916%** | 100,006 → 20,005 |
| All 24 suites | 4,216,151 → 3,994,256 | 221,895 | **5.2630%** | 228,477 → 6,585 |
| Non-lazy subtotal (23) | 1,204,736 → 982,933 | 221,803 | **18.4109%** | 228,368 → 6,568 |
| Lazy only | 3,011,415 → 3,011,323 | 92 | 0.0031% | 109 → 17 |
| ttfx decrypt | 4,497,261 → 4,472,373 | 24,888 | 0.5534% | 26,262 → 1,372 |

The five-site warmed C fixture proves **temporary buffer births 1000 → 0 at
EACH site**; string/describe/format still allocate one GC string per call and
intern hits in symbol/keyword allocate nothing. The workload TOTAL buffers
100,006 → 20,005 are a different statistic: approximately 20,000 residuals
are its own deliberate `(def b @"")` buffer constructor per iteration, plus
sink/startup buffers. They are real returned/retained buffers, not missed
conversion scratch. Do not interpret all 100,006 baseline buffers as temps.

Lazy dominates post-change suite allocations (3,011,323, 75.4% of total), by
design: closures/function environments, not string temps. Next are ev 389,623
and gc-stress 212,007. Non-lazy 18.41% agrees with the original census's ~18.7%.

## Normal-build wall time: seconds, median [min, max], n=7/arm

| workload | scratch=0 | switch unset | median change |
|---|---:|---:|---:|
| Strings 20K | 0.173185 [0.169757, 0.175177] | 0.164323 [0.159731, 0.172887] | **-5.117%** |
| 24-suite total | 10.074166 [10.044993, 10.094597] | 10.032901 [9.998898, 10.063022] | -0.410% |
| ttfx decrypt | 2.777553 [2.755714, 2.829961] | 2.766885 [2.744190, 2.828637] | -0.384% |

Flags, not exclusions: suites pair2 is +0.084% enabled; ttfx pair1 is +2.321%,
pair3 +0.043%, pair6 +0.605%. All remain in medians/ranges. Strings improve in
all 7 paired samples (-1.31% to -8.49%); the <0.5% suite/ttfx median differences
are too small to claim a reliable speedup. No wall-time regression observed.

## Verification summary

- make exit0; clean env-i make test exit0:128 suites/6504 tests,0 skipped.
- Affected7 suites × lanes unset/0/2:21/21 pass,1545 assertions.
- Unique check-lanes output:549/549 pass (183/mode),0 failures/timeouts.
- GC_VERIFY=1 × arena0/1:15 GC suites each,30/30 pass.
- ASan string/corelib/value/pp/native-string × arena0/1:10/10 pass;
  native-string AOT needs CC wrapper adding -fsanitize=address at link.
- Adversarial C tostring fixture also passes ASan both arena modes, and final
  normal build: nested calls, collection mid-borrow, panic/reuse, yielding
  with interleaved fiber work, retained results after collection.
- Failing-first allocation test exit134 on old code, passes after; kill switch
  restores exact old counts. Debug probe absent by default in source/build.

Rejected setup attempts are labeled in [counts/README.md](counts/README.md)
and verification.md: disabled profiling broke a profile assertion on initial
make-test attempt; stderr count diagnostics broke an exact subprocess-output
assertion before private-file probe was added. Neither enters final results.

## Recommendation and remaining boundary

**Worth merging as-is:** removes the predicted allocation class, gives a
repeatable string-workload win, leaves total-suite/ttfx wall time neutral,
and passes all requested correctness matrices. Scratch cache grows to each
fiber's largest successful borrow and is freed at fiber destruction. Accepted
panic behavior leaks only the detached active bytes (cache remains usable).

Pre-existing narrow C API hazard is documented, not fixed: with fallback off,
a native tostring calling bender_collect can free its unrooted GC destination;
ordinary Janet-only code cannot install that C callback. Reentry fixture is
the repro and asserts the new safe path without masking the legacy bug.
