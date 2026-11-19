## Status (archived 2026-11-19)

- **Classification:** PARTIAL — implemented as opt-in only; default off.
- **Evidence:** `tools/bytecode-range-verify.ben` exists; `docs/internals/scalar-range-results.md` — "Keep range optimization OFF BY DEFAULT… +27.2% code size without established wall-time benefit."

---

# Private scalar call runtime regression tests

1. Read stable sidecar API/emitter and send a brief independent runtime test design plus required GC/mutation observation seams before coding.
2. Publish a minimal working actual-source emitter, C differential, and shell matrix using only new `test/native-private-call.c`, `test/native-private-call-emit.ben`, and `test/suite-native-private-call.sh`.
3. Extend within those files to original-PC entries, feature controls, exact hook identity/retirement, signed zero and nonfinite/error fallback, identity/sidecar refusals, and post-GC argument/result mutations without replay where stable hooks permit.
4. Statically review and hand execution to parent. No builds/tests/timings/benchmarks/commits, existing-file edits, or production edits by this subagent.