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

### Contamination-guarded timing campaign (2026-11-25)

**AI-authored diagnostic measurement.** After the failed quiet checks, the user approved a different policy: measure immediately, use alternating paired arms, sample the top five processes at 1 Hz during each pair, flag a pair if any observed nonexempt process exceeds 15% CPU, and rerun that pair once. Both attempts are retained below. Anton/Blueant/c0ntext, Anton WebKit content/GPU, WindowServer, and the measured benchmark itself were exempt. Top-five sampling and 1 Hz cadence can miss short spikes or nonexempt processes obscured by higher-CPU exempt processes; flags do not certify clean runs. The guard detects contamination rather than removing it. Pairing does **not** guarantee ratios are trustworthy, especially when both attempts remain flagged. Absolute times are load-dependent, and ratios and bootstrap intervals are descriptive, not proof of causality.

Three independent uninstrumented scratch checkouts of archive HEAD supplied default, **UNSAFE no-resume-epoch-bump**, and compile-time budget 2000 builds; off uses the identical default binary with `BENDER_TIMESLICE=0`. Generated native C was byte-identical across variants for each program. The unsafe variant breaks the runtime validation contract; budget 2000 and off change fairness. They are measurement-only, not recommended runtime changes. Each `--native --no-auto-pgo` image ran with `BENDER_NATIVE_EXECUTORS=1 BENDER_NO_PROFILE=1`; perf arguments were nbody 5000000, spectralnorm 5500, mandelbrot 1600. Every one of 164 runs exited zero and matched its independent `expected/perf` oracle. Per-run `/usr/bin/time -p` is real/user/sys.

Five alternating-order pairs per treatment versus default were planned. Of 45 initial pairs, 37 were flagged and each was retried once; 30 of those retries were also flagged. All 82 pair attempts are recorded below. Campaign first/last `vm.loadavg`: `{ 2.39 2.11 2.26 }` → `{ 4.59 5.65 5.51 }`. Full 1 Hz top-five observations and timestamps: scratch `ablate/guarded/pairs.json`; raw timings and oracle hashes: `ablate/guarded/runs.json`. No sampling errors were recorded.

The table selects the retry when an initial pair was flagged, even if the retry is flagged; otherwise it selects the original. This predetermined rule retains five pairs per comparison but does not erase contamination. Ratio = treatment/default per pair; the estimate is the median of five ratios, not ratio of medians. Intervals are 95% percentile bootstrap of that median from 20,000 paired resamples (fixed seed 20261125); with only five pairs and 0.01 s timer resolution they are coarse, do not account for systematic load or build differences, and can overstate certainty.

| Program | Treatment | Default median s | Treatment median s | Median paired ratio | Bootstrap 95% CI | Initial flagged / 5 | Selected flagged / 5 |
|---|---|---:|---:|---:|---:|---:|---:|
| nbody | unsafe | 10.75 | 9.89 | 0.916 | [0.909, 0.931] | 5 | 5 |
| nbody | budget2000 | 10.76 | 8.91 | 0.830 | [0.811, 0.836] | 4 | 1 |
| nbody | off | 10.79 | 8.53 | 0.790 | [0.783, 0.802] | 5 | 5 |
| spectralnorm | unsafe | 23.61 | 23.15 | 0.981 | [0.977, 0.987] | 5 | 5 |
| spectralnorm | budget2000 | 24.62 | 21.32 | 0.855 | [0.729, 1.008] | 5 | 5 |
| spectralnorm | off | 24.21 | 20.10 | 0.826 | [0.821, 0.842] | 5 | 5 |
| mandelbrot | unsafe | 0.91 | 0.91 | 1.011 | [0.978, 1.121] | 4 | 2 |
| mandelbrot | budget2000 | 0.90 | 0.86 | 0.956 | [0.933, 0.978] | 3 | 2 |
| mandelbrot | off | 0.90 | 0.82 | 0.910 | [0.899, 0.922] | 1 | 0 |

These contrasts do not cleanly decompose round-trip cost: the no-epoch build also changes code generation and cache-validation behavior, the larger budget changes scheduling, and timeslice-off removes per-poll budget work as well as expiry turns. Spectralnorm budget 2000 includes especially variable flagged results; mandelbrot timings are short enough for rounding and noise to matter.

#### All original and retry observations

Times are default and treatment in `real/user/sys` seconds, regardless of execution order. Load entries are before → after each pair (`vm.loadavg`, 1/5/15 min). `F` means the observed top-five sampler flagged the pair. The `order` field states which arm ran first.

