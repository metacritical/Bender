# Cost of leaving the live reduction at a quantum

AI-authored diagnostic for the closed 100,000-term reciprocal-squares
function. It asks how much of the measured warm gap could be associated
with **all** expiry work, before attributing a saving to register residency.
It is not an alternate scheduling policy for `bender-jit`.

On the published base `615d485ed` (M2 Pro), the unchanged 200-credit path
parked **502 times per call** and took **165.4 µs** warm. Keeping metering
enabled but granting enough credits for no expiry took **92.1 µs**; the
cooperative control took 92.6 µs. The Julia controls immediately before and
after took 93.7 and 94.1 µs. These no-expiry timings change service cadence
and are **not Julia-parity results**. The within-block saving for metered
no-expiry versus 200 credits was 73.4 µs (exploratory 95% paired interval
72.7–74.1). Across the metered budget sweep, elapsed time increased by
~144 ns per additional park, including the cost of different strip splits.

In 147 sampled transitions at 200 credits, the largest interval was outbound
swap through scheduler selection to inbound swap (86 ns); full revalidation
was 19 ns and retry/strip guards 16 ns. The adjacent-clock loop itself cost
~10 ns per call. The sampled instrumented times are **not additive predictions
of a speedup**: the clocks and calls perturb a path only hundreds of ns long.
The evidence supports investigating the full handoff, not blaming a pair of
register reloads. [All blocks, counts, intervals and build hashes](results.json).

`run.py` builds two private hosts from the matching amalgamation and desktop
launcher. Each host interprets the first call and then installs a real JIT
unit between invocations using the normal compiler and loader. It checks
the result of **every** measured call against the interpreted result and
the expected bits `3ffa519be5fbb345`.

* **Timing:** one host, one compiled and installed DSO, 12 position-balanced
  blocks of 192 calls per arm. Only the freshly granted budget changes:
  100, 200 (production), 400, 1,600, 1,000,000 (enabled but no due poll),
  and cooperative (timeslicing off). Native entries and scheduler selections
  are counted separately; both must equal the number of completed calls plus
  the expected real quantum parks. The failed latch is retried on the first
  new credit: for `n` backedges and `q > 1`, parks per call are
  `floor((n - 1) / (q - 1))`. Two independent Julia runs bracket the screen;
  they are controls, not paired samples in the Bender process.
* **Witness:** separate instrumented host and generated TU, original budget
  200. Every 127th genuine last-credit strip poll records monotonic timestamps
  across consecutive boundaries: native interrupt exit, fiber→host swap,
  host→fiber swap, `run_vm`, prevalidation, postvalidation, executor entry,
  and strip header after retry, following FP/type/range checks but before
  the first new strip reservation. The intervals partition that path; the
  preceding frame publication and last-credit poll are outside the sample.
  they include measurement/branch overhead. A separate adjacent-clock loop
  gives scale only. Never subtract its median from a phase to infer a precise
  cycle cost. Sample counts and the expected total strip expiries must match.

Larger budgets change scheduler responsiveness, and even the no-expiry
control still pays for strip checks and publication. The difference from
200 credits is an optimistic measure of the scope for optimization, **not**
proof that those cycles can safely be removed. Keeping numeric C locals in
scope is also not proof that Clang kept them in hardware registers.

### Decision gate for a continuation

A real optimization must keep the 200-credit arm as its control. The
terminal poll must distinguish a last-credit expiry from external quiesce,
publish the slots and original unretired latch PC, and yield whenever a peer,
timer, inbox, fairness rollover, or debugger/host observer may have work.
Re-entering a proven region also requires current words, constants, FP and
range guards; the last region's poll view and credit reservation don't
survive a scheduler turn. The first fresh credit pays for the **retry of
the same latch**, not another term. If those obligations cannot be met and
observed in differential replay, retain the measurement rather than changing
the scheduler.

```sh
make desktop-jit
python3 -I bench/micro/desktop-jit/quantum-cost/run.py NEW_SCRATCH
```

The raw output is `NEW_SCRATCH/results.json`. `--build PATH` selects a matching
build; `--compile-only` followed by `--use-existing` separates build activity
from the panel. The ordinary CLI and runtime artifact are never replaced.
