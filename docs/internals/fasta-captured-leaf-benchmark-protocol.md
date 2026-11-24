# FASTA captured-leaf paired benchmark protocol

**AI-authored protocol; no measurements were run and no production source was changed.** This is the post-implementation release-gate procedure for the captured numeric-state leaf described in [`fasta-captured-state-leaf-spec.md`](fasta-captured-state-leaf-spec.md).

## 1. Immutable run definition

1. Start from a clean checkout. Record repository commit, `git diff --exit-code`, submodule state, compiler/toolchain versions, OS/kernel, CPU model, governor/power mode, core affinity, and relevant environment variables. Create a source snapshot identifier as the commit plus a SHA-256 manifest of every source/build-input file used by the compiler and benchmark.
2. Build one **feature-off** and one **feature-on** artifact from that exact snapshot. The only intended semantic difference is the captured-state leaf selection; use identical optimization, strict-FP, linker, allocator, image, and PGO settings. Record full configure/build commands and stdout/stderr.
3. Preserve immutable artifact directories containing: executable/image, debug symbols or disassembly, compiler command manifest, source manifest, build log, image/native registry manifest, and SHA-256 hashes. Never overwrite an artifact; name directories with snapshot, mode, host, and timestamp.
4. Record binary byte size and segment sizes (`text`, `data`, `bss`, total file), image size, and startup-only wall time. Startup is measured separately from steady-state FASTA time and uses the same process invocation and environment.

The existing work-profile evidence is a baseline only: `work-profiles/fasta.json` and `work-profiles-off/fasta.json` have matching dispatch/entry/op/exit counts (and matching output), so it does not demonstrate captured-leaf execution. The new run must prove commits with counters, not infer them from registration or equal output.

## 2. Correctness and exact-state artifacts

For each mode (interpreter reference, feature-off, feature-on), run `bench/benchmarksgame/fasta.ben 1000` and a larger fixed correctness input (record the chosen N). Save raw stdout, stderr, exit status, and SHA-256 output hash. Compare `1000` byte-for-byte with `bench/benchmarksgame/expected/fasta.1000.out`; compare the larger output byte-for-byte between all modes. Any mismatch fails promotion.

Capture a machine-readable activation report for every run, including selection/attachment, entry, successful numeric execution, seed-store commit, guard refusal by reason (layout/pending/alias/type), fallback, VM exit, and retired-original-PC/ops counters. Assert that feature-on has at least one actual native seed commit and that feature-off has zero captured-leaf commits. Report the complete counter set, not only aggregate native entries.

### Exact `gen-random` state trace

Add a test-only trace sink (disabled by default and excluded from timing runs) around each `gen-random` call. For each call record sequence number, invocation identity, input capture bit patterns `(seed, IA, IC, IM)`, output seed bit pattern, returned double bit pattern, and whether execution was interpreter, guard refusal/fallback, or captured commit. Record the trace for a deterministic small run and for the 1000-input run. Compare feature-on against interpreter at every record using raw IEEE-754 bits (including signed zero, infinities, NaN payloads where supported, subnormals, overflow/underflow, and division-by-zero cases in the focused differential harness). The expected arithmetic order is multiply, add, remainder (`fmod` semantics), store, reload, multiply by `1.0`, divide by `IM`; no tolerance comparison or reassociation is allowed. Include the final boxed seed and relevant frame slots after every call. A missing, extra, reordered, or bit-different trace record is a correctness failure.

Run the required leaf differential/forced-exit, alias/lifetime, pending-negative-offset, type/effect/error-order, revalidation/mutation, duplicate-descriptor, and unsupported-representation tests before performance measurement. Keep test-only exit injection and trace hooks out of measured artifacts.

## 3. Performance inputs and controls

