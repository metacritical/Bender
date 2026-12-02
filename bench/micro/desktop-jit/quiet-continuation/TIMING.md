# Closed JIT continuation: matched warm-call timing

AI-authored benchmark under user direction. Only the closed, no-producer
100,000-term invocation from the [differential proof](README.md) is eligible.
No scheduler API or production behavior changes.

```sh
make desktop-jit
python3 -I bench/micro/desktop-jit/quiet-continuation/run.py --out build/quiet-replay-timing
python3 -I bench/micro/desktop-jit/quiet-continuation/timing.py prepare \
  --replay build/quiet-replay-timing --out build/quiet-timing-panel
# Only after the coordinated timing window opens:
python3 -I bench/micro/desktop-jit/quiet-continuation/timing.py score \
  --out build/quiet-timing-panel --go
```

## Arms and gates

| Arm | Runtime and live-emitted DSO |
|---|---|
| Stock | Unmodified desktop runtime and untransformed emitted C, with telemetry disabled for this comparison |
| Off | Same prototype host and DSO as both enabled arms; quiet continuation disabled |
| Trampoline | Real quiet queue renewal on the fiber stack; fresh try, VM entry, and executor entry |
| Carry | Same quiet renewal inside the existing executor activation, with full structural revalidation and a fresh poll view |

The builder requires a successful current replay, including nonzero renewals,
all real fallback cases, the raw-word mutation refusal, and real host GC.
It compiles all witness traces, census, telemetry and injection hooks out of
both timing DSOs and hosts; their symbol tables are checked separately.
Production scheduler accounting and guards remain enabled. Before scoring,
a clock-free check runs all four timed artifacts for 8 warmups and 65 more
calls each. Every invocation must finish on the normal return path, produce
exact bits `3ffa519be5fbb345`, take no native divide exit, advance exactly
503 resume epochs, finish at scheduler ID 503, and leave 98 credits.
The host consumes each result in a checksum verified by the runner.

Each process initializes one VM, compiles the fixed guest function, performs
one short interpreted call, and loads and registers the already compiled
DSO. That setup is reported separately; it excludes child compilation and
process launch. Then it discards 24 full checked warmups. The scored batch
uses one elapsed-time interval around 128 checked full warm invocations,
each with a fresh fiber. This includes normal recurring fiber setup, checks,
and scheduling, but not JIT compilation, cold crossover, or instrumentation
from the witness. Four-arm order is balanced over 20 matched blocks, with
each arm in each position and each ordered predecessor pair equally often.
Ratios are paired by block. Stock distinguishes net gain on this base from
overhead of the prototype dispatch hook itself.

## Recorded results

| Arm | Median warm time per 100k call | Median setup (once per process) |
|---|---:|---:|
| Stock | 162.4 µs | 1.816 ms |
| Off | 163.0 µs | 1.795 ms |
| Trampoline | 121.0 µs | 1.801 ms |
| Carry | 109.3 µs | 1.796 ms |

Paired geometric time ratios (exploratory 95% log-*t* intervals):
off/stock **1.003** (0.996–1.010), trampoline/off **0.743** (0.738–0.748),
carry/stock **0.673** (0.668–0.677), carry/off **0.671** (0.666–0.676),
and carry/trampoline **0.903** (0.898–0.908). The measured net gain is
against the stock control on this fixture, not an inference from timing a
witness. Carry still pays for frame publication, exact structural
revalidation, queue turnover, latch retry, fresh poll view and reservation,
and ordinary fairness rollovers. The stock comparison is warm-only.

The actual timed arm64 DSO (Apple Clang 21; archived SHA in the receipt)
uses accumulator `d8` and index `x24`, both callee-saved. The loop does
`fadd d8, d8, d10` and `add x24, x24, #1` at `0x968`/`0x96c`.
It publishes both at `0x9b4`, zeroes the old poll view at `0x9ec`/`0x9f0`,
calls the turn helper, retry poll and fresh view accessor, then branches
back at `0xa38` without reloading either value from the published slots.
This claim is for the timed image, not the witness, which used a different
index register.

[Compact timing receipt with all twenty blocks](timing-receipt.json) ·
[Compact differential receipt](replay-receipt.json)

## Base scope

These numbers are historical evidence from the isolated `890c88608` runtime
and emitter. The stripped public branch differs in `src/core/vm.c`, the
scalar-strip emitter, and other runtime files. The
[untimed proof now reproduces on `20cdf77a5`](published-replay-receipt.json)
using scratch-only compatibility guards. The timing runner remains pinned
to the archive; the documented `prepare`/`score` steps do not run on the
published tree. No public-base speedup or scheduler-cost number is implied
by exact untimed parity, and the published guard has a different cost.