| Program | Treatment | Pair | Attempt | Order | Flag | Default real/user/sys | Treatment real/user/sys | Load before → after |
|---|---|---:|---:|---|---|---|---|---|
| nbody | unsafe | 1 | 1 | default → unsafe | F | 11.19/10.39/0.12 | 10.26/9.58/0.12 | `{ 2.39 2.11 2.26 }` → `{ 2.48 2.15 2.27 }` |
| nbody | unsafe | 1 | 2 | default → unsafe | F | 10.66/10.38/0.15 | 9.92/9.67/0.10 | `{ 2.48 2.15 2.27 }` → `{ 2.64 2.20 2.28 }` |
| nbody | unsafe | 2 | 1 | unsafe → default | F | 10.79/10.53/0.12 | 9.85/9.62/0.11 | `{ 2.64 2.20 2.28 }` → `{ 2.58 2.22 2.29 }` |
| nbody | unsafe | 2 | 2 | unsafe → default | F | 10.71/10.43/0.16 | 9.74/9.47/0.16 | `{ 2.58 2.22 2.29 }` → `{ 2.52 2.24 2.29 }` |
| nbody | unsafe | 3 | 1 | default → unsafe | F | 10.96/10.60/0.12 | 9.95/9.68/0.11 | `{ 2.52 2.24 2.29 }` → `{ 3.50 2.48 2.38 }` |
| nbody | unsafe | 3 | 2 | default → unsafe | F | 10.83/10.55/0.15 | 9.85/9.61/0.11 | `{ 3.50 2.48 2.38 }` → `{ 3.56 2.56 2.41 }` |
| nbody | unsafe | 4 | 1 | unsafe → default | F | 10.80/10.51/0.14 | 9.92/9.67/0.11 | `{ 3.56 2.56 2.41 }` → `{ 4.08 2.75 2.48 }` |
| nbody | unsafe | 4 | 2 | unsafe → default | F | 10.80/10.54/0.12 | 9.89/9.64/0.12 | `{ 4.08 2.75 2.48 }` → `{ 3.90 2.80 2.50 }` |
| nbody | unsafe | 5 | 1 | default → unsafe | F | 10.72/10.43/0.16 | 9.94/9.67/0.12 | `{ 3.90 2.80 2.50 }` → `{ 3.64 2.81 2.51 }` |
| nbody | unsafe | 5 | 2 | default → unsafe | F | 10.75/10.47/0.13 | 9.92/9.67/0.11 | `{ 3.64 2.81 2.51 }` → `{ 3.54 2.84 2.53 }` |
| nbody | budget2000 | 1 | 1 | default → budget2000 | F | 10.88/10.61/0.12 | 9.40/8.75/0.09 | `{ 3.54 2.84 2.53 }` → `{ 3.38 2.85 2.54 }` |
| nbody | budget2000 | 1 | 2 | default → budget2000 | — | 10.76/10.51/0.11 | 8.93/8.77/0.08 | `{ 3.38 2.85 2.54 }` → `{ 3.47 2.91 2.57 }` |
| nbody | budget2000 | 2 | 1 | budget2000 → default | F | 10.82/10.53/0.12 | 8.94/8.77/0.09 | `{ 3.47 2.91 2.57 }` → `{ 3.72 2.99 2.60 }` |
| nbody | budget2000 | 2 | 2 | budget2000 → default | — | 10.98/10.60/0.14 | 8.91/8.73/0.10 | `{ 3.72 2.99 2.60 }` → `{ 4.09 3.14 2.67 }` |
| nbody | budget2000 | 3 | 1 | default → budget2000 | — | 10.76/10.48/0.13 | 8.98/8.79/0.11 | `{ 4.09 3.14 2.67 }` → `{ 4.25 3.24 2.71 }` |
| nbody | budget2000 | 4 | 1 | budget2000 → default | F | 10.89/10.59/0.17 | 8.90/8.72/0.11 | `{ 4.25 3.24 2.71 }` → `{ 3.84 3.21 2.71 }` |
| nbody | budget2000 | 4 | 2 | budget2000 → default | — | 10.65/10.37/0.16 | 8.90/8.72/0.11 | `{ 3.84 3.21 2.71 }` → `{ 3.73 3.23 2.73 }` |
| nbody | budget2000 | 5 | 1 | default → budget2000 | F | 10.63/10.38/0.13 | 8.94/8.74/0.13 | `{ 3.73 3.23 2.73 }` → `{ 5.05 3.55 2.86 }` |
| nbody | budget2000 | 5 | 2 | default → budget2000 | F | 10.75/10.50/0.10 | 8.72/8.63/0.02 | `{ 5.05 3.55 2.86 }` → `{ 6.42 3.95 3.02 }` |
| nbody | off | 1 | 1 | default → off | F | 10.62/10.36/0.14 | 8.54/8.43/0.09 | `{ 6.42 3.95 3.02 }` → `{ 5.41 3.88 3.01 }` |
| nbody | off | 1 | 2 | default → off | F | 10.89/10.60/0.12 | 8.53/8.43/0.08 | `{ 5.41 3.88 3.01 }` → `{ 5.60 4.01 3.08 }` |
| nbody | off | 2 | 1 | off → default | F | 10.76/10.48/0.15 | 8.55/8.47/0.06 | `{ 5.60 4.01 3.08 }` → `{ 5.38 4.07 3.12 }` |
| nbody | off | 2 | 2 | off → default | F | 10.81/10.53/0.12 | 8.54/8.44/0.08 | `{ 5.38 4.07 3.12 }` → `{ 5.21 4.12 3.16 }` |
| nbody | off | 3 | 1 | default → off | F | 10.77/10.50/0.13 | 8.53/8.45/0.07 | `{ 5.21 4.12 3.16 }` → `{ 5.10 4.14 3.18 }` |
| nbody | off | 3 | 2 | default → off | F | 10.69/10.42/0.16 | 8.57/8.49/0.06 | `{ 5.10 4.14 3.18 }` → `{ 4.43 4.05 3.17 }` |
| nbody | off | 4 | 1 | off → default | F | 10.68/10.37/0.20 | 8.43/8.34/0.08 | `{ 4.43 4.05 3.17 }` → `{ 3.73 3.92 3.14 }` |
| nbody | off | 4 | 2 | off → default | F | 10.73/10.45/0.15 | 8.46/8.31/0.13 | `{ 3.73 3.92 3.14 }` → `{ 3.33 3.81 3.12 }` |
| nbody | off | 5 | 1 | default → off | F | 10.63/10.34/0.16 | 8.52/8.40/0.10 | `{ 3.33 3.81 3.12 }` → `{ 3.41 3.79 3.13 }` |
| nbody | off | 5 | 2 | default → off | F | 10.79/10.49/0.15 | 8.52/8.41/0.09 | `{ 3.41 3.79 3.13 }` → `{ 3.77 3.85 3.17 }` |
| spectralnorm | unsafe | 1 | 1 | default → unsafe | F | 23.56/22.90/0.24 | 23.69/22.48/0.37 | `{ 3.77 3.85 3.17 }` → `{ 3.06 3.66 3.13 }` |
| spectralnorm | unsafe | 1 | 2 | default → unsafe | F | 23.61/23.00/0.34 | 23.15/22.54/0.35 | `{ 3.06 3.66 3.13 }` → `{ 3.42 3.65 3.16 }` |
| spectralnorm | unsafe | 2 | 1 | unsafe → default | F | 23.94/23.17/0.32 | 23.19/22.68/0.23 | `{ 3.42 3.65 3.16 }` → `{ 3.41 3.62 3.17 }` |
| spectralnorm | unsafe | 2 | 2 | unsafe → default | F | 23.73/23.12/0.32 | 23.29/22.71/0.22 | `{ 3.41 3.62 3.17 }` → `{ 3.51 3.63 3.20 }` |
| spectralnorm | unsafe | 3 | 1 | default → unsafe | F | 25.67/24.11/0.30 | 25.47/23.93/0.22 | `{ 3.51 3.63 3.20 }` → `{ 6.88 4.48 3.53 }` |
| spectralnorm | unsafe | 3 | 2 | default → unsafe | F | 23.59/22.92/0.39 | 23.04/22.29/0.48 | `{ 6.88 4.48 3.53 }` → `{ 4.51 4.19 3.47 }` |
| spectralnorm | unsafe | 4 | 1 | unsafe → default | F | 23.53/22.78/0.49 | 22.99/22.22/0.52 | `{ 4.51 4.19 3.47 }` → `{ 3.42 3.94 3.42 }` |
| spectralnorm | unsafe | 4 | 2 | unsafe → default | F | 23.36/22.71/0.39 | 22.97/22.24/0.49 | `{ 3.42 3.94 3.42 }` → `{ 2.89 3.74 3.37 }` |
| spectralnorm | unsafe | 5 | 1 | default → unsafe | F | 23.58/22.92/0.38 | 23.42/22.76/0.30 | `{ 2.89 3.74 3.37 }` → `{ 3.16 3.69 3.37 }` |
| spectralnorm | unsafe | 5 | 2 | default → unsafe | F | 24.08/23.36/0.35 | 23.77/23.03/0.33 | `{ 3.16 3.69 3.37 }` → `{ 4.30 3.92 3.47 }` |
| spectralnorm | budget2000 | 1 | 1 | default → budget2000 | F | 25.24/24.18/0.33 | 22.11/20.78/0.26 | `{ 4.30 3.92 3.47 }` → `{ 7.31 4.70 3.78 }` |
| spectralnorm | budget2000 | 1 | 2 | default → budget2000 | F | 29.23/24.28/0.42 | 21.32/20.59/0.43 | `{ 7.31 4.70 3.78 }` → `{ 9.83 5.93 4.29 }` |
| spectralnorm | budget2000 | 2 | 1 | budget2000 → default | F | 24.35/23.53/0.43 | 21.07/20.43/0.36 | `{ 9.52 5.93 4.30 }` → `{ 6.67 5.69 4.30 }` |
| spectralnorm | budget2000 | 2 | 2 | budget2000 → default | F | 24.62/23.72/0.41 | 21.04/20.41/0.35 | `{ 6.67 5.69 4.30 }` → `{ 5.67 5.56 4.32 }` |
| spectralnorm | budget2000 | 3 | 1 | default → budget2000 | F | 25.48/24.15/0.42 | 20.89/20.30/0.21 | `{ 5.67 5.56 4.32 }` → `{ 9.40 6.36 4.67 }` |
| spectralnorm | budget2000 | 3 | 2 | default → budget2000 | F | 24.62/23.63/0.34 | 24.82/21.16/0.42 | `{ 9.40 6.36 4.67 }` → `{ 13.82 7.72 5.25 }` |
| spectralnorm | budget2000 | 4 | 1 | budget2000 → default | F | 28.77/24.77/0.58 | 25.90/21.81/0.61 | `{ 13.82 7.72 5.25 }` → `{ 14.21 8.95 5.86 }` |
| spectralnorm | budget2000 | 4 | 2 | budget2000 → default | F | 24.12/23.40/0.22 | 21.81/20.67/0.19 | `{ 14.21 8.95 5.86 }` → `{ 9.98 8.60 5.90 }` |
| spectralnorm | budget2000 | 5 | 1 | default → budget2000 | F | 23.91/23.28/0.20 | 21.23/20.48/0.29 | `{ 9.98 8.60 5.90 }` → `{ 7.98 8.26 5.91 }` |
| spectralnorm | budget2000 | 5 | 2 | default → budget2000 | F | 23.98/23.26/0.29 | 20.28/19.83/0.25 | `{ 7.98 8.26 5.91 }` → `{ 5.51 7.60 5.79 }` |
| spectralnorm | off | 1 | 1 | default → off | F | 23.38/22.79/0.33 | 19.66/19.40/0.21 | `{ 5.51 7.60 5.79 }` → `{ 4.30 6.99 5.65 }` |
| spectralnorm | off | 1 | 2 | default → off | F | 23.94/23.14/0.33 | 19.78/19.41/0.31 | `{ 4.30 6.99 5.65 }` → `{ 3.73 6.47 5.53 }` |
| spectralnorm | off | 2 | 1 | off → default | F | 23.99/23.27/0.31 | 20.05/19.57/0.31 | `{ 3.73 6.47 5.53 }` → `{ 4.50 6.37 5.54 }` |
| spectralnorm | off | 2 | 2 | off → default | F | 23.99/23.25/0.31 | 19.99/19.66/0.23 | `{ 4.50 6.37 5.54 }` → `{ 5.12 6.28 5.55 }` |
| spectralnorm | off | 3 | 1 | default → off | F | 23.93/23.28/0.24 | 20.04/19.73/0.20 | `{ 5.12 6.28 5.55 }` → `{ 5.39 6.20 5.56 }` |
| spectralnorm | off | 3 | 2 | default → off | F | 24.58/23.63/0.30 | 20.19/19.93/0.15 | `{ 5.39 6.20 5.56 }` → `{ 5.13 6.04 5.54 }` |
| spectralnorm | off | 4 | 1 | off → default | F | 24.10/23.44/0.30 | 20.36/19.88/0.20 | `{ 5.13 6.04 5.54 }` → `{ 5.42 6.00 5.55 }` |
| spectralnorm | off | 4 | 2 | off → default | F | 24.21/23.58/0.25 | 20.39/20.11/0.10 | `{ 5.42 6.00 5.55 }` → `{ 6.05 6.15 5.63 }` |
| spectralnorm | off | 5 | 1 | default → off | F | 24.28/23.55/0.26 | 20.21/19.88/0.13 | `{ 6.05 6.15 5.63 }` → `{ 6.47 6.18 5.66 }` |
| spectralnorm | off | 5 | 2 | default → off | F | 24.43/23.66/0.25 | 20.10/19.75/0.21 | `{ 6.47 6.18 5.66 }` → `{ 5.27 5.92 5.59 }` |
| mandelbrot | unsafe | 1 | 1 | default → unsafe | F | 1.48/0.90/0.01 | 1.34/0.88/0.01 | `{ 5.27 5.92 5.59 }` → `{ 5.33 5.93 5.59 }` |
| mandelbrot | unsafe | 1 | 2 | default → unsafe | F | 0.93/0.89/0.01 | 0.96/0.90/0.01 | `{ 5.33 5.93 5.59 }` → `{ 5.33 5.93 5.59 }` |
| mandelbrot | unsafe | 2 | 1 | unsafe → default | — | 0.91/0.88/0.01 | 0.89/0.87/0.01 | `{ 5.33 5.93 5.59 }` → `{ 5.33 5.93 5.59 }` |
| mandelbrot | unsafe | 3 | 1 | default → unsafe | F | 0.94/0.90/0.01 | 0.91/0.88/0.00 | `{ 5.33 5.93 5.59 }` → `{ 5.22 5.89 5.58 }` |
| mandelbrot | unsafe | 3 | 2 | default → unsafe | F | 0.91/0.88/0.00 | 1.02/0.93/0.01 | `{ 5.22 5.89 5.58 }` → `{ 5.22 5.89 5.58 }` |
| mandelbrot | unsafe | 4 | 1 | unsafe → default | F | 0.91/0.88/0.00 | 0.90/0.87/0.00 | `{ 5.22 5.89 5.58 }` → `{ 5.13 5.86 5.58 }` |
| mandelbrot | unsafe | 4 | 2 | unsafe → default | — | 0.90/0.88/0.00 | 0.89/0.86/0.00 | `{ 5.13 5.86 5.58 }` → `{ 5.13 5.86 5.58 }` |
| mandelbrot | unsafe | 5 | 1 | default → unsafe | F | 0.90/0.88/0.00 | 0.90/0.87/0.01 | `{ 5.13 5.86 5.58 }` → `{ 5.13 5.86 5.58 }` |
| mandelbrot | unsafe | 5 | 2 | default → unsafe | — | 0.90/0.87/0.01 | 0.91/0.88/0.01 | `{ 5.13 5.86 5.58 }` → `{ 4.96 5.81 5.56 }` |
| mandelbrot | budget2000 | 1 | 1 | default → budget2000 | F | 0.89/0.87/0.00 | 1.40/0.81/0.01 | `{ 4.96 5.81 5.56 }` → `{ 4.96 5.81 5.56 }` |
| mandelbrot | budget2000 | 1 | 2 | default → budget2000 | F | 0.89/0.86/0.01 | 0.83/0.81/0.01 | `{ 4.96 5.81 5.56 }` → `{ 4.72 5.75 5.54 }` |
| mandelbrot | budget2000 | 2 | 1 | budget2000 → default | F | 0.89/0.86/0.01 | 0.83/0.80/0.01 | `{ 4.72 5.75 5.54 }` → `{ 4.72 5.75 5.54 }` |
| mandelbrot | budget2000 | 2 | 2 | budget2000 → default | — | 0.90/0.87/0.01 | 0.86/0.83/0.01 | `{ 4.72 5.75 5.54 }` → `{ 4.72 5.75 5.54 }` |
| mandelbrot | budget2000 | 3 | 1 | default → budget2000 | — | 0.90/0.87/0.01 | 0.88/0.83/0.01 | `{ 4.72 5.75 5.54 }` → `{ 4.66 5.72 5.53 }` |
| mandelbrot | budget2000 | 4 | 1 | budget2000 → default | F | 0.97/0.92/0.01 | 0.86/0.84/0.01 | `{ 4.66 5.72 5.53 }` → `{ 4.66 5.72 5.53 }` |
| mandelbrot | budget2000 | 4 | 2 | budget2000 → default | F | 0.93/0.89/0.01 | 0.89/0.85/0.01 | `{ 4.66 5.72 5.53 }` → `{ 4.53 5.68 5.51 }` |
| mandelbrot | budget2000 | 5 | 1 | default → budget2000 | — | 0.90/0.88/0.00 | 0.84/0.82/0.00 | `{ 4.53 5.68 5.51 }` → `{ 4.53 5.68 5.51 }` |
| mandelbrot | off | 1 | 1 | default → off | — | 0.91/0.88/0.01 | 0.82/0.80/0.00 | `{ 4.53 5.68 5.51 }` → `{ 4.53 5.68 5.51 }` |
| mandelbrot | off | 2 | 1 | off → default | F | 0.90/0.87/0.00 | 0.81/0.80/0.00 | `{ 4.53 5.68 5.51 }` → `{ 4.65 5.68 5.52 }` |
| mandelbrot | off | 2 | 2 | off → default | — | 0.90/0.87/0.01 | 0.83/0.80/0.00 | `{ 4.65 5.68 5.52 }` → `{ 4.65 5.68 5.52 }` |
| mandelbrot | off | 3 | 1 | default → off | — | 0.91/0.89/0.01 | 0.83/0.81/0.01 | `{ 4.65 5.68 5.52 }` → `{ 4.59 5.65 5.51 }` |
| mandelbrot | off | 4 | 1 | off → default | — | 0.89/0.87/0.00 | 0.81/0.80/0.00 | `{ 4.59 5.65 5.51 }` → `{ 4.59 5.65 5.51 }` |
| mandelbrot | off | 5 | 1 | default → off | — | 0.89/0.87/0.00 | 0.80/0.79/0.00 | `{ 4.59 5.65 5.51 }` → `{ 4.59 5.65 5.51 }` |

