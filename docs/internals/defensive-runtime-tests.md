# Defensive runtime regression gate

AI-authored fixes and benign unit/compatibility coverage. `make test` depends on
`test-defensive-runtime`, which runs these three actual-source C fixtures:

- `test-env-detach`: already-detached idempotence and bounded validation failure.
- `test-marsh-lengths`: small truncated counts, checked arithmetic helper contracts,
  valid sparse 4096-slot function metadata roundtrip.
- `test-cc-generated-cleanup`: normal producer-generated DEFINE/REF and retirement
  cleanup; no modified wire data and no execution of placeholders.

These fixtures include internal full amalgamation definitions. Default Make builds
and native Make builds support them. With `BENDER_NO_AMALG=1`, Make produces an
image-only `build/c/bender.c`; the three targets explicitly print an **unsupported
skip**, not a modular-build pass. No modular-build coverage is claimed. Existing
repository modular-build blockers and other amalgamation-based gates are separate
from this scope; this change does not repair or certify the modular configuration.

The scratch-array barrier and native scratch-handoff changes from the source
branch (agent/unmarshal-budget-b dacd0b2dd, 9c59c97da) and their
test-scratch-tuple-retention fixture were not salvaged: the fixture passes on
master without them, so no failure was reproduced.

`test/suite-verifier-safety.ben` preserves historical malformed inputs for
rejection-only checks. Accepted malformed functions print an ACCEPTED sentinel and
fail the check; they are never executed. Perl is an explicit watchdog dependency
for those child cases. If unavailable, the suite reports the number of skipped
child cases while benign compatibility and in-process assertions still run. The
separate historical cleanup-placeholder fixture is non-executing; the generated
producer fixture above supplies normal lifecycle compatibility evidence.

No huge-allocation/crash/hang/corruption probes or performance timing are part of
the added tests. Decode wire/arithmetic bounds do not constitute an aggregate
allocation budget; see `unmarshal-resource-limits-proposal.md` for that unresolved
policy and proposed rollout.
