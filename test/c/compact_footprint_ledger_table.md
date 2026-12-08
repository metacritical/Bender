# Pure allocation-outcome table model

This AI-authored, single-owner test component models integer allocation outcomes. It does not observe a process, call an allocator, install hooks, measure memory, or change Bender GC. Its three source files are outside production build lists and ordinary test selection.

Compile and run the synthetic model from the repository root:

```sh
mkdir -p build/compact-footprint-ledger-model
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -UNDEBUG \
  test/c/compact_footprint_ledger_table.c test/c/test-compact-footprint-ledger-table.c \
  -o build/compact-footprint-ledger-model/check
build/compact-footprint-ledger-model/check
```

For supported ASan/UBSan hosts, replace `-O2` with `-O1 -g` and add `-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`. Do not request unsupported Apple LeakSanitizer options. Assertions must remain enabled in the test driver.

The caller supplies a zero-initialized `CLT` in BSS or other valid storage. Only this API may mutate its links, indices and accounting fields; externally corrupted metadata, concurrent access and signal-handler access are outside the contract. The optional `clt_lookup` output must point to separate caller scratch, not alias the table. Read-only lookup remains available after a latched fault.

There are 65,536 slots, 131,072 buckets, a 64-link cap and 32 phase records. Bounds, identity uniqueness, byte/counter arithmetic and destination capacity are checked before mutation. A refusal preserves the entire model except its first-fault latch; subsequent mutations refuse. An in-place or moved realloc accounts `current − old + new`, without inventing allocator-internal overlap. Explicit separate allocations do overlap in the model. A full table can move an identity by reusing its old slot.

Inputs are qualified **outcomes**, not raw calls. A NULL result is an unsuccessful allocation/resize; a known old identity remains live on failed resize. A real wrapper must separately qualify platform behavior such as `realloc(p, 0)` and preserve allocator arguments, results and errno. Successful non-NULL zero-byte identities remain tracked. Overflowing calloc dimensions refuse even with a NULL outcome.

The unit checks directed transitions, collision/capacity boundaries, overflow, latching, canaries and 100,000 deterministic events against an independent direct-index reference model. Synthetic failures do not replace a real allocator. Future process hooks, caller-origin attribution, CRA current/peak reconciliation, OS-range accounting and a matched footprint comparison each require separate review and verification. No memory reduction or production benefit follows from these unit results.
