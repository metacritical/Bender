# R1-v2 lifecycle scaffold: adversarial design review

**AI-authored independent read-only review** of `r1-v2-lifecycle-scaffold-design.md` and the current writer audit at source snapshot `286fcee64496ad0517fec7844f536c1079d17471`. No implementation, build or test was reviewed.

## Verdict

**NO-GO for implementation.** The diagnostic-only storage, absence of FuncDef authority fields, degradation on OOM, explicit unmarshal paths and fast-exit cleanup are useful directions, but the design is not implementation-ready.

## Blocking corrections

1. **Preserve off-build behavior.** Adding existing `bender_native_invalidate()` calls to native link or FFI, or moving debugger invalidation, changes epochs consumed by current native validation and caches even with the observer disabled. Remove these changes from the scaffold. If their ordering is needed for future authority, treat them as a separately reviewed behavior change after the observer itself is complete.
2. **Remove policy contradictions.** The writer audit's speculative restoration of authority on rollback or preservation of explicit origin across breakpoints conflicts with this non-authorizing observer and the approved future VM-wide revocation contract. Label it as rejected/historical speculation; it must not guide scaffold code.
3. **Resolve owning heap and ID issuance.** A death hook cannot use the current TLS VM unless allocation ownership is proved. Shared/foreign definitions and code-cache identities must safely degrade rather than delete another heap's record or leave an address-reuse alias. Specify the allocation-owner lookup/retirement mechanism and an exact nonthrowing synchronized issuer for pthread, Windows, Plan 9 and nonthread builds before coding.
4. **Characterize nonlocal exits.** Native-link returned-false rollback is not equivalent to panic or `longjmp` after shallow-copy transfer and mutation. Observer hooks must not leak resources or report a complete lifecycle when an existing nonlocal exit bypasses them. Enumerate these seams and either intercept them safely or classify the enabled observer profile unsupported.
5. **Strengthen verification boundaries.** Require default-off versus enabled semantic parity; quarantine versus actual death distinctions; address reuse; full/fast teardown; supported allocation/panic/reentrant failures; A/B heaps; marshal and code-cache paths; link success/refusal/rollback; and stale-alias tests that never dereference stale pointers or treat records as liveness proof.

No entry gate, provenance authority or security property may consume this observer. Implementation remains paused until a corrected design receives a new independent GO.
