# AI-authored durable registration validation

User-directed registration implementation and validation by an AI agent. Base:
`52b248842e8e8f768fabeab020779079999b5e82`. No optimization/performance claim.

## Source seals

- Registration patch: `54dee2effd74e143a735400c2c11bd48a0869ddecfdfe84999923e5965ed0306`.
- Separate future test correction: `569899b26f3f262c7458ab8ecb006c218e1c51fc07b42b789f8b24ee6da413c8`.
- Combined 12-file snapshot: `4bb8183baba4c9ea9bc32529d3306bd6b306f53457cd374cf13d6dd67dd77f21`.
- Exact checkout and file seals: `restart/checkout-sha256.json`, `restart/freeze.json`.

Validation used a fresh uniquely located external checkout at
`/private/tmp/bender-registration-restart.zlyKIT/source`, with `/usr/bin/clang`
(Apple Clang 21), `-O1 -g -ffp-contract=off`, empty LDFLAGS, private cache/AOT/TMP
from first bootstrap, Python assertions, and ordinary full-suite PGO enabled.
Source remained unchanged across the complete successful restart; runner input
and artifact hashes were verified again afterward. No concurrent builds.

## Complete successful restart (each natural exit 0)

| Gate | Actual result |
|---|---|
| Safe runner contracts | 3/3: exit37/77 propagation, stale source refusal, environment controls |
| Full `make test` from beginning | 138 parsed suite summaries, 8805/8805 assertions; callback 72, bounded array-ensure, source-byte discovery, lane-stop, examples loop also passed |
| Corrected future suite within full gate | 22/22 |
| Shared native pure-fallback target | **52 actual subordinate commands**, all exit0; OFF and ON each ran seven owned cases, originals/wrapper/profile500/warm/cold; producer/member/rejections, ABI witnesses, normal-object nm absence and one separate observer seam passed |
| Actual-emitter LENGTH | Builtin LEN and differential callback/method/error/GC/mutation/debug/quantum fixtures passed |
| Safe N1 negatives | Source/runtime/CLI/generated tamper refusal, exit37 propagation/later-fixture absence and existing-output refusal passed with identical CC/N1_TEST flags |

`restart/default-summary.json` counts only explicit `Finished suite` rows. Its
`skipped: 0` is **not a global no-skips claim**. Raw stdout includes the optional
`SKIP suite-shared.ben (needs BENDER_SHARED_STACKS=1)`. Script-only fixtures are
not all counted in those 138 summaries. An earlier agent handoff said 54 native
commands; inspection corrected it to **52**, as `pure-fallback/commands.json`
and `restart/pure-fallback.out` show.

Normal object ABI witnesses compare native flag, sizes and selected offsets.
Their VM sizes happen to match despite the conditional member; this does not
replace the per-mode compile guards. Both normal nm outputs lack the observer
injection symbol. The separate seam object's injection never enters the normal
objects/CLIs. Existing wrapper `ev-thread passed` text is not asynchronous
worker-completion proof; that historical fixture limitation remains explicit.

## Preserved first failure and bounded correction

The initial full default run failed at unchanged `suite-future.ben:34`, checking
an error future was unrealized immediately after submission (20/21). Preserve
`initial-attempt/default.*` and `first-substantive-failure-seal.json`. A prior
preparation-only failure used direct toolchain clang without SDK discovery;
its logs are under `initial-attempt/preparation-attempt-1/`. The successful
compiler was changed to `/usr/bin/clang` and Make-default build-ID quoting was
corrected before the successful bootstrap. No runtime/assertion weakening.

Exactly one unchanged standalone run on candidate and one on exact baseline
both passed 21/21. Those reruns are **inconclusive** and do not erase the failure.
Source contract independently showed the test's unsupported ordering assumption:
future* submits before returning; `realized?` intentionally accepts an already
available protected error reply. The reviewed test-only correction adds distinct
thread-channel readiness/gate synchronization in the same lexical let, preserves
the original pending/error/repeated-deref/settled assertions, and permits error
completion only after checking pending state. No sleeps or runtime changes.
One corrected standalone run passed22/22 before the complete new restart.

Prior roots retained:
- Candidate/failure/comparison: `/private/tmp/bender-registration-validation.HMGnIJ`.
- Exact baseline comparison: `/private/tmp/bender-registration-baseline.ImrE2X`.

## Evidence scope and limitations

Complete captured outer stdout/stderr/exit files, inner runner command journals,
provenance manifests, source hashes and native outputs are stored here. Large
binaries/generated C remain at the recorded external paths and are SHA256-sealed
in `external-artifact-seals.json`; `external-raw-index.json` seals the originals
of copied textual evidence. JSON copies with full environment dictionaries retain
only task-relevant environment entries to avoid committing unrelated environment
values; their unfiltered original hashes/locations remain recorded.

Outer invocation provenance is described in `outer-invocations.md`: it is a
**retrospective transcription from the agent tool calls**, not a contemporaneous
machine-generated command journal. No exported raw tool transcript was available
as a file. Inner pure-fallback/N1 journals were written during execution.

Linux/GCC CI wiring was source-reviewed only; remote CI was not run. Host macOS
Clang paths were exercised. No Windows/Meson/cross-RUN or generic sanitizer/inline8
matrix claim. No packages installed, benchmark workload added, protected historical
seal changed, master merge or push.

Static checks passed Python AST/shell syntax and git whitespace checks. Ripwire
names the exercised drivers, but its quality delta flags runner-main size/
complexity and trivial SHA256 helper duplication; unittest's dynamic discovery
also appears as dead code. These are disclosed review debt, not a clean static
quality-gate claim. The bounded local digest avoids importing unrelated N1
module initialization/policy; validated frozen source was not refactored afterward.
