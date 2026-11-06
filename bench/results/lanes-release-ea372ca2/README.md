# Lane release audit evidence

Decision: **keep lanes opt-in**. Only the unset-environment autostart condition
is reverted; uniform handles, affinity, registry delivery and lifecycle fixes
remain. See the [release decision](../../../docs/internals/lanes-release-decision.md)
for measured results, interpretation and deferred hazards.

## Evidence index

| Artifact | Meaning |
|---|---|
| `build.json`, `build.log` | Forced default-on candidate build, including boot image generation |
| `build-final.json`, `build-final.log` | Rebuilt opt-in runtime after reverting the default guard |
| `baseline.json`, `machine.json` | Saved binary identity, CPU/compiler/platform; denied memory/swap reads are retained |
| `verification.json` | 408 accepted candidate cases, including explicitly identified replacement exit controls |
| `final-verification.json`, `final-raw.tar.gz` | Final opt-in build: single-invocation 408-case matrix and separate 1M density/exit controls |
| `candidate-raw.tar.gz` | Complete corrected candidate matrix, exit-control retries, 1M density gate, and all 72 wave trials |
| `initial-attempts.tar.gz` | Initial setup, sandbox and draft-test attempts; not counted as passing verification |
| `waves-manifest.json` | Rotated, sequential trial definitions with exact environments and source/binary paths |
| `wave-results.md`, `wave-aggregate.json` | Medians, ranges, phase timings and external wall times for every size/workload/batch cell |
| `baseline-wave-fenced.ben` | Saved revision's tuple-compatible diagnostic; current source uses uniform handle accessors |
| `candidate-wave-fenced-measured.ben`, `fenced-placement-check.json` | Exact timed candidate source and later positive/negative validation of the added, untimed routed-lane assertion |
| `ctl-refcount-probe.c`, `ctl-refcount-probe.json` | Ownership gate against final ordinary library: fails with +1,000 ctl claims for 1,000 copies |
| `ctl-refcount-probe-initial.*`, `ctl-refcount-probe-refined.json` | Earlier probe attempts retained separately; high-level channel observation alone was inconclusive |
| `source-check.json` | Verifies the unset-environment guard is the only runtime code change; records source hashes |
| `quality-*.txt`, `edit-check-final.txt`, `change-check-initial.txt` | Static review evidence; not substitutes for runtime tests |

Each raw archive has a companion JSON with its SHA-256 and byte-verification
record. Every original file was compared with its archived bytes before loose
copies were removed. Archives retain failures, commands, stdout/stderr, exit
statuses, timeouts, executable hashes and the source diff recorded at run start.
Paths in records point to the original workspace and archive-relative trees.

## Reproduce

Run from the repository root. Select new output directories on every invocation.
Local socket suites need an environment that permits binding sockets. Profiling
must remain available for the test matrix; the runner clears inherited
`BENDER_*`/`JANET_*` settings and isolates AOT roots and caches.

```sh
make -j12
python3 tools/check-lanes.py --output build/lane-matrix-new
python3 tools/check-lanes.py --output build/lane-density-new --modes default --only density implicit-exit --density
```

To evaluate a future default-on candidate in a separate checkout, change only
the unset-environment guard in `bender_lanes_maybe_autostart`, force a fresh
`make -B -j12` with BENDER/JANET overrides cleared, then run the matrix with
`--default-policy auto`. The recorded candidate uses CPU count minus one
workers (11 here), plus the main VM; worker count is capped at 64. The current
opt-in build must use the runner's default `--default-policy off`.

The benchmark manifest requires the saved binary at the path in `baseline.json`;
check its SHA-256 before using it. The candidate must be the default-on build
before interpreting a new run as a reproduction of these numbers. Running
this manifest on the final opt-in build is not the same experiment.
For byte-exact reproduction of the recorded fenced source, point candidate
fenced variants in a copy of the manifest at `candidate-wave-fenced-measured.ben`.
The current source adds only a placement assertion after the final clock read;
its actor bodies and timed statements are identical.

```sh
python3 bench/wave-controlled-run.py bench/results/lanes-release-ea372ca2/waves-manifest.json --output-dir build/lane-waves-new
```

To inspect archived records or regenerate their summary:

```sh
tar -xzf bench/results/lanes-release-ea372ca2/candidate-raw.tar.gz -C bench/results/lanes-release-ea372ca2
python3 bench/results/lanes-release-ea372ca2/summarize-waves.py
```

The ownership diagnostic is a deliberate failing release gate, not part of the
passing suite count. Its JSON records the compiler command, environment,
library/source hashes and output. Build/run it directly as follows; expected
exit is **1**, after explicit pool shutdown, with `raw_delta=1000` and
`channel_delta=0` on this revision:

```sh
cc -O2 -Ibuild -Isrc/include bench/results/lanes-release-ea372ca2/ctl-refcount-probe.c build/libbender.a -lm -lpthread -ldl -o build/ctl-refcount-probe
BENDER_NO_PROFILE=1 BENDER_LANES=0 build/ctl-refcount-probe
```

Static quality review flags recent churn in the autostart function. This is
accepted specifically because the user-authorized fallback must touch that
recently changed guard; the report is retained without suppressing the finding.
The signature/contract check reports no incompatible signature changes. The
index does not establish `.ben` test reachability, so the complete runtime
matrix provides the relevant test evidence.
