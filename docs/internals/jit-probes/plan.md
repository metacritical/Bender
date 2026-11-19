# JIT feasibility and architecture design

1. Inspect the existing AOT/VM/native contracts and prior Goose/backend research, recording exact source references.
2. Run isolated compile-latency, code-size/instruction, dynamic-loading and dependency feasibility probes; retain scripts and raw outputs under docs/internals/jit-probes/ without runtime changes or benchmark timing.
3. Write an AI-authored JIT design grounded in those measurements and source contracts, review evidence and scope, then commit only the requested documentation/probe paths and report to the parent.