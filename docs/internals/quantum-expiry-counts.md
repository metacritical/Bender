# Quantum expiry counts

**AI-authored diagnostic measurement**, at the user’s direction. No repository source was edited; instrumentation and builds were confined to an archived scratch checkout. Timings are contextual, not performance evidence.

## Method and provenance

- Source: `git archive HEAD` at `d44ef9bbbd45adad289e5aa8ad3df15f76daa029`, scratch root `/private/tmp/quantum-counts.b31c36`; macOS Darwin 25.6.0 arm64, Apple M2 Pro, Apple clang 21.0.0. Instrumented `build/bender` SHA-256 `e102fcd56bc327848ad5cfc22ec52e8d061940aa854aa98918cb18b9e92378f4`.
- `make -j4 NATIVE_EXECUTORS=1`; `python3 checkout/bench/benchmarksgame/compare-tuples.py build <scratch-root> --arms plain,native`. This driver uses `BENDER_NO_PROFILE=1`, `BENDER_NATIVE_EXECUTORS=1`, `BENDER_TOOLS=<scratch>/checkout/tools`, `/usr/bin/clang`, and for native adds `--native --no-auto-pgo`; plain has neither flag.
- Run each image once with `BENDER_NO_PROFILE=1`, native additionally `BENDER_NATIVE_EXECUTORS=1`; off additionally `BENDER_TIMESLICE=0`. `/usr/bin/time -p` supplies real/user/sys. Perf inputs match the driver: fasta 700000, binary-trees 16, k-nucleotide stdin, mandelbrot 1600, spectralnorm 5500, nbody 5000000, fannkuch 10, revcomp stdin, regex-redux stdin. Generated stdin using scratch plain fasta 400000, SHA-256 checked against `expected/perf/input.400000.fa.sha256`. Every measured stdout passed its independent `expected/perf` SHA-256 or `.out` oracle, and exit status was zero.
- Machine was not required to be idle. `vm.loadavg` before/after each run is below; the supplemental spectralnorm 1000 runs overlapped the spectralnorm 5500 plain run, so its timing is particularly contaminated. Time-gated fairness polls and kevent calls depend on wall-clock scheduling/load and are not deterministic; other counts may also vary with execution path or external activity. No repeatability study was performed.
- Native count increments only for a quantum trip at `bender_native_poll` that propagates as a native executor interrupt; interpreter count is the interpreter decrement reaching zero after auto-suspend short circuit. Generated images were inspected: no `bender_native_poll_visible` inline bypass or generated `poll_room`/`poll_consume` calls. Counters are process-global, non-atomic and intended only for these single-thread workloads, not a general concurrent instrumentation tool. All observed runs satisfy resumes = native + interpreter + 1, a useful but not exhaustive sanity check. Timeslice-off arms show zero of both expiry types.
- Resumes count `run_vm` entries that bump native epoch, including initial entry. Revalidations count same-descriptor stale-epoch structural checks when the **latest** epoch increment was a resume; this is a conservative operational attribution, not proof that no earlier publication/debugger invalidation contributed. Matches counts all calls to `native_structure_matches`, including registration/attachment. Fair counts the scheduler fairness-gate calls to `bender_loop1_poll_now`, not other callers. Kevent counts all calls in `ev.c`, including setup and EINTR retries.
- Binary-trees native emitted `native executor registration refused id=3`; its zero native expiries are therefore not evidence of a functioning native executor for that definition.

## Counts

Rates are (native + interpreter expiries) / measured real seconds. P = plain AOT, N = native AOT, N-off = native with timeslicing disabled. Reval = resume-epoch-attributed structural revalidations; match = all structural comparison calls.

