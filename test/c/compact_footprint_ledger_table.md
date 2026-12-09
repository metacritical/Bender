# Pure allocation-outcome table model

This AI-authored, single-owner test component models integer allocation outcomes. It does not observe a process, call an allocator, install hooks, measure memory, or change Bender GC. Its three source files are outside production build lists and ordinary test selection.

Run the outcome table and separate pure admission model from the repository root:

```sh
make test-compact-ledger-models
# Optional on toolchains with both sanitizers:
make test-compact-ledger-models COMPACT_LEDGER_TEST_FLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'
```

The target uses `HOSTCC`, runs the host executables directly, and links each
driver separately against the test-only table. It forces assertions on after
custom flags and hides the Darwin observer declarations for these builds only.
It does not build Bender or link an observer. Do not request unsupported Apple
LeakSanitizer options.

The caller supplies a zero-initialized `CLT` in BSS or other valid storage. Only this API may mutate its links, indices and accounting fields; externally corrupted metadata, concurrent access and signal-handler access are outside the contract. The optional `clt_lookup` output must point to separate caller scratch, not alias the table. Read-only lookup remains available after a latched fault.

There are 65,536 slots, 131,072 buckets, a 64-link cap and 32 phase records. Bounds, identity uniqueness, byte/counter arithmetic and destination capacity are checked before mutation. A refusal preserves the entire model except its first-fault latch; subsequent mutations refuse. An in-place or moved realloc accounts `current − old + new`, without inventing allocator-internal overlap. Explicit separate allocations do overlap in the model. A full table can move an identity by reusing its old slot.

Inputs are qualified **outcomes**, not raw calls. A NULL result is an unsuccessful allocation/resize; a known old identity remains live on failed resize. A real wrapper must separately qualify platform behavior such as `realloc(p, 0)` and preserve allocator arguments, results and errno. Successful non-NULL zero-byte identities remain tracked. Overflowing calloc dimensions refuse even with a NULL outcome.

The unit checks directed transitions, collision/capacity boundaries, overflow, latching, canaries and 100,000 deterministic events against an independent direct-index reference model. Synthetic failures do not replace a real allocator. Future process hooks, caller-origin attribution, CRA current/peak reconciliation, OS-range accounting and a matched footprint comparison each require separate review and verification. No memory reduction or production benefit follows from these unit results.
