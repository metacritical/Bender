# Standalone compact-record arena feasibility experiment

This AI-authored fixture is **not Bender's collector, a public record API, or a production build dependency**. It tests a private, single-threaded arena with explicit roots, two fixed schemas, generation-checked references and full tracing. No Bender values or VM roots cross its boundary. The caller must preserve the arena lifetime; this is not a security/capability API.

From the repository root on a supported C11 host:

```sh
mkdir -p build/compact-record-arena
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -DCRA_TESTING \
  test/c/compact_record_arena.c test/c/compact_record_arena_test.c \
  -o build/compact-record-arena/check
build/compact-record-arena/check
```

Omit `-DCRA_TESTING` for the ordinary API-only cases. To exercise the same fixture with supported sanitizers, use `-O1 -g -DCRA_TESTING -fsanitize=address,undefined -fno-omit-frame-pointer`. Apple LeakSanitizer is not supported on the qualified host; do not add `detect_leaks=1` there. The fixture requires active assertions and its checked host layout; it is not qualified as universal ISO C or a production-platform portability layer.

The logical-ID reachability oracle and targeted tests cover deep graphs, cycles, two schemas, weak clearing, stale references and allocation failures. A failed trace does not sweep or clear weak roots, but scratch capacity and diagnostic counters may change. The `CRA_TESTING` corruption hook adds malformed-edge cases; it is distinct from the private allocation-fault knob and is not part of the ordinary arena interface.

Each backing request is 4,096 bytes: 143 × 24-byte payload slots plus 664 bytes of metadata, including quarantine bits. The printed ledger counts explicit requested storage for arena state, descriptors/shared counter, directories, roots, weak slots, worklists and pages, including transient growth overlap. It excludes oracle storage, allocator overhead, OS commitment and RSS. Shared static costs are conservatively charged once per reported arena, not measured across simultaneous arenas.

Dense and sparse results must be read together. The verified fixture reported about 29.16 requested bytes/live record when dense, 58.73 at half occupancy, 119.13 at quarter occupancy and 4,169.67 with one survivor per page. These are **not** a reduction against a measured tuple/array baseline or a timing result. Public adoption still requires separate value/ABI, ordinary/native root, ownership/barrier, weak/scope and full-footprint integration review.
