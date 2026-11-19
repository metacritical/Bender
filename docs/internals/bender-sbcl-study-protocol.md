# Fixed six-workload comparative-study protocol

**AI-authored, user-directed.** New measurement study, not runtime tuning.
Frozen before any study timing. Prior weighted reduction is reused from its
completed evidence, not rerun. Held S5 nbody20/escape400/sum-arr100000/bits-loop
experiments remain untouched.

## Matrix (in this exact case order)

| Case | n | scale | repetitions | Purpose |
|---|---:|---:|---:|---|
| study-for | 1,000,000 | .25 | 10 | Source `for` counted reduction |
| study-nested | 256 | .25 | 20 | Nested affine reduction |
| study-branch | 1,000,000 | .25 | 10 | Taken/untaken numeric branch |
| study-div | 200,000 | .25 | 10 | Harmonic real division |
| study-call | 128 | .25 | 20 | Nested direct calls to spectralnorm-shaped A |
| study-mandel | 200 | .25 | 3 | Reference-order50-iteration Mandelbrot grid |

All numeric induction/bounds and recurrence intermediates are doubles unless
a source inspection explicitly identifies a mismatch (then no matched claim).
SBCL speed3/safety3, helper calls NOTINLINE when calls are the intended workload,
separate FP multiply/add retained and actual disassembly checked. Bender VM
bytecode compiled with current committed runtime; default frame executor
eligibility emits accepted exact descriptors for live source functions and
helpers, explicitly registered in native mode. This is a controlled frame-
executor comparison, not a claim that ordinary no-profile AOT chooses all the
same definitions. Normal AOT generation coverage is inventoried separately.
No linked Tier-A alias substitution in this controlled harness. Weighted
resident experiment switch is OFF here; no new optimization is implemented.

## Gates before timed children

Save source hashes and bytecode words/counts for ALL compared functions.
Compile SBCL FASL before trials. Dynamic runtime arguments prevent constant
elimination; inspect code to ensure actual loops/calls. Compare exact per-call
and accumulated checksum bits for each case at declared inputs. No tolerance
will be chosen after observing a mismatch; failed cases are excluded from
performance conclusions WITH failure records, not replaced by new workloads.
For Mandelbrot, separately compare a fixed representative point escape-count
vector in addition to grid checksum. Native activation requires per-definition
entries/ops/VM exits and helper coverage, not merely successful registration.
Interpreter mode must have no native registrations/automatic attachment.

## Execution

- One excluded warmup per language/case.
-8retained alternating pairs per case: Bender-native/SBCL on even indices,
SBCL/Bender-native on odd. Six cases sequential in table order; no concurrency
with other measurement/build jobs.
- One additional interpreter correctness observation per case, at the same
inputs/repetitions; save elapsed/resources but NO paired interpreter speed
claim. It validates source results and native-off state, not a third paired
comparison. User-facing table labels interpreter figures descriptive only.
- Fixed120-second per-child process-group timeout, all output/status retained.
Any nonzero/mismatched case stops that case; no retry, replacement trial,
trimming/outlier drop or workload enlargement. Continue other fixed cases only
with explicit failed-case status; never silently filter failures.
- `/usr/bin/time -l` records process instructions/cycles; clocks inside each
runtime record execution interval with reset/resume/call/checksum costs stated.
Startup, source parse versus FASL/core load, printing and teardown differ and
remain INCLUDED in process counters. No startup subtraction.
- Pair ratios SBCL/Bender; medians and geometric paired means, bootstrap95%
with fixed seed20261119 and10,000resamples. Report per-case only, no universal
language ranking or cross-case aggregate. Short intervals/startup dominance
remain qualified or inconclusive, never tuned away.

## Artifact-size/instruction accounting

Preserve raw bytes and exact symbol/address ranges. Bender bytecode bytes=
4*wordcount; this is NOT native bytes. Native executor symbol machine bytes
exclude shared VM/trampoline/poll/TLS helpers; SBCL XEP/body ranges must not be
double-counted, literal pools/headers/padding separate where observable. Record
all generated files/executable sizes too but do not confuse file bytes with
function machine code. Static instruction paths only when unambiguously bounded;
branch arms and nested loop paths shown separately or marked variable. Calls,
polls, guards and spills are never omitted from the explanation. Whole-process
retired instructions are not isolated hot-body PMU counts.

## Coverage census

Compare baseline74c7ed76 tools and current7645d666 tools using the SAME current
runtime, typed selection disabled for old-reader compatibility, unprofiled fixed
fixtures. Report Tier-A kernels, frame executor descriptors, weighted resident
pattern matches, refusal reasons and separately actual activation. This is a
tools-controlled emission census, not a rebuilt historical-runtime performance
comparison. Report the one newly implemented exact specialization separately
from four guarded opcodes and the number of benchmark functions emitted.
