# Weighted-reduction residency measurement protocol

**AI-authored; fixed before measurements at user direction.** This is a new,
narrow `sum += i * scale` pattern, not a repeat/tuning of the held S5 experiment.
No timings have been collected when this protocol is written.

## Candidate and comparison

Source: `(fn [n scale] (var total 0) (var i 0)
(while (< i n) (+= total (* i scale)) (++ i)) total)`.
Verify exact nine-instruction bytecode and native attachment before timing.
Compare the new resident region against the identical original bytecode emitted
by the existing boxed-slot native executor with only the new feature disabled.
Both descriptors live in the same executable/runtime, with identical C flags;
selection chooses which exact descriptor attaches to the same function shape.
The existing special-case one-argument numeric-sum is not the candidate.

## Correctness gates

Before timing: VM/control/resident result-bit equality; zero iterations and
arbitrary valid entry slots; all original entry PCs; tiny poll budgets,
auto_suspend, repeated resume; no type-guard effects before fallback; fractions,
signed zero, NaN/infinity guard refusal; exact parked PC and ALL frame slots.
Native activation must be asserted with a separate telemetry-enabled binary.
Measurement uses telemetry disabled, no profiler/census/hooks/sanitizers.

## Fixed timing run

- One warmup child per variant, excluded from results by protocol.
- 16 paired trials, order alternates AB then BA. No adaptive reruns, trimming
  or outlier rejection. Preserve failures and abort on output/exit mismatch.
- Each child computes n=1,000,000, scale=0.25, 100 repetitions through VM frame
  entry, fixed across variants. Initial fiber allocation and printing are outside
  the interval; 99 fiber resets, 100 resumes, result checks and checksum additions
  are inside. Quantum=0 disables budget interrupts but still executes the poll
  enable-flag path on every backedge. Each child has a fixed120-second timeout.
- C `clock_gettime(CLOCK_MONOTONIC)` brackets the repeated function execution.
  Report process-inclusive `/usr/bin/time -l` retired instructions when the
  platform supplies the counter, clearly distinguished from loop-body counts.
- Output includes exact checksum bits, elapsed nanoseconds and mode; compare
  checksum across all children. Record executable/source hashes, compiler
  version/flags and run order before interpreting results.
- Report every observation, median elapsed per variant, geometric mean paired
  resident/control ratio and a fixed-seed paired-bootstrap 95% interval
  (10,000 resamples). A result is local to this workload and target. No global
  VM, SBCL, Rust or application-release speedup inference.

## Assembly gate

Generate optimized ARM64 assembly from the measured source/flags. Identify
multiply/add/counter arithmetic, comparison/branch, polls, tag checks and
load/store/spill sites. Count static body instructions only for an explicitly
named basic-block path. Do not equate that with measured dynamic instructions.
A poll call may require preserved registers or spills: report it even if it
means the desired fully resident inner loop is not achieved.
