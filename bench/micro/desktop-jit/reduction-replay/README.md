# Desktop JIT reduction replay

This AI-authored correctness harness runs the normal VM on macOS/arm64. It
evaluates each fixed `(fn …)` fixture to obtain a live function, finishes an
interpreted warm call, and passes that function to the shared
`jit-executor-unit/emit` adapter at ID `1` with
`BENDER_NATIVE_SCALAR_STRIPS=1`. This tests the dynamic emitter and resulting
code, not the desktop CLI's source admission or an AOT capture.

```sh
make desktop-jit
python3 -I bench/micro/desktop-jit/reduction-replay/run.py
```

Replay installs the verified descriptor on a fresh copy of the function after
a completed warm call and before creating any replay fiber. The independently
compiled interpreter function remains unregistered. There is no in-flight
attachment or registry publication.

* **`dlopen`**: the emitted TU, unchanged apart from the production export
  envelope, compiled by the desktop child compiler. The replay host loads it
  with `dlopen`/`dlsym` and checks that the executor is in the loaded image.
* **`linked`**: the same emitted TU compiled into the replay host with a
  test-only witness for strip reservations, charges, and latch retirement.
  Both modes run quantum interrupts and pre-set `auto_suspend` (including
  re-polling a parked latch). The linked run additionally sets `auto_suspend`
  immediately after a strip charge to test the exhausted-credit poll and the
  generic fallback after a full strip. These last two cases are **not**
  pristine DSO tests.

Each `bender_continue` compares the signal, output bits, original bytecode PC
and word, every live stack-slot bit, and remaining budget. For the two
after-charge injections, the interpreter uses a quantum that reaches the same
unretired latch; the comparison explicitly accounts for the fact that
`auto_suspend` interrupts without decrementing that final credit. The linked
retirement census and the next genuine resume check that the latch was not
retired early. The runner also checks a zero-entry control: the verified DSO is
installed but VM dispatch is suppressed, and the host must reject the run even
though both outputs match.

The panel covers signed zero, positive/negative normal and subnormal seeds,
multiple budgets around the 128-credit strip width, the upper input bound,
guard fallback at `a = 0`, and a strip-to-generic transition when the
accumulator grows past `2^100`. The nonspecialized `(+ (* i i) z)` fixture must
execute native code but must not charge any strips.

`receipt.json` records the AI-authored run. A fresh run writes the receipt, the
exact emitted C, and both modes' raw JSONL traces under the printed
`build/reduction-replay-*` directory (or `--out`). In the recorded run, the
pristine DSO matched 29 returns and 55 interrupts; the linked replay matched
31 returns and 59 interrupts, including the two extra suspend cases. The
after-full-strip case retired exactly 128 strip latches, rejected the next
reservation, ran one generic divide, and parked on the original latch with 72
of 200 credits left.

This is not a timing measurement, whole-workload pi validation, or a proof of
all programs in the admitted syntax.
