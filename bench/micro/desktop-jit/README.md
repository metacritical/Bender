# Desktop JIT: offline parity and isolated leaf execution

AI-authored fixtures under user direction. This is a companion to the
[desktop execution plan](../../../docs/internals/desktop-jit-execution-plan.md),
not a user-facing JIT launcher. The offline adapter uses the same executor
emitter as AOT. The opt-in leaf probe compiles a trusted unit before its
execution subprocess starts, then loads and preregisters its descriptor in
that fresh process before the leaf's **first invocation**. It does not
replace a descriptor, attach to a running or parked frame, use general
source input, overlap compilation with interpretation, or implement the
owner/job lifecycle. Pi is **only** compiled and linked offline.

Run on arm64 macOS with Python 3.9+, Apple Clang and a matching Make build:

```sh
make -j8 NATIVE_EXECUTORS=1
BENDER_JIT=clang python3 bench/micro/desktop-jit/check.py
```

The output directory under `build/` keeps the unmodified AOT `native.c`,
adapter executor/descriptor `body.c`, standalone `unit.c`, disassembly,
normalized machine-code listings for the leaf, admission reasons, and
`receipt.json`. The C comparison requires the
adapter's preamble and every byte through its descriptor to match the
actual AOT TU, not a second call to the adapter. Both arms use strict FP,
no profile, scalar strips on, PC0 cloning off, and S4 off (to omit an
unused AOT-only declaration). The leaf runs with the existing AOT leaf
threshold set to `0` to get the reference TU; no defaults are changed.

- **Leaf:** `((x + y) * (x + y)) - y + 3` returns `47` at `(2, 5)` in the
  interpreter, the AOT-linked and adapter-linked hosts, and the bundle
  host. The descriptor has five original words, six slots and mask `0x1f`.
  The bundle has one harness-private export, no unresolved symbols or
  constructors, and no second runtime. Its handle survives to process exit.
  The host evaluates only its embedded fixture (no imports or AOT image
  initialization), checks for an empty registry and binds only the virgin
  fixture definition after a full runtime match. The VM sees one native exit at
  `JOP_RETURN` per numeric call *after* native code executes four arithmetic
  operations; the VM still performs the return. Opt-out refuses loading;
  a missing bundle runs interpreted. Varargs, allocation, calls, captures,
  breakpoints and changed words are refused. The runtime match also rejects
  a breakpoint and a changed word, before preregistration is attempted.
- **Pi:** The isolated upstream definition returns `1.6448340718480652`
  in the interpreter, actual AOT-linked TU and standalone adapter-linked
  TU. One observed run matched 25,128 parks, hashing each original parked PC,
  remaining quantum, slot types and number bits. Both native arms performed
  50,609 scalar-strip charges totaling 4,974,874 credits. This witnesses
  the strip executing but does not check every store as an effect, or
  demonstrate loop handoff.

The leaf receipt reports Clang compile/link, `dlopen`/getter lookup,
verification/preregistration (including negative checks), first call, and
the warm calls separately. One unscored Apple Clang 21 run spent 89.08 ms
compiling/linking and 473.35 ms in `dlopen`/lookup. The first native call
took 9 µs; 100,000 warm calls took 15.28 ms loaded, 15.55 ms AOT-linked and
13.49 ms interpreted. These are single-process samples per arm, not a
speedup claim or startup-to-exit benchmark. Per-executor telemetry is off
for those leaf timings; the existing VM exit counter is the witness.
The pi replay is instrumented and intentionally untimed.
