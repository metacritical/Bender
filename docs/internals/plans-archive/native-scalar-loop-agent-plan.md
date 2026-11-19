## Status (archived 2026-11-19)

- **Classification:** IMPLEMENTED.
- **Evidence:** `tools/native-scalar-loop.ben` exists (commit `4f2a5326`); `docs/internals/native-scalar-loop-results.md` — "Implemented… 315 lines."

---

# Native scalar loop module

1. Inspect the approved execution plan, descriptor/verifier contracts, and existing C emitter conventions without source edits.
2. Send the parent an explicit minimum-support design covering guards, original-PC flow, state materialization, and polls; wait for explicit approval.
3. After approval, implement only the new AI-authored `tools/native-scalar-loop.ben` and a cohesive helper if needed. Do not build, measure, commit, or edit integration files.
4. Perform permitted source-level checks and report API, supported cases, and remaining verification obligations to the parent.