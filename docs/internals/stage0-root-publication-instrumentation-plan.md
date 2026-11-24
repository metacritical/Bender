# Stage 0 root-publication instrumentation design

## Objective
Add a compile-time diagnostic layer for native executor root publication without changing GC root selection, executor eligibility, poll scheduling, or production behavior.

## Revised ownership model

The original single-TLS-mask sketch is rejected by the independent adversarial review in `stage0-root-publication-adversarial-review.md`. A safe diagnostic needs per-fiber LIFO invocation scopes, an active TLS cursor that is parked/restored with fiber VM registers, and exact checkpoints at every `bender_try`/longjmp boundary. Audit records remain non-root scalar metadata and carry generation/teardown state so stale C activations cannot be mistaken for live scopes.

A nonfiring poll check is not an observable boundary. Publication is required before a firing interrupt handoff, collection/callback/frame-growth operation, fiber handoff, native return/VM exit, or any hook that can observe VM-visible state. `NX_FLUSH` remains telemetry only.

## Steps
1. Complete the current-worktree boundary/emitter inventory and identify unsupported families.
2. Specify and independently review the per-fiber invocation-stack, parking, unwind, and teardown protocol before adding code.
3. Add a small internal native-root-audit module with effect categories, boundary/dirty-publication accounting, and fail-loud assertions.
4. Instrument the native trampoline, collector/call/return helpers, fiber switches, longjmp checkpoints, and generated executor boundary macros; retain fiber frames as the sole GC root authority.
5. Explicitly annotate current raw-local resident emitters with dirty/publish masks; reject audit-mode emission where an emitter cannot describe its publication.
6. Add unit, differential, forced-GC, arbitrary-PC, callback/reentry, fiber-resume, longjmp, teardown, negative-assertion, and build-mode tests; only then use measurements to decide whether a Stage 1 sidecar is warranted.

## Invariants
- No collector, callback, frame-growth, frame-observation, yield/switch, or executor exit occurs while native VM-visible state is dirty.
- BenderFiber boxed frames, roots, and shadow roots remain the only collector roots; this stage introduces no PC maps and does not reduce scanning.
- Audit state never owns a Bender pointer or becomes a GC root; it is thread-local diagnostic scalar state and is cleared at executor exits/resume boundaries.
- Unsupported configurations compile to no-op diagnostics and preserve existing eager semantics.
