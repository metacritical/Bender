# TTFX fixture correctness repair proposal

AI-authored proposal under user direction. This is a design and illustrative patch, **not applied or tested**. The sibling checkout `/Users/pankajdoharey/Development/Projects/ML/ttfx` was inspected read-only; no sibling or runtime edits, builds, or benchmark runs were performed. Source: `docs/internals/ttfx-p0-p1-instrumentation-results.md` and the exact sibling `bench/bender-sbcl/p0-{bender.ben,sbcl.lisp,run.py}`, `janet-port/src/easing.ben`, and `sbcl-port/src/easing.lisp`. The sibling fixtures were already untracked per the report; re-check their contents and worktree before any later application. The patch below is a proposal for those files, not an authorization to modify them.

## P0 bounded repair

Bender starts `out` as eight zero bytes; SBCL currently starts it as NIL, so zero steps fails in `line`. Define zero steps as no transition, unchanged initial state, zero output and checksum. Restrict both inputs to a single nonnegative decimal integer within a documented bound (suggest 0..1000000) or default 1024; reject malformed, negative, fractional, extra and out-of-range arguments consistently before running. This bound is a fixture contract, not an RNG limit. Bender's `scan-number` alone is not sufficient validation. Suggested source change:

```diff
--- a/bench/bender-sbcl/p0-sbcl.lisp
+++ b/bench/bender-sbcl/p0-sbcl.lisp
@@
-         (checksum 0) out)
+         (checksum 0) (out 0))
```

Implement the input validation in both fixtures with tests rather than relying on this one-line change. Verify 0, 1, 2, 1024 and chosen upper boundary; independently derive and freeze full output/state vectors for 0, 1, 2 and 1024 from a separately reviewed xoshiro256++ reference (unsigned 64-bit arithmetic, little-endian serialization), not from either implementation. Also test intermediate outputs/state, not merely the checksum. Reject invalid input with nonzero status; do not require identical diagnostic wording. Zero output means no output word has been generated, not that the first word is zero.

### Runner proposal

The inspected runner sets `JANET_NO_PROFILE=1` in correctness only and discards stdout of each timed run. Retain the exact effective environment for every child, capture bytes, compare each execution to the frozen oracle for its steps, and abort the **entire** timing report on any mismatch or nonzero exit. Do not allow a passing preflight to bless later samples. Illustrative diff against the existing 1024-step runner (the frozen oracle is a new fixture obtained independently as above):

```diff
--- a/bench/bender-sbcl/p0-run.py
+++ b/bench/bender-sbcl/p0-run.py
@@
-def run(cmd):
-    t=time.perf_counter_ns(); p=subprocess.run(cmd,cwd=ROOT,text=True,capture_output=True,check=False); ms=(time.perf_counter_ns()-t)/1e6
+def run(cmd, env, expected):
+    t=time.perf_counter_ns(); p=subprocess.run(cmd,cwd=ROOT,capture_output=True,env=env,check=False); ms=(time.perf_counter_ns()-t)/1e6
     if p.returncode: raise RuntimeError(f'{cmd} exit {p.returncode}: {p.stderr}')
+    if p.stdout != expected: raise RuntimeError(f'{cmd}: timed output mismatch')
     return p.stdout,ms
@@
-    env=os.environ.copy(); env['JANET_NO_PROFILE']='1'
+    env=os.environ.copy(); env['JANET_NO_PROFILE']='1'
+    expected=(ROOT / 'bench/bender-sbcl/p0-oracle-1024.txt').read_bytes()
@@
-        p=subprocess.run(cmd,cwd=ROOT,text=True,capture_output=True,env=env,check=False)
+        p=subprocess.run(cmd,cwd=ROOT,capture_output=True,env=env,check=False)
@@
-        outs.append(p.stdout); hashes.append(hashlib.sha256(p.stdout.encode()).hexdigest())
+        if p.stdout != expected: raise SystemExit(f'correctness oracle mismatch {cmd}')
+        outs.append(p.stdout); hashes.append(hashlib.sha256(p.stdout).hexdigest())
@@
-        raise SystemExit('correctness mismatch\n' + outs[0] + '\n---SBCL---\n' + outs[1])
+        raise SystemExit('correctness mismatch')
@@
-            _,ms=run(cmd); (samples[name].append(ms) if i else None)
+            _,ms=run(cmd,env,expected); (samples[name].append(ms) if i else None)
```

