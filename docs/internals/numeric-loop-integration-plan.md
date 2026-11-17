# Integrate verified numeric loop changes

**AI-authored; user authorized integration to master.** The previous hold was a red scheduling-dependent cache assertion, not a failure of the weighted loop. No performance experiment was repeated.

## Verified integration
- Exact cold/warm cache-test correction independently reviewed: cold1000 result+two installs retained, DEFINE+REF1000 and repeatedDEFINE accounting exact; separate completed-ACK burst requires1000REF/0DEFINE/0installs. No cold prewarm, sleep, threshold lowering or lane-runtime change. Focused73/73.
- One subsequent serial `make -j1 NATIVE_EXECUTORS=1 test test-native-weighted-loop` passed exit0. Helper152summaries31423/31423,0helper skips; standalone alias147; examples compile-only. All5weighted matrix modes including qualified ASan+UBSan green.
- Log /tmp/bender-numeric-integration-native.log. Original red /tmp/bender-weighted-full-native.log retained. Golden492 already green; prior native full matrices/forcedquantum, portable/modular and source/assembly gates retained.
- Measured1.864x local weighted benefit unchanged; exact pairs/summary/protocol/rawCSV/provenance copied byte-for-byte into docs/internals/numeric-loop-evidence.
- Strong independent reviewers accepted feature wiring and exact test correction. Static quality tools report duplication/test scaffolding and unindexed/generated reach; these are disclosed limitations, not claimed universal static-green results.

## Landing
Commit explicit55 intended source/test/doc files on current master; no separate branch merge is needed. Preserve four unrelated root plan files, frozen S5 and raw failed evidence. Do not reset/stash/delete/amend/push. Verify commit contents and branch after normal commit. The new weighted feature stays OFF by default (emit opt-in BENDER_NATIVE_NUMERIC_LOOP=1), bytecode layout unchanged. Overall optimization goal remains incomplete.

## Landing checklist
1. Exact55file staged inventory and whitespace review passed; unrelated root plans excluded.
2. This document accompanies the normal integration commit to master; verify commit identity and post-commit status in the session record.
3. Report exact feature scope; no cross-language/global speed claim.