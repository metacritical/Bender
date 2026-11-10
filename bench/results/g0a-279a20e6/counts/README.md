# Rejected first probe-output attempt

The initial probe wrote teardown counts to stderr. String workload counts
are valid and match the accepted rerun (428006 vs 348005 births), but the
first suite batch fails suite-ev's exact merged child stdout/stderr assertion:
probe diagnostics are deliberately visible there. Do NOT use this run for
suite timing or count claims. Kept only as a labeled setup-failure record.
The accepted `counts-file/` rerun sends debug output to a separate append-only
file inherited by children, preserving application stdout/stderr. All its
commands exit zero. Counted timings are not used for performance claims;
those come from the separate normal-build `timing/` run.
