# Coroutine sieve diagnostic

This AI-authored profiler compares five Bender implementations of the pull-based
[extended coroutine sieve](../micro/extended/coro-prime-sieve/bender/coro-prime-sieve.ben).
The scored Bender implementation uses fibers; the scored
[C peer](../micro/extended/coro-prime-sieve/c/sieve.c) uses a chain of stackless
state objects. The controls here keep the implementation language and inputs
fixed. The catalog, original ports, output fixtures, and scores are unchanged.

## Run

Use Python 3.10+ and a built `build/bender`. The default engine runs Bender
source with loop JIT and type-profile collection disabled. `--engine aot`
requires a matching Bender build, its `tools/` tree, its runtime library, and
a C toolchain. It builds hybrid native images with `--no-jit --no-auto-pgo`;
functions without native executors still run in the VM.

```sh
# Audit only. Accepts any distinct prime counts from 0 through 1500.
python3 bench/profile-sieve/run.py --sizes 0 1 10 100 1500
python3 bench/profile-sieve/run.py --engine aot --sizes 100 1500

# Opt-in diagnostic timings. Run on an otherwise quiet host.
python3 bench/profile-sieve/run.py --engine aot --sizes 100 500 1500 --blocks 5 \
  > sieve-profile.json

# Receipt tests and VM integration smoke.
python3 -B bench/profile-sieve/test_profile_sieve.py
```

Pass `--bender /path/to/checkout/build/bender` to use another build. For the
test script set `SIEVE_TEST_BENDER` to that binary. `--timeout` limits each
build or invocation in seconds.

## Controls and checks

| Arm | Stage transport | Stage setup |
| --- | --- | --- |
| `fiber` | Private Bender fibers, `resume` and `yield` | Source plus a filter for every discovered prime |
| `closure` | Ordinary calls and returns between closures with explicit state | Same growing chain |
| `flat` | Candidate-major loop over earlier primes | Earlier primes stored in a single array |
| `fiber-prebuilt` | Same fiber stages as `fiber` | Prebuilt before the kernel clock |
| `closure-prebuilt` | Same closure stages as `closure` | Prebuilt before the kernel clock |

Each arm pulls or visits candidates in ascending order. It tests filters in
prime order, stopping at the first divisor, with no square-root cutoff. The
growing chains install the unused final filter just as the scored port does.
The prebuilt chains take filter predicates from the canonical fixture and pull
each successive chain head once. They still generate the candidate stream and
discover their outputs by doing the same modulo tests.

Before taking timings, the runner compares every arm's complete output to the
corresponding prefix of the checked-in `1500_out` fixture. It also checks natural
candidates, modulo tests, stage counts (logical for `flat`), and an ordered
checksum of `(candidate, prime)` tests against a reference replay. For the
chain arms, instrumented pulls and deliveries must each equal `modulo_tests + n`.
The fiber arms count the actual `resume` and `yield` sites and check in audit
mode that every resumed child yields. `fiber_transfers` counts the two
language-level directions (into the child and back to the parent). It does not
count OS thread switches, internal VM entries, or interrupts. At 1500 primes,
each arm visits 12,552 candidates and performs 1,152,910 modulo tests; each fiber
arm executes 1,154,410 resume/yield pairs.

## Reading timings

Timed runs compile out the audit instrumentation and still check the number
of primes, last prime, and ordered prime checksum after the kernel clock stops.
The kernel window includes the sieve and result accumulation. The growing arms
also include stage construction; the prebuilt arms exclude construction calls,
but first-resume costs and the different live heap can still matter. Compare:

- `fiber` against `closure` for the end-to-end stage transport comparison.
- `fiber-prebuilt` against `closure-prebuilt` to remove stage construction calls
  from that comparison. The difference also includes differences in VM
  execution, stack representation and GC; it is not a direct per-switch timer.
- `closure` against `flat` to see the effect of collapsing the chain into an
  indexed loop without changing the tested `(candidate, prime)` sequence.

The JSON receipt records the executable, source and fixture identities, audited
work, and any raw timing samples and kernel medians. `process_seconds` includes
launch, compilation in VM mode, prebuilt setup, output, and exit. The runner
uses fresh children one at a time, with one unreported warmup per arm and a
rotation through the five arms. Five blocks put each arm in each position once.
These diagnostics use a controlled workload and are separate from score
qualification.
