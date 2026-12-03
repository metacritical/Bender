# Ordinary native AOT: scans and conditional writes

The AI-authored compiler pass recognizes array loops in ordinary Bender source
on arm64 macOS. Build or install an executor-enabled runtime once; the regular
`--aot ... --native` driver links its static archive. The resulting binary
needs neither the compiler nor a JIT. The wider experimental executor tier is
not required. Set `BENDER_NATIVE_ARRAY_REGIONS=0` **at emission** for the
pre-pass compiler control, or `BENDER_NATIVE_ARRAY_CLIP=0` to omit just
clipping. Explicit `BENDER_NATIVE_EXECUTORS=0` suppresses both.

| Diagnostic, warm median | Stock native AOT | With regions | Paired wins |
|---|---:|---:|---:|
| Seeded quicksort, complete 5,000-element wrapper | 2.380 ms | 1.610 ms | 12/12 |
| Threshold, sentinel at element 4,999 | 36 µs | 27 µs | 12/12 |
| Clip 40,000 elements, ordinary telemetry | 388 µs | 291 µs | 8/8 |

Scan timings use ordinary linked binaries with the broader executor tier
enabled in both arms. Startup (load and exit) was 5.17 vs 5.12 ms; process
time for twelve full sorts was 34.25 vs 25.46 ms. The single offline builds
took 0.85 vs 0.95 s, both using the same unchanged archive. The historical
prototype's ~8.4 s **per-image runtime compilation step** no longer exists.
The [scan receipt](ordinary-diagnostic.json) separates those clocks. The
[clipping experiment](../array-clip/README.md) used the same sealed image
for both arms; its stock executor remained enabled.

### What executes

`native-array-regions.ben` selects a five-instruction read, comparison, branch,
unit increment/decrement, and backedge with distinct live slots. In quicksort,
two such strips share a partition executor. Its initial self-load, recursive
call and pushes remain VM operations. A region mask excludes the self-load
and the archive verifier rejects branches back to it. The normal structural
match and bytecode verifier still apply. Other eligible executors can use a
strip directly. `native-array-scans.jdn` records the function and selected PCs.

An archive guard checks the live stack, observers and FP mode before acquiring
poll state. A strip keeps the array read and the backedge polls at their
original debits; on interrupt it publishes the exact slots and PC. Mixed or
out-of-range operands resume at the first operation still owed. Numeric
in-range PUTs use the ordinary write barrier and collection check; after a
collection, the VM resumes at the successor. No array storage pointer is
retained across a park or collection.

### Reproduce

```sh
make -j4 NATIVE_EXECUTORS=1
d=bench/micro/aot-parity
python3 -IB "$d/array-scan/integrated.py" build/ordinary-scan
python3 -B "$d/array-clip/run.py" build/ordinary-clip --timing
python3 -B "$d/array-scan/sanitize.py" build/ordinary-scan build/ordinary-clip build/ordinary-asan
```

The scan gate checks both complete sort vectors, 90 VM cases, 1,549 parks,
and a queued peer that changes the answer while the scanner is parked.
The clipping gate checks 256 cases and 1,654 signal snapshots, with 628
observed writes and 108 post-PUT collection exits. The separate
[ASan/UBSan audit](ordinary-sanitizers.json) observed entries at all three
scan heads. For clipping, the only normalized text in the sanitizer comparison
is the address printed inside the VM's tuple type-error message.
