## Status (archived 2026-11-19)

- **Classification:** IMPLEMENTED (offline prototype); production path retained C.
- **Evidence:** `tools/native-backend-llvm.ben` exists. `docs/internals/native-backend-comparison-results.md` — "Keep C/Clang as the production native path for now… no demonstrated LLVM win."

---

# LLVM direct native backend prototype

1. Read the approved prototype plan and existing emitter conventions; confirm the exact common producer contract.
2. Send the parent the concrete LLVM emission design and wait for approval before writing the owned file.
3. Implement the AI-authored direct LLVM emitter in `tools/native-backend-llvm.ben` only, under 500 lines.
4. Perform scoped static/syntax checks (no kernels, builds, timings, or commits) and report semantics and verification limitations to the parent.