| Program (perf size) | Arm | Native expiry | Interpreter expiry | Resumes | Reval | Match | Fair polls | kevent | Real s | User s | Sys s | Expiries/s |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| fasta | P | 0 | 378,811 | 378,812 | 0 | 0 | 1,161 | 1,163 | 1.33 | 1.28 | 0.02 | 284,820 |
| fasta | N | 176,081 | 202,730 | 378,812 | 756,888 | 756,892 | 1,440 | 1,442 | 2.15 | 1.65 | 0.01 | 176,191 |
| binary-trees | P | 0 | 376,530 | 376,531 | 0 | 0 | 1,573 | 1,575 | 2.76 | 2.09 | 0.15 | 136,424 |
| binary-trees | N | 0 | 376,530 | 376,531 | 0 | 2 | 1,662 | 1,664 | 2.99 | 2.20 | 0.17 | 125,930 |
| k-nucleotide | P | 0 | 282,249 | 282,250 | 0 | 0 | 1,637 | 1,639 | 2.96 | 2.43 | 0.05 | 95,354 |
| k-nucleotide | N | 111,389 | 170,860 | 282,250 | 282,256 | 282,260 | 2,034 | 2,036 | 3.30 | 2.72 | 0.07 | 85,530 |
| mandelbrot | P | 0 | 333,554 | 333,555 | 0 | 0 | 1,838 | 1,840 | 2.70 | 2.13 | 0.04 | 123,539 |
| mandelbrot | N | 306,388 | 27,166 | 333,555 | 333,554 | 333,555 | 844 | 846 | 1.38 | 0.90 | 0.01 | 241,706 |
| mandelbrot | N-off | 0 | 0 | 1 | 0 | 1 | 0 | 2 | 0.83 | 0.81 | 0.00 | 0 |
| spectralnorm | P | 0 | 18,242,450 | 18,242,451 | 0 | 0 | 61,430 | 61,432 | 73.22 | 70.79 | 0.86 | 249,146 |
| spectralnorm | N | 18,242,450 | 0 | 18,242,451 | 18,242,509 | 18,242,512 | 23,340 | 23,342 | 24.64 | 23.85 | 0.31 | 740,359 |
| spectralnorm | N-off | 0 | 0 | 1 | 0 | 3 | 0 | 2 | 19.79 | 19.61 | 0.13 | 0 |
| nbody | P | 0 | 6,080,404 | 6,080,405 | 0 | 0 | 11,193 | 11,195 | 12.57 | 11.82 | 0.09 | 483,723 |
| nbody | N | 5,552,765 | 527,639 | 6,080,405 | 11,105,534 | 11,105,539 | 10,078 | 10,080 | 11.22 | 10.53 | 0.09 | 541,925 |
| nbody | N-off | 0 | 0 | 1 | 0 | 5 | 0 | 2 | 8.54 | 8.46 | 0.06 | 0 |
| fannkuch | P | 0 | 1,803,671 | 1,803,672 | 0 | 0 | 3,613 | 3,615 | 4.33 | 3.77 | 0.04 | 416,552 |
| fannkuch | N | 1,735,525 | 68,146 | 1,803,672 | 3,595,647 | 3,595,649 | 2,977 | 2,979 | 3.61 | 3.09 | 0.03 | 499,632 |
| revcomp | P | 0 | 141,712 | 141,713 | 0 | 0 | 284 | 286 | 0.76 | 0.30 | 0.01 | 186,463 |
| revcomp | N | 101,176 | 40,536 | 141,713 | 141,718 | 141,721 | 323 | 325 | 0.82 | 0.34 | 0.01 | 172,820 |
| regex-redux | P | 0 | 0 | 1 | 0 | 0 | 0 | 2 | 1.56 | 1.11 | 0.01 | 0 |
| regex-redux | N | 0 | 0 | 1 | 0 | 2 | 0 | 2 | 1.56 | 1.11 | 0.01 | 0 |

## Historical context: rough implied cost per expiry

