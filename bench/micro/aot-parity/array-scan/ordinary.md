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

`native-array-scan-types.jdn` also records the generator's type facts for
those same PCs, bound to the original words and operand slots. There is no
replacement instruction stream. Per-region facts include the live receiver,
finite pivot and exact-integer index guards; C takes its native-local types
from these facts. `:before` and `:after` describe the guarded execution
path. Unlisted slots are unknown. A loaded array element stays dynamic
and boxed until the finite-number guard at the comparison PC. The bounds
check and both original poll sites are explicit in the metadata. The
manifest itself is not a runtime input or a substitute for live guards.

The separate AI-authored ARM64 read-only prototype (`make NATIVE_EXECUTORS=1
test-native-array-scan-words`) verifies those same annotations before emitting
code. Its C wrapper checks one live affine range and reserves room for both
original poll debits per continuing iteration, in batches of at most 64.
If it cannot reserve room, it leaves the current PC and slots for the VM.
The leaf borrows the data only for the call, makes no calls or stores, and
returns a count, not a pointer or object. The wrapper publishes the exact
index, element, condition and resume PC before consuming the actual debits.
Tests compare 8,442 bounded state/credit cases and the full output vectors of
unchanged `qsort!` at six lengths. The breakpoint-based harness is not a new
production dispatch path.

An archive guard checks the live stack, observers and FP mode before acquiring
poll state. A strip keeps the array read and the backedge polls at their
original debits; on interrupt it publishes the exact slots and PC. Mixed or
out-of-range operands resume at the first operation still owed. Numeric
in-range PUTs use the ordinary write barrier and collection check; after a
collection, the VM resumes at the successor. No array storage pointer is
retained across a park or collection.

The intended hybrid boundary is one call per admitted batch: C owns the
guards, credits, and state publication; the body is either C or a verified
per-architecture leaf. If a whole batch is not safe, C or the VM handles the
remaining bytecode. In a JIT the leaf can be emitted directly as machine
words. In an AOT image the same body could be assembled at build time.
There is no call across the boundary per array element.

### Matched offline leaf comparison

The AI-authored timing harness changes only the call-free leaf. C and both
ARM64 variants use the same checked extent, credit reservation and writeback.
Full QSort runs the original function on 5,000 deterministic mixed-sign
numbers, including duplicates and negative zero; every output cell is
checked against the VM after every timed sort. The isolated scan follows
the original ascending QSort read path for 5,000 elements and checks its
exact state and 9,999 poll debits. Both exclude process startup, code mapping
and warm-up. Full-sort time includes the identical breakpoint handoff in
each arm; it is not production AOT timing.

| Case | Matched C median | Raw ARM64 median | Compact ARM64 median | Compact/C paired | Compact wins |
|---|---:|---:|---:|---:|---:|
| Full QSort | 3.454 ms | 3.444 ms | 3.448 ms | 0.978 | 11/18 |
| Isolated scan | 2.545 µs | 3.699 µs | 2.541 µs | 1.018 | 11/18 |

The compact form adopts the conditional comparison seen in Clang's output
and uses a fixed base with a signed index. It skips the floating comparison
on nonfinite boxes and never loads beyond the proved extent. The compact
medians are nearly identical to C, and the paired ratios favor different
arms on the two inputs. This is not a consistent replacement for C. No
default dispatch changes. The [timing receipt](raw-words-matched.json)
preserves every trial and verifies the complete output contract.

```sh
make NATIVE_EXECUTORS=1 test-native-array-scan-words
# Pass the artifact directory printed by the target.
python3 -B test/native-array-scan-words-screen.py /path/to/artifacts \
  build/scan-words-timing.json --compact
```

### C credit-window experiment

This AI-authored opt-in keeps C on both sides of the batch boundary. After
eight successful steps, it can reserve up to 64 more in-range iterations
instead of reading and updating the quantum counter at each poll.
It still samples the asynchronous interrupt flag at both original poll PCs.
It pays only the original successful debits, and falls back to the per-step
loop when there is not enough credit. No indexed store is changed.

