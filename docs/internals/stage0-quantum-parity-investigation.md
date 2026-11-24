# Stage0 quantum parity investigation

**AI-authored, user-directed scratch investigation.** On this snapshot, a bounded interpreter/wrapper comparison is possible for all four cases at the poll boundary. This corrects the *API-as-used* limitation in [the certification attempt](stage0-fixture-certification-results.md), not its overall UNSUPPORTED / NO-GO verdict. No repository runtime, generator, or test was edited. This is not a general VM, GC, concurrency, or production certification.

## Method and limits

The exact verifier-accepted fixture is `0x0001002b, 0xffffff1c`: `LOAD_INTEGER slot 0, 1`, then backward `JUMP -1`. Entries are PC 0 and PC 1, initial slot is numeric -7. The native wrapper executes the load if entering PC 0 and one jump poll. `bender_continue` runs until a signal; a nonfiring jump loops, so it cannot by itself expose the first nonfiring edge. Its inner resume unconditionally refills `quantum_remaining` to `BENDER_QUANTUM_BUDGET` (200 in this build), unless the internal one-shot `quantum_inherit > 0` overrides it and is consumed. Merely setting remaining to 3 before a direct continue does not set the budget at the poll. `auto_suspend` short-circuits the decrement.

The public `bender_step` offers a bounded alternative: it temporarily sets the debug bit on the next instruction, calls `bender_continue`, then restores the word. For PC 1, step the jump once. For PC 0, first step the load to the breakpoint at PC 1, then step the jump to the breakpoint at PC 0. The first step does not poll, but the second resume refills again. The probe sets the wrapper's initial remaining to the *natural* refill value 200, making the jump's initial remaining equal in both paths without relying on internal VM layout. The interpreter uses native-debug bypass where native executors are enabled. The breakpoint is restored before observation; assertions check both exact words afterward. This is a **debugger-assisted, two-resume observation**, not an uninterrupted PC 0 execution, and does not show a nonfiring return from plain `bender_continue` or avoid its refill. It observes one jump edge with equal poll-entry budget, not one instruction for the full PC 0 wrapper. It uses no added runtime test hook.

`bender_step` returns DEBUG at the target for a nonfiring poll, whereas the wrapper returns native VM; firing returns INTERRUPT and leaves PC at the jump in both. These distinct signal domains and debugger flags are not identical full fiber state. Comparison is limited to slot bits, saved PC, remaining budget and corresponding fire/nonfire outcome. Breakpoint byte mutation makes this unsuitable as an unqualified concurrency, bytecode-immutability, or instrumentation-free oracle. It also does not independently count firing polls: auto-suspend leaves remaining unchanged. For arbitrary positive budget 3, internal `bender_vm.quantum_inherit=3` can select a one-shot resume budget (as in `test/native-backend-prototype.c`), but this is internal state, not the public poll-view API, and was **not tested** here; setting wrapper to 200 suffices for the equal-budget test below.

## Commands and observed results

On the existing certification scratch tree, the previous frozen `inputs/` and `evidence/run1/runtime.o` were reused; see its certification document for configuration and provenance limits. The new AI-authored files and executable are in `/private/tmp/stage0-quantum-parity-probe/`: `probe.c`, `probe`, `fixture-200.c`, and `fixture-200`. They are local scratch artifacts, not a hermetic or durable archive. `probe.c` initializes the exact verified function and rooted fiber for each case; sets the poll view's auto-suspend, quantum=4, and remaining=200; performs the steps above; and asserts the signal, pc, bits, remaining and restored words.

```sh
clang -std=c11 -O2 -DBENDER_SINGLE_THREADED \
  -I /private/tmp/stage0-cert.zYqd16qz/inputs \
  /private/tmp/stage0-quantum-parity-probe/probe.c \
  /private/tmp/stage0-cert.zYqd16qz/evidence/run1/runtime.o -lm \
  -o /private/tmp/stage0-quantum-parity-probe/probe
/private/tmp/stage0-quantum-parity-probe/probe
```

```text
entry=0 fire=0 signal=2 pc=0 bits=3ff0000000000000 remaining=199 words=0001002b,ffffff1c
entry=0 fire=1 signal=12 pc=1 bits=3ff0000000000000 remaining=200 words=0001002b,ffffff1c
entry=1 fire=0 signal=2 pc=0 bits=c01c000000000000 remaining=199 words=0001002b,ffffff1c
entry=1 fire=1 signal=12 pc=1 bits=c01c000000000000 remaining=200 words=0001002b,ffffff1c
```

The wrapper experiment changed only the scratch fixture's budget constants, leaving production untouched:

```sh
sed -e 's/\*pv.remaining=3;/\*pv.remaining=200;/g' \
    -e 's/\*pv.remaining==3/\*pv.remaining==200/g' \
    -e 's/(fire?3:2)/(fire?200:199)/g' \
    /private/tmp/stage0-cert.zYqd16qz/inputs/fixture.c > /private/tmp/stage0-quantum-parity-probe/fixture-200.c
clang -std=c11 -O2 -DBENDER_SINGLE_THREADED \
  -I /private/tmp/stage0-cert.zYqd16qz/inputs \
  /private/tmp/stage0-quantum-parity-probe/fixture-200.c \
  /private/tmp/stage0-cert.zYqd16qz/evidence/run1/runtime.o -lm \
  -o /private/tmp/stage0-quantum-parity-probe/fixture-200
/private/tmp/stage0-quantum-parity-probe/fixture-200 | grep -E 'observation|FAIL'
```

```text
observation entry=0 fired=0 pc=0 bits=3ff0000000000000 remaining=199 step=0
observation entry=0 fired=1 pc=1 bits=3ff0000000000000 remaining=200 step=1
observation entry=1 fired=0 pc=0 bits=c01c000000000000 remaining=199 step=0
observation entry=1 fired=1 pc=1 bits=c01c000000000000 remaining=200 step=1
```

Thus the listed fields agree at matching poll-entry budget across the four cases, subject to the debugger and resume qualifications above. Shell assertions in the probe and fixture independently checked expected values, not just the displayed rows. The commands reuse a previous runtime object rather than rebuilding it; the previous certification script and its documented limitations apply. Neither this evidence nor the debugger method resolves its remaining poll-count, closure, enabled-private-dispatch, artifact-binding, or GC-pointer gates.
