# Indexed source-JIT review gate

AI-authored independent review, requested by the user before merging
`perf/source-jit-indexed-reduction` at `5801c6b68783e59b3337522aa409d0dfd23cf66b`.
The reviewed base is `590193fc0566608bf85baf5f7e9dfcf99a0bbbbd`. This
branch is **not integrated**. Review verdict: do not merge until the
following questions are resolved and the integrated candidate passes its
gates.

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
   regression that interrupts during a chunk and checks materialized
   values, saved PC, and scheduler ordering at the actual exit boundary.
   The current quantum regression compares completed values, not that
   interleaving.
2. **Runtime divide mode.** The pilot checks the launcher's compile-time
   `BENDER_NATIVE_DIVIDE_AVAILABLE` at admission. A separately compiled
   AOT launcher and runtime may disagree when the runtime is built with
   `BENDER_NATIVE_DIVIDE_SHARED=1`. No existing public capability reliably
   identifies the linked VM's mode. Confirm it with a runtime-side
   admission check or another compatible capability and add a mixed-build
   refusal regression.
   The review identified a possible guard mismatch, not a demonstrated
   floating-point result difference.

No pilot functional tests were run as part of the review; the reviewer
inspected the committed source without changing the active checkout.
Scheduler/GC, helper-only AOT attachment, original-PC exits, hard-off,
and fallback still require targeted tests against the final candidate,
plus independent follow-up review. The earlier pilot qualification and
local measurements are preserved in the branch's
`docs/recovery/source-jit-indexed.md` and
`~/Bender-Recovery/2026-12-17/source-jit-indexed-5801c6b68/`.
