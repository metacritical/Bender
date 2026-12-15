# GC and process comparisons

AI-authored replacement for the untracked Step 5.6 A/B scripts. Run on
macOS with Python 3.10+, the command line developer tools, and sufficient
memory for the process suite (allow at least 3 GB free). Start with two
clean checkouts. Build both explicitly with interpreter kernels enabled.
From the candidate checkout:

```sh
base="$PWD/../bender-gc-baseline"
git worktree add --detach "$base" baa58271b
make -C "$base" -j4 NATIVE_EXECUTORS=1 </dev/null
make -j4 NATIVE_EXECUTORS=1 </dev/null
make NATIVE_EXECUTORS=1 check-gc-pair GC_BASE="$base" GC_OUT=build/gc-smoke ARGS="--size check --only nsieve perf-print_to_file" </dev/null
make NATIVE_EXECUTORS=1 check-gc-pair GC_BASE="$base" GC_OUT=build/gc-panel </dev/null
make NATIVE_EXECUTORS=1 check-gc-pair GC_BASE="$base" GC_OUT=build/gc-processes ARGS=--processes </dev/null
```

Use a new output directory per invocation. `--only` accepts exact names.
`--size check` changes the extended arguments only. The panel runs all
11 extended workloads, four record counterparts and nine micro rows in
native AOT and VM mode. Both binaries use the candidate's workload sources.
The runner checks manifest outputs, finite micro results and base/candidate
agreement, plus every print byte. Timed process counters include startup,
the `gcstats` report and, for the micro rows, all six iterations. The print
row writes a temporary file. Offline AOT builds are separate; JIT and
automatic PGO are off. Generated C and images live only in scratch directories.

The separate seven-case process run logs majors, checks registry and PID
counts after reclamation, the final spawn/kill buckets, both million-hop
wave results and all four density fences through clean shutdown. These are
whole-process measurements; the logged wall times require a quiet machine
before use. Inspect `builds.json`, `results.json` and the per-arm logs.
`results.json` is written only after the entire selection succeeds. Compare
peak RSS, instruction ratios and major counts per row against K2–K5 in
`gc-generational-step5-design.md`; a successful command alone only verifies
the measurements and outputs.