Same bytes and environment apply to warmups, preflight and retained runs; preserve inherited variables and set the documented override deliberately. Record the non-secret relevant environment, command, executable/source/oracle hashes, tool versions and raw samples; do not dump the full environment. Determine whether `BENDER_NO_PROFILE` also applies for the selected executable and record/hold it fixed rather than silently substituting it for `JANET_NO_PROFILE`. Do not print a final successful report after a late failure. stderr is diagnostic, not part of stdout oracle. In Janet-side tests for a future extracted runner, use fake subprocesses to assert inherited sentinel plus override, and inject wrong output/nonzero exit on a later timed invocation; verify failure and no timing summary. Test byte-exact newline/extra-output failures and warmup failures too. No sibling paths should be written by the test; use temporary files in the Janet workspace.

## Startup and kernel are different metrics

The existing `perf_counter_ns` surrounds a fresh script subprocess: it includes startup, loading/compilation, initialization, kernel, output and OS scheduling. Keep it as explicitly named **process end-to-end wall time**, not kernel time. Do not subtract a zero-step process duration and call the difference kernel time. For a separate future kernel metric, precompile SBCL FASL and Bender AOT in a scratch directory outside the sibling; establish actual Bender native entry with telemetry/evidence before labeling it native. Start one process, load/init and warm it before a monotonic in-process timer around a fixed number of transitions; stop before formatting and I/O, consume and validate final state/output after the timer. Account for checksum work explicitly: either label it kernel-plus-checksum or measure a separately validated transition-only loop with observable final state and anti-elision evidence. Ensure identical logical step counts and report representations and allocations rather than claiming they are matched. Run predeclared randomized or balanced paired blocks, retain raw values and warmups, record timer resolution and GC policy, and report distributions; invalid samples invalidate their block. End-to-end and kernel timings must never be pooled or compared as the same measurement. Precompilation, instrumentation and experiments require separate authorization; none were done here.

## P1 proposed contract — pending agreement

There is no existing matched P1 workload. This is a deliberately narrow **synthetic** `out_quad` proposal; it is not a specification of all TTFX easing or proof of libm `pow` parity. The existing implementations both use `1 - (1-p)*(1-p)` for this function. Fix input order to `p = k/8`, integer k=0..8, including endpoints and 0.5. Evaluate exactly these three binary64 operations, each rounded to nearest, ties-to-even: `a = 1.0 - p`, `b = a * a`, `y = 1.0 - b`; no reassociation, FMA, extended-precision intermediates, fast-math or flush-to-zero. All constants and inputs are exact binary64; reject nonfinite and out-of-domain values in this fixture. Outputs are positive zero at k=0 and finite, with exact expected binary64 bits below; compare each 64-bit word, not decimal rendering, with big-endian hex representation independent of host byte order. Since each result is an exactly representable multiple of 1/64, an independent rational oracle computes `k*(16-k)/64` and encodes it as binary64; publish the generator and review it independently before freezing vectors. No tolerance is permitted for this narrow contract. Tests must include a deliberately modified bit and a rounding-mode/configuration failure; establish actual floating environment and compiler flags rather than assuming them. Branch tests around 0.5 belong to a later `in_out_quad` contract, not to this unbranched one. No checksum replaces per-value validation.

| k | expected binary64 hex |
|---:|:---|
| 0 | 0000000000000000 |
| 1 | 3fce000000000000 |
| 2 | 3fdc000000000000 |
| 3 | 3fe3800000000000 |
| 4 | 3fe8000000000000 |
| 5 | 3feb800000000000 |
| 6 | 3fee000000000000 |
| 7 | 3fef800000000000 |
| 8 | 3ff0000000000000 |

Before timing, compare both fixtures against these independent per-input outputs and validate every timed execution; pin exact call order and repetitions in a separately versioned fixture, keep results observable, and label name dispatch, indexing and checksumming if timed. This small dyadic grid cannot detect all nonconforming intermediate rounding; add independently generated non-dyadic bit-pattern edge cases before claiming general binary64 conformance. Other easing functions, especially `dpow`/`math/pow`, need their own libm policy (pinned implementation or independently justified ULP bounds), not this bit-exact claim. Tracker/sequence work is separate: test zero total, completion and post-completion (including unchanged delta), reset, resequence, empty sequence, clamp and truncation; explicitly define added/removed half-open slices and test nonmonotonic easing. Do not infer those semantics from the scalar oracle.

## Acceptance gates and limits

1. Reconfirm source versions and sibling cleanliness; work only in an authorized copy or Janet-side fixtures. Do not overwrite the sibling's existing work.
2. Apply/review proposals there; execute boundary/invalid/independent known-answer tests and injected runner-failure tests. Verify both 0-step states and all oracle bytes.
3. Review P1 contract and rational vector generator independently; verify actual rounding and every output for both implementations, including negative tests. Only then design performance fixtures.
4. If later authorized, build separately and record compiler/runtime versions, artifacts, actual native-entry proof, timers and raw data; any failed validation suppresses performance conclusions. This document makes no current correctness or performance claim.
