# GC pause diagnostic adapter

AI-authored development diagnostic, not a benchmark result or GC implementation.
It uses an explicitly supplied Bender interpreter and does not build anything.
For example, from the desired workload working directory:

```
python3 /path/to/bench/micro/extended/gc-pause-report.py \
  --bender /path/to/build/bender --report /new/path/report.json binarytrees 10
```

Choose `binarytrees`, `merkletrees`, `lru`, or `json-serde`; pass their usual
arguments after the name. For json-serde, run from its data directory. Cwd,
environment, stdout, normal stderr, and arguments after script argv[0] are
passed through; argv[0] is necessarily a temporary script path. It snapshots
after successful `main` and before exit; uncaught errors produce no report,
and child exit status is propagated (signals map to 128 plus signal number).
Existing report paths are never overwritten; on failure the reserved file can
remain empty and must not be mistaken for a report. The original source stays
unchanged. There is no timeout; choose workload sizes accordingly.

The adapter accepts only the four pinned SHA-256 sources and their unique,
exact final exit expression. Legitimate future source edits require reviewing
and updating the pin and footer contract, not bypassing this guard. A scratch
copy adds the snapshot and a structured stderr sentinel that the parent removes.
The JSON report records source, generated-script and interpreter SHA-256,
workload args and cwd, but intentionally does not record environment secrets.
It validates schema, finite values, bucket totals, quantiles, and maximum bucket
membership; tiny serialization tolerance is allowed at bucket boundaries.
Counts above the exact double-integer range (2^53 - 1) and durations beyond
uint64 nanoseconds are rejected rather than accepted as reliable measurements.
The interpreter hash is read after execution: use a trusted, static local binary;
it does not attest the executed image against concurrent replacement.

These are existing calling-thread/VM-local, startup-inclusive cumulative GC
stats, not whole-process pauses or post-start deltas. Nested collections count
as one pause; p50/p99 are log2 histogram bucket upper bounds capped at the
observed maximum, not exact percentiles. Reporter allocations after snapshot are
excluded, while instrumentation can itself perturb execution. Zero pauses is
valid for short checks. This adapter neither measures nor reports timing/RSS
performance; no AOT or other platforms are qualified by interpreter checks.
