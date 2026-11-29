# AI-authored suspension increment 2b-ii-b1

Dormant internal engine only: no executor dispatch or v1 changes; one-line
VM init/deinit hooks enforce incarnation boundaries. No
recovery hooks, fork checks, call-enter or emitter migration.

Suspension is explicit before any callback, allocating/finalizer or VM seam.
READY alone may suspend. Single-use value cookies bind activation and serial;
resume requires the live running TLS top, VM identity, owning thread and stack
identity, consumes the cookie, and issues a fresh invocation identity. Exhaustion
or changed trusted observations deopt without restoring authority. Abandonment
invalidates cookies. Park/unpark and abandonment are internal lifecycle entry
points for subsequent recovery integration, not VM hooks in this increment.

As clarified by the orchestrator, trusted synthetic observations remain the
reacquisition seam. Real structural, region, debugger, GC and actual stack-frame
reacquisition are deferred to call-enter/wiring (2b-iii). VM identity is real:
a stable lazily issued VM serial, distinct from the refreshable poll generation.
The per-VM registry tracks running and parked records independently of TLS top.
Save/load refuse before copying when current or source records exist. Load also
checks destination records. Quiescent snapshot ticket consumption remains later
ownership work; no active snapshot can be created here.

## Hunk classification

- native_activation_v2.c/h: dormant suspension and lifecycle protocol only.
- state.h: private VM registry/identity fields and hook declaration only.
- state.c: one-line pre-copy refusal hooks only.
- test/c/test-native-activation-v2.c: AI-authored synthetic runtime coverage,
  replacing direct suspension writes with the real API; real snapshot calls.
- This document: AI-authored scope and verification record.

AI-authored review correction: the engine/header are in the amalgamation (the
Makefile and Meson source lists already contain the engine). With native executors
off, snapshot/init/deinit hooks are compile-time no-op stubs and the engine emits
no code. The focused driver links an object compiled from the real amalgamation;
only deterministic ID-exhaustion injection is enabled by BENDER_NATIVE_V2_TEST.

Init and deinit invalidate the lazy VM serial only after checking both TLS and
the complete registry. Deinit with any live or parked activation aborts before
teardown; it never clears live registry entries. A later VM gets a fresh global
nonwrapping serial. All three lane/thread entry paths in ev.c (5051, 5476, 6153)
call bender_init on fresh TLS and therefore get independent serials. Regression
coverage includes sequential reinit, three concurrent fresh TLS VMs, and fatal
live/parked deinit. Snapshot ticket consumption remains deferred.

## Focused verification

Native driver runs in arena modes 0 and 1, and under ASan with both the full
amalgamated runtime and driver instrumented (detect_leaks=0 for abort children). Expected-abort children
require SIGABRT and protocol diagnostic. Real save/load tests exit immediately if
the call unexpectedly returns, preventing later errors from masking refusal bugs.
Coverage includes fresh-ID round trip, replay/stale/out-of-order cookies,
abandonment, parked round trip, current/parked snapshots, quiescent snapshots,
and foreign-thread unpark rejection.

| Mutation family | Mutation | Detection |
|---|---|---|
| Cookie | Remove suspension serial equality | expected-abort child returns normally |
| Snapshot | Remove real state.c save guard | focused make fails |
| Owner | Disable VM/thread owner check | foreign-thread child returns normally |

Full gates and independent review belong to separate agents.
