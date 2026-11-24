# Fannkuch continuation runtime contract: adversarial review

**AI-authored independent design review.** This records the read-only reviewer verdict for `fannkuch-continuation-runtime-contract.md`. No runtime or emitter implementation was reviewed or authorized.

## Verdict

**GO for retaining the design as a bounded investigation. NO-GO for implementing or enabling even a scratch continuation now.** A boxed-value test-only experiment may eventually be isolated from the blocked global R1 and Stage 0 work, but the design does not yet demonstrate enforceable isolation or exact effect ordering.

The one-shot predecessor token is a conservative mechanism for excluding arbitrary PC 19/20 resume. It is not logically mandatory: a separately proved CALL-local transition could accept every valid PC 20 entry if it used current arguments and the live callee without replaying PUSH or LDU. No such universal proof exists.

## Required revisions before implementation review

1. **Enforceable closed world.** Specify executable harness enforcement, not an assumption: exact caller/descriptor lifetime, no alternate registration or direct native entry, no registry writer or ABA, and a fresh unique/unpoisoned observation despite known-call generation caching. Ambiguity, poison, mutation, and an unsafe already-attached fallback must refuse all native execution for the fixture. Registry snapshots are not execution leases.
2. **Exact PUSH2 and GC ordering.** Identify mechanically why the selected PC 18 seam cannot collect or invoke callbacks, without suppressing an interpreter effect. The interpreter calls `maybe_collect()` before advancing its PC; roots, audit hooks and fallback PC must preserve this ordering. Adding a warm hook is itself an invalidator unless reviewed.
3. **CALL and return protocol.** Place the known-call gate before every polling ladder branch. Refusal performs no poll; an interrupt exits at PC 20; success installs a genuine frame and uses the CALL GC seam; deferred return retains the saved CALL through return GC before publishing PC 21. Specify chain-budget behavior.
4. **All unsupported entry paths fail closed.** Dropping the experiment token must not fall through to another unsafe preattached executor. Alternate registration, private dispatch and direct executor calls need explicit exclusion or guarded refusal.
5. **Nonvacuous controls and mutants.** Exercise branch/direct entry to PCs 19/20 using rebound certificates, stale/nonempty pending stack, wrong live argc, live environment/callee rebinding, replaced descriptor, ambiguity/poison after attachment, epoch/generation changes, quantum boundaries, stack growth, GC relocation and roots, wrong arity/type/error, trace/profile/debug, nested fibers, result objects, return GC and exact PCs. Positive counters must show the intended path; refusal reasons must be specific.

Static CFG proof remains useful but cannot establish live identity, entry provenance, registry coherence, polling, GC or return behavior. Existing `bender_native_known_call_enter` supplies useful mechanics, not a coherent admission lease.