* **Primary FASTA input:** `bench/benchmarksgame/fasta.ben 700000`, exactly as checked into the snapshot, with arguments passed in the same form for every mode. Save command line, input/script hash, output hash, and byte count. This is large enough to exercise the shared generator while remaining practical for paired CI/release runs.
* **Correctness input:** N=1000 as above; do not use it as the performance decision input.
* **Unrelated control:** use a checked-in benchmark that does not execute the captured FASTA leaf (prefer the existing benchmarksgame harness control with the same output-buffering and process shape; record the exact script and argument). Also run a generator-free/string-only control if available. The control must use identical artifact, environment, telemetry setting, and process protocol.
* **Isolated generator check:** invoke the existing focused generator harness (or a test-only FASTA mode that emits no output) with fixed draw count and seed; record state-trace hash and commit count. This separates captured arithmetic from output buffering and allocation costs.

Run with telemetry disabled for timing, then one non-timed telemetry-enabled run to collect counters. Do not mix traced, debug, sanitizer, or profiling binaries with timed samples.

## 4. Paired sampling (nine balanced rounds)

Pin each process to the same isolated core and keep thermal/power conditions stable. After artifact verification, perform at least three untimed warmups per artifact/mode; discard warmup results. Collect **nine paired rounds**, with both arms run once per round (18 timed invocations total), using balanced order to reduce drift:

```
A=feature-off, B=feature-on:
AB, BA, BA, AB, AB, BA, AB, BA, AB
```

Each `AB` or `BA` token is one pair; pair only the two invocations within that round for `log(T_on/T_off)`. This produces exactly nine A samples and nine B samples. Retain every raw wall-time sample (no online filtering). If a sample is interrupted or the host violates the predeclared stability checks, record and explain it; never silently delete it. Repeat the entire round set only under a predeclared rule (for example, host interference detected for both members of a pair), preserving the original data.

Measure end-to-end elapsed time with a monotonic high-resolution timer around the same process boundary. Separately record startup-only timing, steady-state runtime, output bytes, CPU time if available, and binary/image sizes. Report median, mean, MAD/IQR, and per-pair ratios. The primary comparison is feature-on / feature-off wall time; interpreter is a contextual baseline and not the paired promotion comparator.

## 5. Statistics and uncertainty

Before looking at results, declare the effect and noise rules. Compute the nine within-round paired log ratios `log(T_on/T_off)` and bootstrap the paired median (10,000 deterministic resamples, fixed documented PRNG seed); report the 95% percentile interval, median speedup `(1 - median(T_on/T_off))`, and interval transformed back to speedup. Also report a paired permutation/sign test result and the raw samples. Use the same procedure for the isolated generator and unrelated control.

The **expected effect threshold** is at least **5% faster end-to-end FASTA** (feature-on median at most 0.95× feature-off) with a 95% bootstrap interval entirely below 1.00×. Because this leaf is narrow and output buffering may dominate, a generator-only improvement is informative but insufficient. The unrelated control must remain within **2%** of feature-off (its 95% interval must not indicate a regression beyond 2%). Startup and artifact-size changes are reported separately; a startup increase above 5% or binary growth above 2% requires explicit review even if steady-state speed improves.

## 6. Promotion gate and report

Promote the feature from opt-in to its intended default only when all conditions hold:

1. Clean immutable snapshot and reproducible off/on build manifests are present; strict-FP and configuration identity are confirmed.
2. N=1000 and larger-output hashes match exactly across interpreter, off, and on; every focused differential and forced-exit test passes.
3. The feature-on trace is bit-identical to interpreter, including every seed store and returned value, and counters prove actual captured commits with no unexplained guard/fallback or alias/lifetime violations.
4. The paired nine-sample FASTA result meets the predeclared ≥5% median improvement and bootstrap criterion; isolated generator evidence is consistent with the claimed mechanism.
5. Unrelated controls meet the ≤2% regression rule; startup, size, allocation, and telemetry behavior are reviewed and within declared limits.
6. Raw samples, bootstrap script/output, traces, counters, hashes, environment, and artifact manifests are archived beside the release report. Run `git diff --check` and the repository’s applicable test/performance gates; do not promote on a microbenchmark or registration success alone.

If any gate fails, keep the feature disabled or abandon the specialization, document the failure and uncertainty, and retain both artifacts for reproduction. No timing result in this protocol is implied by the existing evidence; this document only defines the post-implementation measurement.