These are **rough estimates, not measured costs**: historical single-run timeslice-off deltas come from separate runs and binaries; the divisor is this diagnostic build’s total native + interpreter expiry count at the corresponding size. The deltas also include per-poll enabled/disabled overhead, scheduler, revalidation and unrelated noise; no attribution or causal cost follows.

| Workload | Prior on → off real seconds | Count used | Delta / expiry (ns), rough |
|---|---:|---:|---:|
| nbody | 10.46 → 8.35 | 6,080,404 | 347.0 |
| spectralnorm 1000 | 0.77 → 0.64 | 603,241 | 215.5 |
| mandelbrot | 0.88 → 0.78 | 333,554 | 299.8 |

The supplemental spectralnorm 1000 native count was 603,241 native / 0 interpreter, versus 0 / 0 with timeslicing off. Both outputs matched the separately executed plain 1000 output (`1.274224148`); there is no tracked perf oracle at 1000, so this is cross-arm agreement, not an independent reference. This extra count is solely to match the historical 1000-size delta.

## Load context

Each entry is `vm.loadavg` (1, 5, 15 minute) immediately before → after the run.

| Program | Arm | Before | After |
|---|---|---|---|
| fasta | plain | `{ 5.73 8.86 6.17 }` | `{ 5.73 8.86 6.17 }` |
| fasta | native | `{ 5.73 8.86 6.17 }` | `{ 5.91 8.84 6.18 }` |
| binary-trees | plain | `{ 5.91 8.84 6.18 }` | `{ 5.91 8.84 6.18 }` |
| binary-trees | native | `{ 5.91 8.84 6.18 }` | `{ 5.83 8.78 6.18 }` |
| k-nucleotide | plain | `{ 5.83 8.78 6.18 }` | `{ 5.85 8.73 6.18 }` |
| k-nucleotide | native | `{ 5.85 8.73 6.18 }` | `{ 5.85 8.73 6.18 }` |
| mandelbrot | plain | `{ 5.85 8.73 6.18 }` | `{ 5.62 8.64 6.16 }` |
| mandelbrot | native | `{ 5.62 8.64 6.16 }` | `{ 5.62 8.64 6.16 }` |
| mandelbrot | native-off | `{ 5.62 8.64 6.16 }` | `{ 5.62 8.64 6.16 }` |
| spectralnorm | plain | `{ 5.62 8.64 6.16 }` | `{ 4.26 7.58 5.96 }` |
| spectralnorm | native | `{ 4.26 7.58 5.96 }` | `{ 4.17 7.29 5.91 }` |
| spectralnorm | native-off | `{ 4.17 7.29 5.91 }` | `{ 4.04 7.06 5.86 }` |
| nbody | plain | `{ 4.04 7.06 5.86 }` | `{ 4.12 6.98 5.84 }` |
| nbody | native | `{ 4.12 6.98 5.84 }` | `{ 4.01 6.81 5.80 }` |
| nbody | native-off | `{ 4.01 6.81 5.80 }` | `{ 4.17 6.80 5.80 }` |
| fannkuch | plain | `{ 4.17 6.80 5.80 }` | `{ 4.08 6.74 5.78 }` |
| fannkuch | native | `{ 4.08 6.74 5.78 }` | `{ 3.99 6.67 5.77 }` |
| revcomp | plain | `{ 3.99 6.67 5.77 }` | `{ 3.99 6.67 5.77 }` |
| revcomp | native | `{ 3.99 6.67 5.77 }` | `{ 3.99 6.67 5.77 }` |
| regex-redux | plain | `{ 3.99 6.67 5.77 }` | `{ 3.99 6.63 5.76 }` |
| regex-redux | native | `{ 3.99 6.63 5.76 }` | `{ 3.99 6.63 5.76 }` |

## Scratch-only instrumentation patch

The patch below was applied only to the archived checkout. It is diagnostic rather than a production change; the pre-existing comment asserting identical poll expressions becomes stale in this scratch variant.

