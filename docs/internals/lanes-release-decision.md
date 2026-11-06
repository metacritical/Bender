# Lane runtime release decision

**NO-GO for default-on.** Revert only the unset-environment autostart condition
introduced by `f786c151`. Keep uniform handles (`5a7535b0`), affinity/wire repair
(`54d4dd69`), registry delivery (`416db1a9`), implicit/explicit shutdown fixes,
and the lane-safe test rewrite. Unset `BENDER_LANES` again means single VM;
explicit `BENDER_LANES=<n>` or `proc/lanes-start` still enables workers.

The default-on candidate at `ea372ca2` passed short-run correctness, shutdown
and all 72 timing trials. It nevertheless fails a bounded ownership gate:
1,000 direct unsafe handle copies leave 1,000 extra ctl reference claims after
two full collections. This is a concrete reason to keep the broader feature
opt-in, not a claim that the successful runs crashed or returned wrong answers.
The handle ownership repair is deferred; no partial fix is hidden in this flip
revert. Test and timing success is not long-running resource safety.

## Verification contract

- Force regeneration of the boot image and all ordinary build products with
  `make -B -j12`, with BENDER/JANET environment overrides removed.
- Run every `test/suite*.ben` and compile-check every `examples/*.ben`, matching
  `make test`'s example `-k` behavior, under unset `BENDER_LANES`, `0`, and `2`.
  Examples are syntax checks, not demonstrations run to completion.
- Bound each child process, preserve all output/statuses, and require normal
  exit. Include the detached-worker/restart regression and implicit shutdown
  with a parked remote actor (finite local control when disabled). Run profiling
  tests with profiling available.
- Test 1M parked actors with construction acknowledgments from all four lanes,
  explicit stop, and natural process exit. A construction fence does not prove
  that every actor has parked at `recv`.
- Benchmark the unmodified original dependency wave and the separate
  construction-fenced diagnostic at 100K/500K/1M, three repetitions, rotating
  baseline/candidate and batch order. No simultaneous timing runs. Keep failures.
  Default batch 1 must pass; batch 16 remains an opt-in diagnostic.

`make test-lanes-matrix` is the repeatable suite entry point. For a chosen
evidence location: `python3 tools/check-lanes.py --output <new-directory>`.
Use `--default-policy auto` to verify a proposed CPU-derived default-on build;
the released opt-in policy is checked by default. The runner removes inherited
BENDER/JANET overrides and makes fresh AOT/cache
directories. Socket suites require permission to bind local sockets.

## Default-on candidate results

Forced `make -B -j12` regenerated the boot image and ordinary executable,
static/shared libraries and patched header successfully (9.35 s, existing
compiler warnings). Runtime binary SHA-256:
`331719a2039b01b778b1fad3415de5c357f6ae82be6eb42a420317b8ba8efd1a`.

| lane mode | suites | example syntax checks | detached-worker check | natural-exit control |
|---|---:|---:|---|---|
| unset: 11 workers + main on this 12-core host | 87/87 | 47/47 | pass | routed parked actor: pass |
| `BENDER_LANES=0` | 87/87 | 47/47 | pass | finite local actor: pass |
| `BENDER_LANES=2` | 87/87 | 47/47 | pass | routed parked actor: pass |

These counts are successful suite processes, not an assertion that every
optional build feature was enabled. `suite-shared.ben` explicitly skips without
`BENDER_SHARED_STACKS=1`; that optional configuration was not tested here.

Accepted verification comprises 408 cases; `verification.json` names every
accepted log. The main corrected sweep was 407/408: its original mode-0 exit
fixture mistakenly parked a local actor indefinitely, a lifetime the lane pool
cannot retire. Corrected exit controls then passed 3/3. This is explicitly a
fixture correction, not a pristine all-green single invocation. Initial setup
failures (missing directories, a profiling test run with profiling disabled),
sandbox socket refusals, and draft-test failures are preserved in
`initial-attempts.tar.gz`; they are not counted as runtime passes.

The 1M density gate used four explicitly selected workers to cover ~250K actors
per worker. All four final construction acknowledgments matched lane/serial,
stop returned, and the process exited 0 in 17.94 s with profiling available.
The separate 1M waves used CPU-derived default workers, not this four-lane
override. All 24 million-size wave trials returned result=N and exited 0.

### Repeated comparison with the saved baseline

