## Status (archived 2026-11-19)

IMPLEMENTED: Opus-found resident stale-load fix; included in 6e9c53ff.

# Certificate emitter review corrections

AI-authored fixes under user direction; host released. Preserve hand oracle/defaults; no timings/commits/pushes.

1. Fix guard-derived resident initialization, noop telemetry, hook ordering, exact guard/fallback correspondence and signed-zero C constants.
2. Add argument-carried asm repro differential fixture plus noop/signed-zero coverage; run five-config existing and new state matrices.
3. Run default golden/full native gates, create fresh evidence cohort and explicit correction record, notify after all compute stops.