```diff
--- a/src/core/vm.c
+++ b/src/core/vm.c
@@ -58,6 +58,14 @@
 #include <unistd.h>
 #endif
 
+/* Scratch-only AI-authored counters; single-thread benchmark diagnostics. */
+unsigned long long qc_native, qc_interp, qc_resumes, qc_revalidations, qc_matches, qc_fair, qc_kevent;
+unsigned long long qc_resume_epoch;
+static int qc_native_trip;
+static void qc_dump(void) {
+    fprintf(stderr, "QC native=%llu interp=%llu resumes=%llu revalidations=%llu matches=%llu fair=%llu kevent=%llu\n", qc_native, qc_interp, qc_resumes, qc_revalidations, qc_matches, qc_fair, qc_kevent);
+}
+static int qc_registered;
 /* Virtual registers
  *
  * One instruction word
@@ -330,13 +338,16 @@
 /* Keep the disabled interpreter path inline and unchanged. Both paths use
  * exactly this expression, including auto_suspend's short circuit. */
 #define vm_poll_condition(COND) ((COND) && (bender_atomic_load_relaxed(&bender_vm.auto_suspend) || \
-            (bender_vm.quantum && --bender_vm.quantum_remaining <= 0)))
+            (bender_vm.quantum && --bender_vm.quantum_remaining <= 0 && (++qc_interp, 1))))
 BENDER_HOT int bender_native_poll(int condition) {
 #ifdef BENDER_NO_INTERPRETER_INTERRUPT
     (void)condition;
     return 0;
 #else
-    return vm_poll_condition(condition);
+    if (!condition) return 0;
+    if (bender_atomic_load_relaxed(&bender_vm.auto_suspend)) return 1;
+    if (bender_vm.quantum && --bender_vm.quantum_remaining <= 0) { qc_native_trip = 1; return 1; }
+    return 0;
 #endif
 }
 
@@ -621,7 +632,7 @@
         BenderNativeStep step;
         if (!private_active || !bender_native_private_dispatch(f, d, pc, &private_ctx, &step))
             step = d->native_code->execute(f, d, pc);
-        if (step == BENDER_NATIVE_INTERRUPT) return step;
+        if (step == BENDER_NATIVE_INTERRUPT) { if (qc_native_trip) { qc_native++; qc_native_trip = 0; } return step; }
         if (step == BENDER_NATIVE_FRAME) {
             /* Chain DOWN: bender_native_call_enter already pushed the callee
              * frame and did JOP_CALL's GC check. */
@@ -2271,7 +2282,9 @@
      * breakpoints, raw C edits while parked) is re-detected by the full
      * exact compare at this resume's first native region entry. */
     bender_vm.native_epoch++;
+    qc_resumes++; qc_resume_epoch = bender_vm.native_epoch;
 #endif
+    if (!qc_registered) { atexit(qc_dump); qc_registered = 1; }
 
     /* opcode -> label lookup if using clang/GCC */
 #ifdef BENDER_USE_COMPUTED_GOTOS
--- a/src/core/native_registry.c
+++ b/src/core/native_registry.c
@@ -90,7 +90,9 @@
  * creation — so the VM amortizes it to the first validation of a
  * (definition, descriptor) pair. bender_native_matches (both parts) stays
  * the full authority for registration, attachment and direct calls. */
+extern unsigned long long qc_matches, qc_revalidations, qc_resume_epoch;
 BENDER_HOT static int native_structure_matches(BenderFuncDef *d, const BenderNativeCode *n) {
+    qc_matches++;
     if (!n || !n->execute || !n->words || n->length <= 0 ||
             n->slotcount < 0 || n->arity < 0 || n->min_arity < 0 ||
             n->max_arity < n->min_arity || n->constants_length < 0 ||
@@ -209,6 +211,7 @@
      * (native_inline_epoch, code-mutation epoch): otherwise a definition
      * edited in a way only this full compare notices could keep inline
      * bodies running while region entry already refuses it. */
+    if (d->native_verified == n && d->native_verified_epoch != bender_vm.native_epoch && qc_resume_epoch == bender_vm.native_epoch) qc_revalidations++;
     if (!native_structure_matches(d, n)) { d->native_inline_epoch = 0; return 0; }
     if (d->native_verified != n && bender_verify(d) != 0) { d->native_inline_epoch = 0; return 0; }
     d->native_verified = n;
--- a/src/core/ev.c
+++ b/src/core/ev.c
@@ -2738,6 +2738,7 @@
  * Used by ev/pump, which must never re-enter the task scheduler from inside a
  * live fiber, and by bulk cross-lane callers (proc/spawn) that must drain the
  * self-pipe while they work. */
+extern unsigned long long qc_fair, qc_kevent;
 void bender_loop1_poll_now(void);
 
 /* P0 fairness tick (gmp-scheduler-design.md section 5, step 1; Go's
@@ -2806,7 +2807,7 @@
             bender_sched_tick = 0;
             if (bender_probe_now_ns() - bender_sched_last_poll_ns >= BENDER_SCHED_FAIR_NS) {
                 bender_lane_probe_self()->fair_ticks += 1;
-                bender_loop1_poll_now(); /* stamps bender_sched_last_poll_ns */
+                qc_fair++; bender_loop1_poll_now(); /* stamps bender_sched_last_poll_ns */
                 bender_proc_inbox_drain();
                 /* Whatever the tick queued is at the tail: the next
                  * runnext handoff goes behind it (streak cap above). */
@@ -3607,7 +3608,7 @@
     }
     int status;
     do {
-        status = kevent(bender_vm.kq, kevs, length, NULL, 0, NULL);
+        status = (qc_kevent++, kevent)(bender_vm.kq, kevs, length, NULL, 0, NULL);
     } while (status == -1 && errno == EINTR);
     if (status == -1) {
         stream->flags |= BENDER_STREAM_UNREGISTERED;
@@ -3637,7 +3638,7 @@
     }
     int status;
     do {
-        status = kevent(bender_vm.kq, kevs, length, NULL, 0, NULL);
+        status = (qc_kevent++, kevent)(bender_vm.kq, kevs, length, NULL, 0, NULL);
     } while (status == -1 && errno == EINTR);
     bender_register_stream_impl(stream, 0);
 }
@@ -3654,7 +3655,7 @@
     }
     int status;
     do {
-        status = kevent(bender_vm.kq, kevs, length, NULL, 0, NULL);
+        status = (qc_kevent++, kevent)(bender_vm.kq, kevs, length, NULL, 0, NULL);
     } while (status == -1 && errno == EINTR);
     /* Status might be -1 on BSDs for subprocesses */
     stream->flags |= BENDER_STREAM_UNREGISTERED;
@@ -3685,14 +3686,14 @@
         if (zero_wait) {
             ts.tv_sec = 0;
             ts.tv_nsec = 0;
-            status = kevent(bender_vm.kq, NULL, 0, events,
+            status = (qc_kevent++, kevent)(bender_vm.kq, NULL, 0, events,
                             BENDER_KQUEUE_MAX_EVENTS, &ts);
         } else if (bender_vm.timer_enabled || has_timeout) {
             timestamp2timespec(&ts, BENDER_KQUEUE_INTERVAL(timeout));
-            status = kevent(bender_vm.kq, NULL, 0, events,
+            status = (qc_kevent++, kevent)(bender_vm.kq, NULL, 0, events,
                             BENDER_KQUEUE_MAX_EVENTS, &ts);
         } else {
-            status = kevent(bender_vm.kq, NULL, 0, events,
+            status = (qc_kevent++, kevent)(bender_vm.kq, NULL, 0, events,
                             BENDER_KQUEUE_MAX_EVENTS, NULL);
         }
     } while (status == -1 && errno == EINTR);
@@ -3751,7 +3752,7 @@
         EV_SETx(&kev, BENDER_EVQ_IDENT, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
         int st;
         do {
-            st = kevent(vm->kq, &kev, 1, NULL, 0, NULL);
+            st = (qc_kevent++, kevent)(vm->kq, &kev, 1, NULL, 0, NULL);
         } while (st == -1 && errno == EINTR);
         if (st != -1) return;
     }
@@ -3775,7 +3776,7 @@
     EV_SETx(&event, bender_vm.selfpipe[0], EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, bender_vm.selfpipe);
     int status;
     do {
-        status = kevent(bender_vm.kq, &event, 1, NULL, 0, NULL);
+        status = (qc_kevent++, kevent)(bender_vm.kq, &event, 1, NULL, 0, NULL);
     } while (status == -1 && errno != EINTR);
     if (status == -1) goto error;
 #ifdef EVFILT_USER
@@ -3783,7 +3784,7 @@
      * extra descriptor). Without it wakes fall back to a pipe event. */
     EV_SETx(&event, BENDER_EVQ_IDENT, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, &bender_vm.p2_evq);
     do {
-        status = kevent(bender_vm.kq, &event, 1, NULL, 0, NULL);
+        status = (qc_kevent++, kevent)(bender_vm.kq, &event, 1, NULL, 0, NULL);
     } while (status == -1 && errno == EINTR);
     bender_vm.p2_wakefd = (status == -1) ? -1 : 1;
 #endif
```