#### Process-sample evidence

The table records every unique nonexempt offender detected among the sampled top-five processes during each flagged pair, with its maximum observed CPU percentage. The complete per-second top-five lists, including exempt processes and timestamps, are retained in `ablate/guarded/pairs.json`.

| Program | Treatment | Pair | Attempt | Observed nonexempt top-five offenders (peak %CPU) |
|---|---|---:|---:|---|
| nbody | unsafe | 1 | 1 | `AppleSpell` 68.1 |
| nbody | unsafe | 1 | 2 | `AppleSpell` 18.3, `contactsd` 16.5 |
| nbody | unsafe | 2 | 1 | `AppleSpell` 43.3, `fileproviderd` 39.1 |
| nbody | unsafe | 2 | 2 | `Finder` 29.8, `talagentd` 22.5, `fileproviderd` 16.3 |
| nbody | unsafe | 3 | 1 | `ripwire` 100.0, `Finder` 21.2 |
| nbody | unsafe | 3 | 2 | `fileproviderd` 20.5, `launchd` 20.4 |
| nbody | unsafe | 4 | 1 | `searchpartyd` 43.2, `NotificationCenter` 19.4 |
| nbody | unsafe | 4 | 2 | `mapssyncd` 17.0 |
| nbody | unsafe | 5 | 1 | `mediaanalysisd` 65.0 |
| nbody | unsafe | 5 | 2 | `PerfPowerServices` 85.5, `runningboardd` 24.7, `NotificationCenter` 17.5 |
| nbody | budget2000 | 1 | 1 | `mdworker_shared` 19.1 |
| nbody | budget2000 | 2 | 1 | `ld` 122.5, `swift-frontend` 30.6, `launchd` 28.1, `NotificationCenter` 17.9 |
| nbody | budget2000 | 4 | 1 | `contactsd` 62.4, `sharingd` 30.4 |
| nbody | budget2000 | 5 | 1 | `AssetMetricsExtension` 94.1, `launchd` 19.7, `extensionkitservice` 15.1 |
| nbody | budget2000 | 5 | 2 | `corespotlightd` 235.6, `fileproviderd` 41.0, `airportd` 37.8, `mediaanalysisd` 20.5, `dasd` 17.7, `mapssyncd` 16.1 |
| nbody | off | 1 | 1 | `corespotlightd` 150.7, `ripwire` 100.0, `mediaanalysisd` 73.3, `airportd` 28.8, `fileproviderd` 26.1, `pkd` 21.9, `NotificationCenter` 16.3 |
| nbody | off | 1 | 2 | `ripwire` 93.2, `photolibraryd` 28.8, `launchd` 22.1, `mediaanalysisd` 21.1 |
| nbody | off | 2 | 1 | `corespotlightd` 177.5, `mediaanalysisd` 66.2, `launchd` 32.1 |
| nbody | off | 2 | 2 | `dasd` 22.0 |
| nbody | off | 3 | 1 | `mediaanalysisd` 75.0, `com.apple.photos.ImageConversionService` 34.8, `MTLCompilerService` 32.9, `photolibraryd` 27.6 |
| nbody | off | 3 | 2 | `mediaanalysisd` 66.7, `mds_stores` 46.6, `mapssyncd` 20.2 |
| nbody | off | 4 | 1 | `mediaanalysisd` 86.1, `NotificationCenter` 33.7 |
| nbody | off | 4 | 2 | `NotificationCenter` 34.2, `launchd` 22.6 |
| nbody | off | 5 | 1 | `launchd` 19.7, `talagentd` 17.7 |
| nbody | off | 5 | 2 | `mediaanalysisd` 83.6, `mapssyncd` 21.7 |
| spectralnorm | unsafe | 1 | 1 | `mediaanalysisd` 99.2, `NotificationCenter` 15.1 |
| spectralnorm | unsafe | 1 | 2 | `node` 68.6, `com.apple.Safari.SafeBrowsing.Service` 62.4, `mapssyncd` 19.8, `contactsd` 19.5, `NotificationCenter` 15.2 |
| spectralnorm | unsafe | 2 | 1 | `corespotlightd` 233.2, `node` 176.7, `swift-frontend` 63.7, `mds_stores` 26.8, `esbuild` 22.6, `contactsd` 16.0 |
| spectralnorm | unsafe | 2 | 2 | `node` 332.4, `esbuild` 209.9, `mds_stores` 136.5, `mediaanalysisd` 104.7, `mdworker_shared` 39.4, `mds` 36.6, `swift-frontend` 22.2, `(mdworker_shared)` 21.5, `mapssyncd` 18.6 |
| spectralnorm | unsafe | 3 | 1 | `ripwire` 979.9, `git` 100.0, `tar` 99.1, `fseventsd` 78.6, `launchd` 22.5 |
| spectralnorm | unsafe | 3 | 2 | `git` 99.3, `mapssyncd` 18.1 |
| spectralnorm | unsafe | 4 | 1 | `launchd` 41.4, `NotificationCenter` 20.7, `mapssyncd` 17.3 |
| spectralnorm | unsafe | 4 | 2 | `contactsd` 29.3, `launchd` 25.9, `sharingd` 19.6, `mapssyncd` 16.2 |
| spectralnorm | unsafe | 5 | 1 | `corespotlightd` 177.9, `searchpartyd` 44.2, `fileproviderd` 28.9, `Finder` 22.9, `launchd` 20.4 |
| spectralnorm | unsafe | 5 | 2 | `node` 215.3, `duetexpertd` 97.0, `swift-frontend` 79.4, `Antigravity` 52.7, `Antigravity Helper (Renderer)` 48.4, `NotificationCenter` 41.3, `language_server` 32.6, `intelligencecontextd` 30.5, `mdworker_shared` 21.9, `mapssyncd` 21.6, `launchd` 21.1, `WindowManager` 20.9 |
| spectralnorm | budget2000 | 1 | 1 | `bun` 149.4, `Antigravity Helper (Renderer)` 109.3, `rsync` 95.1, `fseventsd` 88.0, `Antigravity` 75.0, `swift-frontend` 74.2, `node` 70.9, `language_server` 35.9, `corespotlightd` 33.4 |
| spectralnorm | budget2000 | 1 | 2 | `XprotectService` 769.8, `esbuild` 141.4, `node` 112.6, `fseventsd` 101.1, `iconservicesagent` 96.6, `rsync` 83.7, `Antigravity Helper (Renderer)` 71.2, `mds_stores` 70.4, `MTLAssetUpgraderD` 66.8, `bun` 62.6, `mds` 53.2, `ospredictiond` 45.5, `mdbulkimport` 44.4, `language_server` 41.6, `ControlCenter` 36.8, `maild` 35.7, `mediaanalysisd` 35.2, `Antigravity Helper` 27.0 |
| spectralnorm | budget2000 | 2 | 1 | `Antigravity Helper (Renderer)` 63.6, `mds_stores` 46.1, `language_server` 37.0, `Antigravity Helper` 26.7, `NotificationCenter` 17.7, `mdworker_shared` 16.5 |
| spectralnorm | budget2000 | 2 | 2 | `codesign` 543.0, `bun` 57.9, `Antigravity Helper (Renderer)` 46.5, `language_server` 42.6, `contactsd` 40.1, `log` 26.1, `Antigravity Helper` 23.3, `NotificationCenter` 21.7, `sharingd` 19.5 |
| spectralnorm | budget2000 | 3 | 1 | `codesign` 598.8, `MTLAssetUpgraderD` 97.3, `mds` 65.6, `Antigravity Helper (Renderer)` 58.3, `language_server` 50.3, `iconservicesagent` 36.6, `Spotlight` 32.4, `log` 24.9, `Antigravity Helper` 22.8, `launchd` 18.3 |
| spectralnorm | budget2000 | 3 | 2 | `codesign` 610.8, `Brave Browser` 259.7, `mediaanalysisd` 148.2, `Brave Browser Helper (Aperitif Renderer)` 112.2, `ripwire` 100.0, `grep` 100.0, `syspolicyd` 79.4, `Brave Browser Helper (Aperitif)` 74.1, `AuthenticationServicesAgent` 63.6, `language_server` 51.6, `spotlightknowledged` 50.1, `launchd` 25.0, `Antigravity Helper (Renderer)` 24.2, `Antigravity Helper` 19.2 |
| spectralnorm | budget2000 | 4 | 1 | `Brave Browser Helper (Aperitif Renderer)` 172.0, `Brave Browser` 108.9, `grep` 99.2, `swift-frontend` 81.9, `Antigravity Helper (Renderer)` 74.4, `mediaanalysisd` 68.4, `WeatherWidget` 67.0, `language_server` 60.2, `mds_stores` 57.0, `ControlCenter` 36.4 |
| spectralnorm | budget2000 | 4 | 2 | `Brave Browser Helper (Aperitif Renderer)` 144.5, `swift-frontend` 97.2, `mediaanalysisd` 76.7, `storagekitd` 73.3, `iconservicesagent` 69.2, `CacheDeleteExtension` 66.0, `language_server` 61.8, `mobileassetd` 45.0, `opendirectoryd` 40.7, `CommCenter` 40.4, `mds` 36.6, `siriknowledged` 33.2, `launchd` 32.5, `AMPLibraryAgent` 29.3, `deleted` 28.9, `Antigravity Helper (Renderer)` 23.8, `Antigravity Helper` 21.4, `triald_system` 20.1, `mds_stores` 17.6 |
| spectralnorm | budget2000 | 5 | 1 | `Brave Browser Helper (Aperitif Renderer)` 198.5, `swift-frontend` 99.2, `ld` 90.6, `iconservicesagent` 78.1, `Brave Browser` 52.7, `ControlCenter` 37.6, `swift-driver` 36.4, `language_server` 31.7, `clang` 27.8, `Antigravity Helper` 18.3 |
| spectralnorm | budget2000 | 5 | 2 | `Brave Browser Helper (Aperitif Renderer)` 148.7, `Antigravity Helper (Renderer)` 67.6, `language_server` 57.2, `swift-frontend` 52.9, `mapssyncd` 24.0, `ControlCenter` 21.6, `Antigravity Helper` 19.2, `XprotectService` 16.5 |
| spectralnorm | off | 1 | 1 | `Brave Browser Helper (Aperitif Renderer)` 124.4, `accountsd` 43.9, `contactsd` 40.3, `communicationtrustd` 36.8, `sharingd` 25.6, `mapssyncd` 23.3, `dataaccessd` 20.7, `NotificationCenter` 19.3 |
| spectralnorm | off | 1 | 2 | `Brave Browser Helper (Aperitif Renderer)` 210.4, `dataaccessd` 43.6, `mdbulkimport` 37.5, `IMDPersistenceAgent` 36.9, `ControlCenter` 26.4, `mapssyncd` 24.1, `UniversalControl` 23.7, `ospredictiond` 19.5, `NotificationCenter` 18.9, `launchd` 15.4, `AppleSpell` 15.1 |
| spectralnorm | off | 2 | 1 | `duetexpertd` 96.6, `Brave Browser Helper (Aperitif Renderer)` 91.3, `replicatord` 80.6, `mediaanalysisd` 39.5, `ControlCenter` 39.3, `Antigravity Helper (Renderer)` 38.7, `biomesyncd` 33.4, `airportd` 26.7, `naturallanguaged` 22.5, `BackgroundShortcutRunner` 15.2 |
| spectralnorm | off | 2 | 2 | `Brave Browser Helper (Aperitif Renderer)` 79.0, `mobileassetd` 50.4, `git` 37.0, `IMTransferAgent` 36.7, `modelcatalogd` 34.5, `NotificationCenter` 34.1, `ControlCenter` 32.9, `screencaptureui` 22.9, `BatteriesAvocadoWidgetExtension` 16.0, `nfcd` 16.0 |
| spectralnorm | off | 3 | 1 | `mobileassetd` 95.7, `Brave Browser Helper (Aperitif Renderer)` 95.5, `syspolicyd` 84.8, `ModelCatalogAgent` 71.2, `CoreLocationAgent` 47.2, `ospredictiond` 28.8, `launchd` 23.2, `mapssyncd` 22.9, `mds_stores` 21.9, `NotificationCenter` 19.1, `amsaccountsd` 16.8, `cloudd` 16.7 |
| spectralnorm | off | 3 | 2 | `ripwire` 133.6, `Brave Browser Helper (Aperitif Renderer)` 61.2, `syspolicyd` 27.0, `launchd` 24.3 |
| spectralnorm | off | 4 | 1 | `grep` 86.7, `tail` 82.6, `Brave Browser Helper (Aperitif Renderer)` 73.8, `find` 65.9, `WeatherWidget` 52.1, `codex` 26.6 |
| spectralnorm | off | 4 | 2 | `tail` 92.7, `grep` 84.5, `Brave Browser Helper (Aperitif Renderer)` 71.0, `node` 70.8, `contactsd` 26.0 |
| spectralnorm | off | 5 | 1 | `node` 147.3, `Brave Browser Helper (Aperitif Renderer)` 78.2, `replicatord` 69.3, `duetexpertd` 64.8, `MTLAssetUpgraderD` 57.9, `CarbonComponentScannerXPC` 55.1, `mobileassetd` 50.1, `ContextStoreAgent` 43.7, `LinkedNotesUIService` 43.4, `TrialArchivingService` 42.4, `swcd` 38.1, `GamePolicyAgent` 33.6, `(swift-frontend)` 32.6, `com.apple.geod` 27.7, `swift-frontend` 21.3, `appleaccountd` 19.2, `launchd` 18.1 |
| spectralnorm | off | 5 | 2 | `Brave Browser Helper (Aperitif Renderer)` 115.8, `duetexpertd` 98.4, `replayd` 89.5, `iconservicesagent` 78.3, `mobileassetd` 77.3, `assetsubscriptiond` 75.4, `MTLAssetUpgraderD` 70.8, `node` 45.4, `searchpartyd` 37.1, `mdbulkimport` 36.1, `mds` 35.8, `replicatord` 35.4, `syncdefaultsd` 34.8, `BackgroundShortcutRunner` 34.0, `CoreLocationAgent` 32.2, `ControlCenter` 30.1, `swift-frontend` 24.0, `nfcd` 22.6, `corespotlightd` 21.4, `searchpartyuseragent` 20.1, `launchd` 19.2, `Finder` 17.6 |
| mandelbrot | unsafe | 1 | 1 | `Brave Browser Helper (Aperitif Renderer)` 104.3, `node` 95.4, `XprotectService` 30.8 |
| mandelbrot | unsafe | 1 | 2 | `Brave Browser Helper (Aperitif Renderer)` 80.2 |
| mandelbrot | unsafe | 3 | 1 | `Brave Browser Helper (Aperitif Renderer)` 71.0, `swift-frontend` 41.6, `XprotectService` 30.9 |
| mandelbrot | unsafe | 3 | 2 | `Brave Browser Helper (Aperitif Renderer)` 84.5, `AppleSpell` 40.5 |
| mandelbrot | unsafe | 4 | 1 | `Brave Browser Helper (Aperitif Renderer)` 113.7 |
| mandelbrot | unsafe | 5 | 1 | `PerfPowerServices` 44.2, `NotificationCenter` 21.4 |
| mandelbrot | budget2000 | 1 | 1 | `Brave Browser Helper (Aperitif Renderer)` 46.6 |
| mandelbrot | budget2000 | 1 | 2 | `ospredictiond` 18.3 |
| mandelbrot | budget2000 | 2 | 1 | `assessmentagent` 17.1 |
| mandelbrot | budget2000 | 4 | 1 | `ripwire` 88.9 |
| mandelbrot | budget2000 | 4 | 2 | `ripwire` 324.5, `(git)` 32.5 |
| mandelbrot | off | 2 | 1 | `AppleSpell` 37.4 |
