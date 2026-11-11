# Stop-pacing correction on master 9d86194f

This investigation, tests, correction, and evidence are AI-authored, following the user's request to establish a green baseline before reevaluating spawn streaming. No streaming code is included.

## Cause and scope

The original `suite-p2-stop-pace` construction sentinel did not prove that the 8000 actors had parked. A same-VM observer now checks exactly 8000 process task fibers (excluding itself), all `:suspended`. Before stop these actors only execute an empty-mailbox `proc/recv`; no messages are sent, and the parked state cannot change. Observation uses `ev/pump` only while the predicate is false, not a sleep-based readiness assumption. Makers have independent lexical scopes, avoiding accidental capture of live observer fibers. The original 4000-iteration burn and queue-at-step threshold **1024** remain; a capacity-8000 completion channel verifies every burn result is 7998000 without parking replies.

The failure was not solely a faulty sentinel. A nonshipping probe on pristine runtime stop logic observed initial queue **0**, all **8000** actors parked, no new fibers, then first wake 0→256. At successive ~10ms escape opportunities the runtime admitted another 256 while previously woken actors were still runnable. Under the exact ASan recipe, the burn takes many quantum resumes: 168001 scheduled tasks and 8000 completions in the stop window. Queue growth reached thousands, despite an initially empty runnable queue. Clean pristine ASan also fails the corrected fixture (arena0 max5632; arena1 retained in raw log). The preexisting 10ms escape bypassed the intended chunk pacing.

The temporary probe scanned all actors and printed one line per wake step; these are diagnostic, not performance samples. `nonshipping-probe.patch` version1 incorrectly labeled STATUS_USER9 (EVENT/suspended) as `interrupted`; version2 corrects it to USER8. Version1 raw logs are preserved and its `interrupted` field must not be interpreted as a quantum count. Queue, valid parked-reader, new, tasks, and done fields are unaffected. No probe code ships.

## Narrow correction and tradeoff

Normal admission remains a 256-entry chunk while fewer than 256 tasks are queued. If a busy queue has not admitted a step for 10ms, it attempts **one** snapshot entry, not another full chunk. The limit counts inspected entries, including dead actors, so fallback cannot secretly scan the whole snapshot. The initial chunk is unchanged even if unrelated work was already queued. `BENDER_INBOX_STOP_PACE=0` retains the unpaced 256-entry behavior.

This preserves eventual best-effort notification without implicit cancellation and leaves the two-second per-worker join/detach policy unchanged. It is **not a universal 1024 queue bound**: permanently runnable actors may accumulate slowly, and notification of N remaining actors on a permanently busy lane can take roughly N×10ms or longer because scheduling can delay opportunities. The 1024 assertion applies to the finite-work regression, not arbitrary nonterminating programs. At 8000 permanently busy actors the cost can be tens of seconds; this is an explicit engineering tradeoff to avoid full-chunk flooding while retaining eventual notifications.

In bounded ASan evidence the original minimal finite child completes in ~0.50s with the correction, near the ~0.49–0.51s diagnostic old controls; notification completion is later (~0.50s vs ~0.31s) because previous work drains first. These are single correctness observations, not a statistical performance claim. A deliberately non-draining 300-actor cohort takes ~440ms to notify vs old ~10ms, but both finish the owner join/detach cycle near two seconds. A 480-actor case observes notifications after `lanes-stop` returns (channel-state ordering, no readiness sleep), then releases the runnable cohort and exits cleanly. This covers the pending rooted snapshot across the two-second grace and PID-directory retirement. Local process objects remain their own authority during delivery (existing `bender_proc_send_pid` semantics), independent of retired directory slots.

Control messages are not newly admitted during pending stop: the existing protocol stops consuming ctl items at `:stop`. The correction does not alter that policy, general inbox drain/build behavior, GC, scheduler quantum, or actor cancellation. Existing fairness, deadline, restart, straggler, and stop suites are relevant gates.

## Evidence and sanitizer limitations