## Follow-up: revalidation attribution (2026-11-25)

**AI-authored scratch-only diagnostic.** The existing instrumented archived checkout was extended with fixed-size, allocation-free aggregation at each resume-epoch-attributed structural compare; all seven `bender_native_revalidate` caller sites were tagged. The site counts below identify the *caller of revalidate*, whose structural compare is at `native_registry.c:212` in the archived source. “VM entry” is `vm_native` (`vm.c:300`); “chain regate” is the trampoline (`vm.c:655`). All other tagged sites recorded zero. Source line is `def->sourcemap[0].line` (first mapped bytecode instruction, not necessarily the `defn` declaration). The bounded table did not overflow. Name/source/line collisions would coalesce; none are evident here.

Each native perf-size run passed the independent `expected/perf` output oracle. Counts of resume-epoch-attributed revalidations exactly match the earlier runs despite intervening load; that is not a general guarantee of determinism. The attribution retains the earlier qualification: the latest epoch bump was a resume, not proof that an earlier publication or debugger invalidation could not contribute. Per-definition epochs count distinct matching resume epochs; “multiple” counts epochs in which that definition was compared more than once.

| Program | Definition | First mapped line | VM entry | Chain regate | Other sites | Distinct epochs | Multiple |
|---|---|---:|---:|---:|---:|---:|---:|
| nbody | `energy` | 90 | 3 | 0 | 0 | 3 | 0 |
| nbody | `main` | 104 | 50,252 | 4,974,876 | 0 | 5,025,128 | 0 |
| nbody | `advance` | 67 | 6,080,403 | 0 | 0 | 6,080,403 | 0 |
| spectralnorm | `Au` | 10 | 9,121,175 | 0 | 0 | 9,121,175 | 0 |
| spectralnorm | `Atu` | 17 | 9,121,176 | 0 | 0 | 9,121,176 | 0 |
| spectralnorm | `main` | 28 | 158 | 0 | 0 | 158 | 0 |
| fannkuch | `count-flips` | 13 | 1,803,670 | 0 | 0 | 1,803,670 | 0 |
| fannkuch | `fannkuch-core` | 33 | 305,341 | 1,486,636 | 0 | 1,791,977 | 0 |
| mandelbrot | `mandel-iter` | 21 | 333,554 | 0 | 0 | 333,554 | 0 |

