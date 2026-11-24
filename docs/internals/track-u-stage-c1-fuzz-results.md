# Reduced Stage C1 fuzz campaign (AI-authored)

## Scope and outcome

The user requested read-only analyzer/verifier testing, with scratch artifacts and this report; the agent made no production source edits. The agent-generated deterministic campaign ran 6,000 seeds. Of these, the analyzer accepted 3,442; all 3,442 contracts passed the verifier and matched the separate scratch oracle for edge destinations and per-PC incoming/outgoing representation states. The agent applied **one**, not all, mutations per accepted contract (3,442 total); every mutant was rejected. There was no observed forged-contract acceptance or analyzer/verifier disagreement. This is not a proof, and the user-requested full coverage was not achieved: fewer than 5,000 seeds reached accepted analyzer/verifier cross-checking.

A conservative availability counterexample appeared: analyzer declines 2,558 generated cases with `:definition-shape` due to signed-32-bit bitwise operations on valid unsigned high-bit encodings. Example snapshot words `[1564 296 299 297 28 4294901789 3]`, two slots, ordinary zero flags/arity, no constants, definitions, or environments. Scratch instrumentation exposes `value 4294901789 out of range for 32-bit signed integers`. The last high-bit word before return encodes a backward conditional; the analyzer's catch converts the runtime error to `:definition-shape`. This is a fail-closed limitation, not evidence of unsound admission. The independent oracle was not applied to declined cases. No change was made to production code.

## Evidence and reproduction

Scratch directory: `/private/tmp/stage-c1-fuzz-20261123T230954Z/`. It contains copied analyzer/verifier modules (SHA-256 digests in `results.json`), AI-authored `fuzz.ben`, independent `oracle.ben`, `targeted.ben`, `boundary.ben`, raw logs, and summary `results.json`. From repository root:

```sh
build/bender /private/tmp/stage-c1-fuzz-20261123T230954Z/fuzz.ben
build/bender /private/tmp/stage-c1-fuzz-20261123T230954Z/targeted.ben
build/bender /private/tmp/stage-c1-fuzz-20261123T230954Z/boundary.ben
make test-stage-c1
```

The generator explicitly constructs graph targets alongside encoded instructions; the oracle imports neither analyzer nor verifier and uses a queue-based monotone state propagation over those generated graphs. It compares every decoded edge's ordered target and every row's in/out states, including nil/unreachable, for accepted snapshots. The oracle is independent of production decode but not independent of the generator's intended graph, and it checks representations, not poll semantics or complete VM behavior. The deterministic LCG has low-bit correlations; do not interpret counts as statistical coverage.

## Mutations and targeted cases

Each accepted seed received one category by seed modulo 13. Rejection counts: word 265, target 279, logical arm 284, entry 261, opcode 253, flags 274, join 263, writeback 269, duplicate/omit 277, cycle 259, prototype 260, poll edge-id 246, phase 252. Some randomized mutants inject a malformed field rather than alter an existing applicable obligation, so category counts must not be treated as semantic-site coverage.

Additional explicit fixtures changed a **real** self-loop poll edge ID, phase, resume flags, writebacks, entry guards, reloads and resume PC; all seven were rejected. A real mixed-representation diamond's two incoming writeback edges was changed to duplicate one while omitting the other, and its boxed join was forged as numeric; both were rejected. These targeted checks supplement but do not satisfy exhaustive per-contract mutation. Current `make test-stage-c1` passed 17 snapshot, 34 CFG, 31 verifier, and 8 cross tests.

## Resource probes and limitations

Linear fixtures at 127 and 128 words and 63 and 64 slots analyzed and verified; 129 words declined `:word-budget`, 65 slots declined `:slot-budget`. On a two-word fixture iteration limits 0 and 1 declined `:nonconvergence`; 2, 3, 255 and 256 accepted and verified; 257 declined `:iteration-limit`. Verifier default limits were used for successful boundary cases, not separately swept.

The main generated corpus has two slots, no constants or comparisons, and single selected mutations; it does not cover arbitrary snapshots, all supported opcodes, branch-negative-offset successful fixpoints, all malformed structures, or adversarial resource exhaustion. Targeted tests are finite examples, not full coverage. A stronger follow-up should fix or classify unsigned decoding, generate at least 5,000 *accepted* diverse cases with a better PRNG, mutate every applicable category per case, independently oracle the declined cases and verifier resource limits, and include constants, comparisons and high-slot joins.
