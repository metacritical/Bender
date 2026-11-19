## Status (archived 2026-11-19)

IMPLEMENTED (6e9c53ff, 14dfca05); time-neutral vs hand kernel (4e3a8457).

# Capability 2b-prime — certificate-driven region lowering

AI-authored implementation under user direction. Default-off; preserve hand witness oracle. No commits/pushes or timings.

1. Add certificate-derived original-PC C emitter and conservative explicit guard-policy→prove→verify path; runtime strict-FP fallback, exact publications/live reads/polls/counters.
2. Wire independent BENDER_NATIVE_REGION_PROOF=guard|resident hook without changing hand witness semantics or default C.
3. Differential hand-versus-certificate Mandel and shifted-slot source through same emitter, five configurations and exception/mutation/alias/poll state cases.
4. Run default golden and full native gates; inspect emitted/linked activation and report files/evidence after compute stops.