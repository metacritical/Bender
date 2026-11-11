# AI-authored invalid normal gate setup, preserved

Source commit4bbc4cb6 unchanged. tmp/n1-gates-4bbc4cb6 normal source-fresh build succeeded; lane-stop and suite-aot-multiseed succeeded, then suite-aot-profile-env failed exit1 before remaining cases. No pass claim for full gate and no emitter regression attribution.

Cause confirmed read-only: command journal shows global BENDER_NO_PROFILE=1; generated /tmp/bender-aot-profile-env-binary.c lines969+ reads noprof=getenv("BENDER_NO_PROFILE") and suppresses expected automatic collection; test/suite-aot-profile-env.ben lines22..32 intentionally expects normal-return profile. Its image/child outputs completed but dump absent. This environment contradicts normal PGO selftests. Original commands/logs preserved; no production/test edits or rerun-until-green change.

Parent authorized gate-environment correction: remove BENDER_NO_PROFILE for FULL NORMAL and stock lane checker; clear inherited BENDER_/JANET_ variables, then only set private cache/AOT paths and lane mode. Targeted native witnesses may disable profiling as explicitly labeled. Restart complete normal sequence in a new root. Rebuild serially for simple independent provenance; not necessary for runtime-env correction but avoids stale build ambiguity.