**Nbody conclusion:** the claim “advance and main each revalidate once per resume” is false as a universal statement. Of 6,080,405 `run_vm` entries, `advance` revalidated in 6,080,403 distinct epochs and `main` in 5,025,128; neither did so twice in one epoch. `energy` added three comparisons. Aggregate counts cannot establish the exact overlap between the `advance` and `main` epoch sets, and initial entry and interpreter-only work prevent identifying the missing entries solely as one cause. The 11,105,534 comparisons total exactly the preceding count.

**Timing ablations:** held at the parent’s explicit instruction while the separate port-verification work is running. No ablation has been run; the quiet monitor was stopped before its first 60-second window completed. It must be restarted, and the specified two consecutive quiet 60-second checks achieved, before any timing ablation.

The complete second-stage scratch patch (relative to archive HEAD, including the prior counters) is saved in the scratch root as `attribution-combined.patch`.


## Follow-up: guarded timing ablations (2026-11-25)

**AI-authored status: skipped.** After the separate port-verification work ended, the user-approved quiet criterion was monitored for the full 30-minute limit, approximately 10:00:31–10:30:31 local time. **No timing ablation was run**, because no quiet 60-second window was observed, let alone two consecutive ones. Consequently there are no medians, paired ratios, confidence intervals, or per-run load/top-five observations to report, and these data do not split the expiry cost.

