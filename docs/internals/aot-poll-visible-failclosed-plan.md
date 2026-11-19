# Fail-closed poll-view ABI correction

AI-authored correction after independent Luna review; old cohort is superseded and never cleared for timing. Host explicitly released by Terra through parent.

1. Initialize generated view fully and honor accessor rejection without relying on writes to unknown ABI size/version. Retain accessor no-write-on-invalid-contract behavior.
2. Add canary/no-write ABI refusal tests and forced generated accessor mismatch/failure regression, proving ordinary helper fallback with exact state.
3. Re-run supported/unsupported/mismatched-client/sanitized gates, default golden and full native regression as appropriate.
4. Build fresh matched cohort IDs/hashes, re-inspect actual linked initialized/status-guarded paths, explicitly supersede old metadata and notify when compute stops. No timings/commits/pushes.