# Native R1 entry-gating rollback

AI-agent rollback at user direction: removed the rejected R1 prospective entry-admission checks from public explicit registration, VM trampoline, private dispatch, known calls and inline paths, including the R1 global registry-count VM discovery change. Explicit registration again selects a structurally matching descriptor without requiring registry publication or uniqueness. Known-call generation caching and the prior VM discovery behavior are restored. Existing explicit attachment again records the current registry generation in `try_attach`.

The approved R0 synchronized registry snapshot, locking, poison and overflow policy, registry tests, and Plan 9 compile gate remain. A snapshot is not an execution lease; this rollback does not claim to solve entry-time publication races. Other pre-existing work, including strict floating-point work, is outside this rollback. Independent review remains necessary.
