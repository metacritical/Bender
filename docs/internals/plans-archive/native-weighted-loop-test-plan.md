## Status (archived 2026-11-19)

- **Classification:** IMPLEMENTED.
- **Evidence:** `test/native-weighted-loop.c`, `test/suite-native-weighted-loop.sh` exist; `docs/internals/numeric-loop-residency-results.md`.

---

# Native weighted-loop standalone test plan

AI-authored tests scoped exclusively to `test/native-weighted-loop.c`, `test/native-weighted-loop-emit.ben`, and `test/suite-native-weighted-loop.sh`.

1. Inspect existing native descriptor test APIs and the current loop plan/protocol; send the parent a harness design and API questions before implementation.
2. Implement cohesive standalone emitter, C harness, and runner after confirming the resident emitter API and toggle. Cover direct descriptors, VM parity, precise parked slots/PC, guards, numeric bits, overload fallback, and GC resumption.
3. Review the three-file diff without building or timing; send the parent integration instructions and remaining validation obligations. Preserve unrelated dirty changes.