All 72 trials passed, including all batch-16 trials on both builds in this
session. This does not erase older baseline timeouts. Three rotated fresh-process
samples per cell; independent phase medians, milliseconds. Profiling disabled
for timing, lanes unset on the candidate, 11 explicit lanes on the saved binary.

| 1M workload | batch | saved total ms | candidate default-on total ms | change |
|---|---:|---:|---:|---:|
| original | 1 (default) | 11,291 | 8,911 | 21.1% lower |
| construction-fenced | 1 | 10,327.9 | 8,720.4 | 15.6% lower |
| original | 16 (opt-in) | 6,642 | 9,615 | 44.8% higher |
| construction-fenced | 16 | 6,375.7 | 8,917.6 | 39.9% higher |

The remembered 6.5–7.3 s baseline is real in the opt-in batch-16 arm, and the
current handle build does not recover it at 1M. Batch 1 improved in every
measured size/workload cell. These historical comparisons include several
runtime changes; they do not attribute a cost or speedup to the default flag
alone. Full 100K/500K/1M phases, ranges, external wall times and every sample
are in `wave-results.md` and `wave-aggregate.json`. No minima-only claim,
new retained-bytes-per-actor claim, or steady-state messaging claim is made.

### Ownership gate that blocks the flip

`ctl-refcount-probe.c` links the unmodified ordinary static library and adds
only read-only refcount inspection plus a wrapper around the same public unsafe
marshal/unmarshal APIs used for in-process envelopes. The ordinary channel
control balances. Directly copying one handle 1,000 times leaves 1,000 extra
ctl references after full collections (native copy-call counter confirms the
loop). The final assertion fails intentionally and the probe exits 1 after
stopping its lane pool; `ctl-refcount-probe.json` records all output and hashes.

The initial high-level channel probe observed only one additional claim, which
was insufficient to diagnose a per-copy leak. Its failure and the refined
native-copy evidence are retained separately. Do not generalize that first
observation into a 1,000-reference result. The decisive result is the direct
unsafe-copy path, which reaches the handle marshal hook deterministically.

The hook explicitly increfs a raw ctl pointer. Its unmarshaller does not consume
that transit claim through the generic threaded-abstract adoption/dedup path;
GC marking can create a VM registry claim but does not balance each raw transit
claim. Do not fix this with an unconditional decref: transfer, repeated ctl
references, canceled/discarded envelopes and home-VM teardown need one ownership
contract and failing-before/passing-after tests. That repair is deferred.

## Final opt-in build verification

After reverting only the unset-environment guard, `make -j12` rebuilt the
runtime and image successfully in 7.38 s. Final executable SHA-256:
`01b415bedba00a1ffbb21e2ff4d22b559d8f958b329d86bd8f1c7d1067b5ccde`.

The final full matrix passed **408/408 in one invocation**, with no timeouts or
failed cases: 87 suite processes, 47 example syntax checks, the straggler check
and the natural-exit control in each of unset, disabled and two-worker modes.
Unset now verifies zero workers; the explicit two-worker control verifies a
routed parked actor exits naturally. Optional suite skips remain as described
above. The ownership diagnostic was rerun against the final ordinary library
and still fails with exactly +1,000 ctl claims; the rollback does not repair it.

The final 1M density check also passed: four explicit workers acknowledged
their final constructed actors, stop returned and the process exited normally
in 18.83 s. A separate unset-environment exit control passed. The final matrix
and density logs are retained in `final-raw.tar.gz`, indexed by
`final-verification.json`. No timing comparison is attributed to this opt-in
rebuild; all reported comparative timings belong to the default-on candidate.

## Tests repaired in this audit

- Fenced wave and detached-worker regression now inspect uniform handle lane
  and control-channel accessors rather than expecting a spawn-return tuple.
  Final review added a positive-lane assertion outside the fenced wave's timed
  interval: equal lane-zero/nil-ctl pairs must not pass as worker placement.
  Explicit workers pass and local-only execution fails as intended. The exact
  pre-assertion source used for timing is preserved separately; actor bodies
  and timed statements are unchanged.
- Mutable-capture placement checks inspect lane zero; merely checking that a
  handle is not a tuple no longer distinguishes local from remote placement.
- `suite-lanes` no longer exits before its policy section. Its obsolete timed
  `ev/take` calls were invalid; the outer watchdog bounds these receives.
  Overflow counters are reported, not required to be positive: zero means
  the run did not establish that stealing activated.
- The 1M density fixture no longer bypasses shutdown with `os/exit`. It fences
  each worker lane's final spawn and explicitly stops the pool before returning.