The monitor sampled `ps -A -o pid=,%cpu=,comm=` approximately once per second in successive 60-second windows; the final partial window had 40 samples because the overall 30-minute limit expired. A window failed if any nonexempt process exceeded 15% in any sample. The stated exclusions were Anton/Blueant/c0ntext processes, Anton WebKit content/GPU processes, and WindowServer. There were 30 windows, **zero quiet**. First and final recorded `vm.loadavg` values were `{ 5.26 6.11 5.95 }` and `{ 1.96 2.47 3.03 }`; load averages alone did not satisfy the process criterion. Brave renderer processes repeatedly exceeded the threshold; their observed peak was 244.7% CPU. Other nonexempt services also exceeded it. Sampling is observational and can miss events between samples; it did not certify quiet. Full timestamped sample-window offender lists and load values are in the temporary scratch file `ablate/quiet-windows.json`.

Before monitoring, three new uninstrumented archive-HEAD checkouts were built in the scratch root: default, **UNSAFE diagnostic** (remove the resume-induced epoch increment only), and budget 2000 (change `BENDER_QUANTUM_BUDGET` from 200 to 2000). Each built with `make -j4 NATIVE_EXECUTORS=1`, and the compare-tuples native AOT build for nbody, spectralnorm and mandelbrot. Generated `native.c` files were byte-identical across variants for each program. The disabled-timeslice treatment would have reused the exact default binary. These builds were not timed or output-checked in this follow-up; they are preparation only. Skipping the epoch bump violates the validation contract and is not a proposed fix. A larger budget and disabling timeslicing change fairness and are not deployment recommendations.

### Fifteen-minute quiet retry

At the parent's direction, the same process criterion was retried for 15 minutes, approximately 10:31:46–10:46:46 local time. Of 15 sampled windows, **zero were quiet**; the final partial window had 51 samples. The first and last recorded `vm.loadavg` values were `{ 4.09 3.15 3.22 }` and `{ 3.23 3.46 3.32 }`. Intermittent Brave renderer activity continued alongside macOS services; the maximum observed nonexempt sample was `corespotlightd` at 239.0% CPU. The final window included `corespotlightd` at 206.4%, `mediaanalysisd` at 200.3%, and a Brave renderer at 83.7%. The full per-window offender records are in scratch `ablate/quiet-retry-windows.json`.

**The ablations remain unrun.** The quiet criterion was never achieved, so the requested per-pair snapshot flag/retry procedure did not come into play. No paired timings, per-run top-five snapshots, or confidence intervals exist; none should be inferred from the prepared binaries.
