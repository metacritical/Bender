# Lessons from SBCL for C-based native generation

**AI-authored investigation; user-directed.** Keep C as production backend, building on03a8fbb8. User asks how SBCL achieves unboxed/native code and what to learn, including 'realtime' generation. This is research/design, NOT authorization to add a JIT, runtime executable memory, remove safety checks/polls, or implement another Bender IR.

## Steps
1. Investigate SBCL native compilation, type inference, representation selection, local calling conventions and compilation-at-definition/load behavior using authoritative documentation and installed source/evidence. Distinguish SBCL's compiler IR internals from transferable mechanisms.
2. Independently map present Bender verified-bytecode/C lowering costs against the measured SBCL machine code, separating proven facts from unmeasured hypotheses. Identify safe C-path improvements and proof requirements.
3. Synthesize a prioritized roadmap: durable unboxed live ranges/native calls, range/effect proofs, narrower materialization, compile-on-demand tradeoffs and latency/security/GC/ABI constraints. Explicitly distinguish AOT/install/load-time cached C compilation from a speculative JIT; ask for scope approval before architecture changes.

## Deliverable
An actionable explanation of what SBCL does, what C already does well, what is missing in Bender, and the next bounded evidence-led experiment. No performance retiming or production changes during this investigation; broader unboxing goal remains incomplete.