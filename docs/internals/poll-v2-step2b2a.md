# AI-authored activation/ledger increment 2b-ii-a

The dormant internal `native_activation_v2` engine implements the normal-return
subset of sections 4, 5 (activation model only), and 7. No v2 executor is
called; no v1 path or `vm.c` changes. Recovery, suspension API, call-enter,
frame serial installation, owner lifecycle integration and emitter migration
remain later increments. `SUSPENDED` is presently entered only by the synthetic
runtime driver to exercise nested contexts and exhaustion/rekey plumbing.

The automatic facade is compared with TLS top before any access; the separately
owned activation stores the identity and ledger. The driver must supply trusted
runtime observations, not executor-provided claims. Publication observes already
materialized state; it cannot itself prove machine-code GC slot stores. The
pending phase forbids subsequent publication, another pending poll, FRAME
transition, nested entry, or conflicting exits. Exit emission does not consume;
normal completion verifies every result byte and actual observation, consumes,
retires and restores the parent. No recovery references may outlive the sidecar
until recovery integration supplies their ownership. Sidecars must be zero-initialized
before first use or normally retired before reuse; begin rejects any record in
the current TLS chain as well as running or non-retired detached records.

The existing process-lineage, lock-free, nonwrapping issuer reserves activation
and invocation IDs before entry. Failure creates no context. Rekey exhaustion
retains last-issued invocation/generation for VM-only correlation and grants no
authority. FRAME transition records retain origin invocation identity while
checking target frame, definition, descriptor (including zero) and PC zero.
The FRAME seam presumes a later checked call-enter performed capability and call
validation; it is not that helper and must not be exposed to executors.

## Hunk classification

- `native_activation_v2.[ch]`: new dormant internal protocol engine; no old path.
- `Makefile`, `meson.build`: compile engine; focused native-only make target.
- `test/c/test-native-activation-v2.c`: test-only synthetic runtime and ID issuer.
- This note: scope, constraints and verification documentation only.

## Focused verification

`make NATIVE_EXECUTORS=1 test-native-activation-v2` passes in arena modes 0/1.
The synthetic driver and included engine also pass with AddressSanitizer in
both modes (linked archive is not instrumented; no runtime VM is entered).
Expected-failure cases require SIGABRT and the protocol diagnostic text.

Mutation experiments, individually applied and restored, all caught:

| Family | Mutation | Detection |
|---|---|---|
| Exit authentication | Omit expected/emitted record comparison | Expected-abort case returns normally |
| Token identity | Omit ledger token comparison | Foreign activation token returns normally |
| Publication/terminal phase | Permit publication while pending | Expected-abort case returns normally |
| Exhaustion | Enter READY rather than DEOPT_ONLY | Phase assertion |
| FRAME origin/target | Validate FRAME against origin observation | Valid FRAME aborts |
| Nested ownership | Discard previous TLS top on child return | Parent restoration assertion |
| Chain alias | Remove TLS chain walk, retain state checks | Reviewer repro expects chain-specific fatal diagnostic; state check alone cannot substitute |

Full gates and independent review belong to separate agents. No performance
claim is made. No runtime frame/callback or nonlocal-unwind safety is claimed
before the deferred integrations.
