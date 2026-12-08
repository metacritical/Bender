# CRA-only requested-allocation observer

This AI-authored, opt-in Darwin test observer connects the qualified pure table to public allocator boundaries for the standalone compact-record arena (CRA). It is **not** Bender's collector, a public record API, a whole-process profiler, an OS/RSS ledger, or evidence of a production memory reduction. Nothing here is in production build lists or ordinary test selection.

## Qualified artifact and scope

The reviewed arm64 macOS artifact used a separate dylib with six typed allocation interpose tuples and direct libSystem forwards. Only main-executable `calloc` and `free` are admitted in this CRA arm. Other target allocation functions, foreign-thread or nested activity, excluded-origin free or realloc of a tracked key, overflow, table refusal and unexpected real OOM invalidate the epoch while forwarding the allocator operation unchanged.

The driver passes the SDK's linker-provided `&_mh_execute_header` and its own code address to the versioned private `cfa_arm_v2` control. The observer validates the executable's file-backed `__TEXT,__text` range before arming. It does not assume dyld image index zero is the executable. The private ABI is versioned so an old driver or dylib refuses missing controls instead of supplying incompatible arguments.

The earlier unanchored packet refused before `cra_open()`. A separate, never-arm diagnostic observed the inserted diagnostic dylib at index zero and the executable at index one. That observation explains why index ordering is not a valid prerequisite; it is not a captured image-order record from the earlier original packet. Both failed and diagnostic receipts were preserved.

## Verification and observed data

The exact anchored artifact passed eight fresh-process cases: empty, small, DAG, three staged-new OOM/retries, mark-work OOM/retry and vector overlap. The missing-insertion control refused with status 3. Positive runs required exit 0, empty stderr, complete exact rows and unchanged pinned inputs. Each case closed with zero tracked heap bytes/live blocks/faults and matching successful allocation/free counts.

| Checkpoint | Requested heap current | Requested heap peak |
|---|---:|---:|
| Dense 858-node DAG | 27,032 B | 28,056 B |
| Mark-work retry | 5,112 B | 9,464 B |
| Vector-growth retry | 8,632 B | 8,696 B |

The CRA descriptor/shared cost is 48 + 2 fixed bytes, added once. A close row's `total=50` is this fixed cost, not residual heap. The table's 2,097,472 bytes of BSS, other observer BSS of 40 bytes, oracle storage of 18,296 bytes and receipt storage of 2,528 bytes are separate instrumentation costs—not CRA data or RSS measurements. Page metadata is already inside each 4,096-byte backing request and is not added twice.

These are aggregate current, phase/run peak, live-block and allocation/free counts at admitted public allocator request boundaries. They are not per-pointer class reconciliation, allocator rounding/retention, OS mappings, physical commitment, RSS or all-process coverage. Do not compare the DAG directly to an earlier standalone test with a different root/mark-work schedule.

## Requalifying another build

A new linked artifact needs source and Mach-O review before active execution. Compile the unchanged CRA into the executable and the unchanged pure table into the separate observer dylib; never link the observer as a dependency of the driver. Use the three selective weak controls (`cfa_arm_v2`, `cfa_sample`, `cfa_phase`), not flat-namespace mode or `dlsym`. Preserve assertions, exact host layout, active-owner quiescence and the audited no-sibling-call/caller-return-address behavior.

Qualification must pin source, object, executable, dylib and runner hashes; inspect actual header/code arguments, allocator BL/stub/GOT provenance, typed pairs, and the owner-only guard in optimized code. Use a sanitized environment, exclusive raw receipts, an owned watchdog, explicit verdict checks unaffected by Python optimization, missing-insertion refusal first and fail-stop on any mismatch. Do not rerun or weaken a failing gate until its cause is established and a new packet is reviewed.

The pure admission-policy check needs no observer or insertion:

```sh
mkdir -p build/compact-footprint-alloc-ledger
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -UNDEBUG \
  test/c/compact_footprint_ledger_table.c test/c/test-compact-footprint-alloc-ledger-model.c \
  -o build/compact-footprint-alloc-ledger/policy-check
build/compact-footprint-alloc-ledger/policy-check
```

Ordinary Bender allocation identities, OS ranges/fixed VM state and a matched whole-footprint comparison remain separate, uncompleted gates. No public managed-record API or GC-policy change follows from this result.
