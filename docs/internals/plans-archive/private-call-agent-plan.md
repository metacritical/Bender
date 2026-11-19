## Status (archived 2026-11-19)

- **Classification:** TRIED-AND-REJECTED (as a performance path).
- **Evidence:** `docs/internals/private-native-call-results.md` — "It is not a throughput improvement… private path took 3.75–3.78 times as long… Keep BENDER_NATIVE_PRIVATE_CALLS default off." `native-call-residual-results.md` attributes the loss to validation work (15 structural matches + 15 verifier calls per packet).
- **What was tried and why it failed:** A bounded private calling convention for numeric calls. It works mechanically but per-packet validation cost makes it several times slower than the public path.

---

# Private scalar call proof design

1. Inspect original bytecode call/push formats and existing identity checks without editing runtime or existing modules.
2. Propose an exact bounded caller/leaf certificate schema, raw-word semantics, guards, and trust boundary to the parent.
3. Await explicit architecture/design approval and prerequisite readiness before implementing only the new private-call verifier module.
4. Report the approved design or frozen artifact without running builds, tests, timings, or commits.