On the ordinary AOT binaries, the [12-block comparison](c-credit-window-timing.json)
gave these results:

| Case | Default C median | C window median | Median paired window/default | Window wins |
|---|---:|---:|---:|---:|
| Full QSort | 1.458 ms | 1.492 ms | 1.031 | 2/12 |
| Long threshold scan | 26.0 µs | 16.75 µs | 0.623 | 12/12 |

All 144 differential cases and 1,857 park snapshots matched the VM,
including 64 observed window entries in the separate proof image. The
same differential also passed under ASan and UBSan.
The optimization pays for long scans but is not the fastest full sort,
so this does **not** change the default. To reproduce the experiment:

```sh
python3 -IB bench/micro/aot-parity/array-scan/integrated.py \
  build/credit-window --runtime "$PWD" --credit-window
```

The development switch is `BENDER_NATIVE_ARRAY_SCAN_C_BATCH=1` at AOT
emission. It applies to eligible scan shapes, not to a benchmark name.

### Known in-range overwrite

The array store fast path already proved the receiver is an array, the key
is an exact integer, and the index is in range, then called the general
`bender_put` only to re-dispatch through those same tests. It now performs
the array overwrite branch directly: the same data store, the same
`bender_gc_barrier_value`, the same PC and no-useval protocol, and the same
post-store collection check. Growth, other receivers, and invalid keys still
refuse before mutation and leave the original `JOP_PUT` to the VM.

The AI-authored [archive-only receipt](known-overwrite-timing.json) links the
same emitted C twice: the baseline `88063d28a` archive and the candidate
archive. Sixteen interleaved blocks per case:

| Case | Baseline median | Direct median | Paired candidate/baseline | Candidate wins |
|---|---:|---:|---:|---:|
| 40,000-element clip | 284.75 µs | 272.50 µs | 0.954 | 16/16 |
| Complete 5,000-element QSort | 1.495 ms | 1.445 ms | 0.964 | 13/16 |

Both lanes produced identical output vectors, and the dedicated differential
still matched the VM trace with 628 committed writes and 108 post-PUT
collection exits. The same proof passed under ASan and UBSan. This is a
general redundant-dispatch removal, so it becomes the default C store path.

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

### Cumulative historical suite screen

The [sealed ten-block receipt](ordinary-panel.json) compares the cumulative
Fibonacci-frame control with the same bytecode image plus array regions,
using one shared runtime. Values below are median warm kernel times in ms
(each process reports the minimum of five calls).

| Row | Cumulative stock | + regions | Julia |
|---|---:|---:|---:|
| Fibonacci | 0.202 | 0.202 | 0.0242 |
| Parse integers | 0.103 | 0.103 | 0.0425 |
| Mandelbrot | 0.1115 | 0.112 | 0.0402 |
| Quicksort | 2.3255 | 1.5885 | 0.2532 |
| Pi sum | 8.0775 | 8.104 | 4.2892 |
| Matrix statistics | 42.227 | 42.031 | 3.2045 |
| Matrix multiply | 13.698 | 13.5825 | 40.029 |
| Print to file | 5.9045 | 5.919 | 5.6712 |

Quicksort won 10/10 pairs; the seven other median paired ratios versus stock
were 0.991–1.005. Whole-process medians were 481.5 vs 474.1 ms. The Bender
output, print bytes, and DGEMM witnesses passed. This historical harness does
not certify equal full-output demand across languages. Quicksort still took
6.3× Julia's time. The comparable eight-row parity gate remains open.

```sh
python3 -B bench/micro/aot-parity/panel.py build/ordinary-eight --runtime "$PWD" \
    --julia julia --direct-print --normal-prep bench/micro/aot-parity/normal.py \
    --matrix-calls --mandel-register --fib-frame --array-regions --cycles 1
```
