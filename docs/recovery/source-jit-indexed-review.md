# Indexed source-JIT review gate

AI-authored independent review, requested by the user before merging
`perf/source-jit-indexed-reduction` at `5801c6b68783e59b3337522aa409d0dfd23cf66b`.
The reviewed base is `590193fc0566608bf85baf5f7e9dfcf99a0bbbbd`. This
branch is **not integrated**. The initial review held it pending targeted
tests and a divide-mode guard. A follow-up candidate adds those checks;
independent review and integrated qualification are still required.

1. **Asynchronous interruption and reentry: test gap, not a proven defect.** In
   `src/include/bender-jit-indexed.h` on the pilot branch, a bounded
   reservation is checked before `p->run`, but the emitted chunk can run
   up to 128 iterations without resampling an interrupt. An interrupt
   arriving after the check can be delivered at a later VM boundary with
   different frame values, pending arguments, and saved PC from a
   per-call VM poll. The reviewer's initial claim that this violated the
   contract was **withdrawn**: the AOT strip contract permits observing an
   asynchronous interrupt at the next native reservation boundary
   (`docs/internals/quantum-automatic.md`), and the pilot documents the
   same rule. There is no deterministic pilot witness yet. Add a targeted
   regression that interrupts at a native reservation and checks materialized
   values and saved PC at the actual exit boundary. The original quantum
   regression compared completed values, not that interleaving.
2. **Runtime divide mode.** The pilot checks the launcher's compile-time
   `BENDER_NATIVE_DIVIDE_AVAILABLE` at admission. A separately compiled
   AOT launcher and runtime may disagree when the runtime is built with
   `BENDER_NATIVE_DIVIDE_SHARED=1`. No existing public capability reliably
   identifies the linked VM's mode. Confirm it with a runtime-side
   admission check or another compatible capability and add a mixed-build
   refusal regression. The follow-up candidate checks the runtime's
   compilation mode in `bender_auto_jit_callee_ok`. A separately compiled
   launcher/runtime witness covers both native-executor modes and detects a
   guard-removed mutant. It is not an end-to-end mixed AOT image test.
   The review identified a possible guard mismatch, not a demonstrated
   floating-point result difference.

No pilot functional tests were run as part of the initial independent review;
the reviewer inspected committed source without changing the active checkout.
The AI-authored follow-up adds a test-only one-shot hook before reservation,
between the cold path's reservation checks, and after reservation before
the emitted chunk. A C witness checks interruption PC, pending arguments,
exact frame bits, quantum debits, resumption after a parked array mutation
and GC, and the final result against a VM-only run. The last injection
models a request pending during the chunk; it does not claim to interrupt
an arbitrary machine instruction. The test asserts both native-executor
compile modes, checks that a 10,000-poll inherited budget is actually
observed after resume, and checks that a plan published just before a
stage-2 interruption subsequently runs. The focused gate is:

```sh
make NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 test-direct-jit-indexed </dev/null
```

Independent follow-up review and complete integrated gates remain pending.
The earlier pilot qualification and
local measurements are preserved in the branch's
`docs/recovery/source-jit-indexed.md` and
`~/Bender-Recovery/2026-12-17/source-jit-indexed-5801c6b68/`.
