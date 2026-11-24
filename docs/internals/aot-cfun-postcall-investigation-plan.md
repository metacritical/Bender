# N3 post-call handoff correctness investigation

AI-authored under user direction. No freeze/timing; direct-C-call optimization remains experimental and uncleared. Strict division stays separable.

1. Preserve VM oracle and record overflow divergence between successful native continuation and forced post-call re-gate exit.
2. Read all existing dispatch/trampoline/resume PC commit/reload and observer seams; design scoped split dispatch-PC/last-committed-PC handoff only if sound.
3. Document exact ownership, reconvergence, polls/GC/signal/fusion implications and required actual-generated/forced-re-gate tests.
4. Send design for independent review before implementation. If no narrow sound mechanism, disable direct-C-call opt-in and retain strict divide only.