- `suite-proc-uniform` checks captured-handle affinity, safe marshal refusal,
  and delivery/identity for multiple handles sharing a ctl through threaded
  envelopes, including a real worker-lane closure transfer.

## Benchmark identity and interpretation

The saved binary is `tmp/batch-experiments/bender-baseline`, reporting
`1.43.0-dev-d230b9bb`, SHA-256
`3fbd66c68d2774068d31576b12507a33c3d8cda5fdfc2944f89964c08aaf8aed`.
It predates uniform handles, the late-completion fix and pending-batch GC fix.
It runs with 11 explicit workers. The candidate runs with lanes unset, not an
environment override masquerading as default-on. Both use batch 1 unless a
trial explicitly selects batch 16. Original wave source is byte-identical to
`d230b9bb`; the saved fenced source retains its tuple checks, while the current
source uses handle accessors. Actor bodies and timing boundaries are unchanged.
`candidate-wave-fenced-measured.ben` preserves the measured source before the
final placement assertion; `fenced-placement-check.json` records that assertion's
positive/negative checks on the final build. These checks are not timing samples.

This is a historical end-to-end comparison, not an isolated estimate of the
default flip's cost. The original interval after spawn returns includes
outstanding construction. The fenced diagnostic moves that work into a fence
interval, with sentinel overhead; its post-fence wave is not steady-state
messaging latency. Neither workload demonstrates parallel scaling: dependency
affinity places the chain on one worker. Timing summaries precede shutdown;
external process status is the clean-exit gate.

## Deferred hazards and limits

- Worker VMs copy closures; top-level mutable globals are per VM. Lexically
  captured mutable containers force local placement. Use threaded channels or
  process mailboxes for communication across lanes; plain channels do not share.
- A uniform return type does not make every proc operation remote-capable.
  Home-VM heap/stash/fiber operations still require local execution; cross-lane
  monitoring uses routed/channel mechanisms. Conditional home-VM checks are
  not a claim that the remote operation is implemented.
- Raw ctl pointers are in-process routing data, not portable image/network
  serialization. The explicit marshal ref bump lacks a matching generic
  threaded-abstract adoption path in the handle unmarshaller. Refcount balance,
  canceled/abandoned envelopes and repeated pool lifetimes need a separate
  ownership audit. Clean exit does not establish leak freedom.
- Exported/lane-homed abstracts may be quarantined until teardown; dispatcher
  serial registries retain entries. Peak RSS is not retained bytes per actor,
  and short wave tests do not prove bounded long-running service memory.
- Handle comparison/hash uses lane and serial without ctl generation. Reused
  lane/serial identities across pool restarts need a separate stale-handle
  isolation contract and tests; successful fresh-pool calls do not prove it.
- Stop uses try-send and bounded per-worker joins, then detaches stragglers.
  Late completion is tested, but uncooperative never-returning work and full
  control queues are not a guaranteed graceful drain. Implicit root completion
  is a stop policy, not a promise to finish all remote work.
- Resident processes are not migrated between schedulers. Overflow counters
  of zero do not validate actual stealing or load balancing. CPU-count-derived
  worker selection is a default, not proof of an optimal count for every host.
- Spawn batching stays opt-in; snapshot timing, pending payload roots,
  cancellation and stop ownership require care. Batch 16 measurements cannot
  justify changing the batch-1 default.
- This audit is on macOS arm64. It is not Windows/Linux portability, sanitizer,
  optional shared-stack/native build configurations, arbitrary embedded
  event-loop lifetime, or a multi-day soak certification.
- No new profile establishes the dominant spawn cost. Earlier attribution at
  200K batch 1 measured marshal at 17% and producer polling at 45%; funcdef
  serialization may be a target, but is not proven to dominate the current
  default-on build by these timing runs.

## Evidence

Raw records, commands, executable hashes and logs are indexed in
[`bench/results/lanes-release-ea372ca2/README.md`](../../bench/results/lanes-release-ea372ca2/README.md).
Initial sandbox/setup failures are retained separately from corrected
verification; they are not counted as passes. Raw log trees are compressed with
SHA-256 manifests and were byte-compared before loose copies were removed.

The source check confirms that replacing the unset-environment guard, after
removing comments, accounts for the entire runtime diff. No other `src/` path
changed. Static contract checking reports no incompatible signature change;
quality checking flags recent churn in this function. That finding is retained
and accepted for this deliberate default rollback, not suppressed or called a
clean quality gate. `.ben` test reachability is not established by that index.