Raw attempts, commands, environments, source diffs, artifact hashes, exits, and logs are in `bench/results/stop-pace-9d86194f/`. `run-case.py` clears inherited BENDER/JANET variables, creates distinct private AOT/cache roots, and bounds each child process group. Baseline debug flags were `-O0 -g`; sanitizer flags are exactly `-O1 -g -fsanitize=address -fno-omit-frame-pointer -mllvm -asan-stack=0`, link `-rdynamic -fsanitize=address`, `BENDER_GC_VERIFY=1`, both `BENDER_GC_ARENA=0/1`, `ASAN_OPTIONS=detect_leaks=0:abort_on_error=0`. Known ASan fiber-stack `__asan_handle_no_return` warnings are retained. Stack instrumentation is disabled because of fiber switches; leak detection is off. Passing runs do not establish full memory reclamation or complete memory safety.

Ripwire C call/impact analysis was consulted before changes. `.ben` bodies are unindexed, macro-generated C functions can appear at file scope, and edit-check incorrectly reported the void→one-parameter helper signature unchanged. Both helper callers were updated and compiler-checked manually. Structural graph coverage is not behavioral test proof.

## Frozen verification results

Runtime/tests were frozen in granular commits `a0016529` (failing-first parked/checksum fixture), `758cdaba` (runtime correction), and `68029ae0` (busy notification/detach regressions). Their frozen tree is `e63fbd12d2abfac37d32fa57e9411760ddf28a02`; later documentation/evidence commits do not modify runtime/tests.

All final gates ran serially, without performance workloads:

- Normal default/native-disabled `make -B -j8`: exit 0; then **full `make test`: exit 0**, PGO enabled, private XDG/AOT roots (136 `Finished suite` markers plus other checks/examples).
- Full `tools/check-lanes.py`: **576/576 PASS**, modes default/0/2, no failures, exit 0. Unique absolute output and derived build root were checked absent before launch. Logs are `lane-full-68029ae0-20261111/`.
- Default/native-disabled exact-recipe ASan matrix: **68/68 PASS**, arena 0/1, GC verifier enabled, six proc/map suites plus stop pacing/new busy, proc/ev/code-cache, GC/heap/capture/marshal/lane/restart/fairness/shutdown coverage. No `ERROR: AddressSanitizer` in recorded output. This retains the original failure recipe, not a native-enabled substitute.
- Separate archived-`68029ae0` native-enabled ASan build: build plus four matching-ABI C fixture compilations passed; **18/18 tests PASS**. Four C GC fixtures (minor candidate, stale stamp, major pressure, current block budget) each ran in both arenas; five focused stop-pacing/busy/fairness/API-lifecycle/code-cache suites each ran in both arenas. Every C fixture used matching `BENDER_NATIVE_EXECUTORS` plus sanitizer/compiler/link flags. This is focused native coverage, not a full native-enabled matrix.
- Expected failing controls remain failures: pristine debug original fixture both arenas max7680; pristine ASan original max6144/5120; pristine ASan corrected fixture max5632/5632; corrected candidate with pacing disabled fails. No retries were used to relabel these green. Historical max4864 was not the exact observed value in these bounded attempts.

Source SHA256: `src/core/proc.c` = `056e082412892ae6433d063123c85a935bd837486f183d0cd51a3f2f485616fd`; finite fixture = `25663bca765f21c3a614f9f6206a2ba13cee8b33f96adeb846a6dd36979bb2f5`; busy fixture = `d63b5a4baa89c8742633891d9d3c97934c7681a962e8cd35d9b3a15797d6e4bf`; busy suite = `19d63d35d314d1df382c90527686cd2ae612290f9373aea0a20176c35c74752f`.

Normal runtime/archive SHA256: `21d3e695b99b1df2e3bff063b81698b3657dff81ef51a287910dee60adb6f98b` / `15c57b19052500c5a466a4707da4b2b89e20a05205045e9efadbf37288427979`. Default ASan runtime/archive: `6512d29610fc1f7d4214ae7c2ae885ff808da39e8a3f36fb92dbbbd2f88381e8` / `13bd8b64193b76fa9a235c6a04ebdf2afff8bf3ffba441c1686d2c1b940411f8`. Separate native ASan runtime/archive: `91c4f9b3318cf25d3ddf7359e29e53a062aec9f4ac5d2ed65d3d43a57c2cf1c7` / `b69eb189d4911b41097bcfa3817288dfecf750c10d15d87aa5f91ccaa6f05ae1`.

Passing tested scope is not a universal memory-safety or reclamation claim; sanitizer limitations above still apply. The permanently busy notification-latency tradeoff remains. Parent independent review is required before integration; no streaming port, push, merge, active-branch rebase, or unrelated compiler change was performed.
