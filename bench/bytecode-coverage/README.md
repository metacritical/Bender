# Benchmark bytecode coverage

On macOS ARM64 and in Linux ARM64 and x86-64 containers, **all 90 VM mnemonics dispatched** in benchmark source code. On each platform a replay of 48 existing benchmark programs and variants reached 71 mnemonics. Two supplemental programs contributed the other 19. Together they run nine additional microbenchmarks; their output at the qualification size matched independent Common Lisp implementations compiled by SBCL. There was a named-function witness for each mnemonic and the profiler reported zero dropped events. The x86-64 container ran on an ARM64 host; these are correctness observations, not native hardware timings. IA-32 has no qualification in this audit.

Five programs suffice for a stronger check: k-nucleotide, the Lisp panel, OpenSimplex and the two supplements. On the exact same inputs, SBCL agreed with Bender in all five. Counting only named workload kernels in these paired runs still reaches **90/90**, without startup or harness code. `paired/witnesses.tsv` records one positive dispatch witness per mnemonic and locates its workload’s SBCL disassembly; `paired/witnesses.json` contains the machine-readable site records. The listings cover 36 compiled SBCL functions. The panel comparator checks both checksums and ignores only elapsed time. OpenSimplex uses its published absolute tolerance of `0.0001`.

For example, a canceled request took `cncl` in `rt-exchange`, a signaled error took `prop` in `rt-relay`, and a cyclic difference calculation used `movf` to store its previous sample in slot 256. The `noop` workload has a separate control running the same recurrence without the extra dispatch.

That result measures *reached instructions*. It does not establish that SBCL uses the same instructions, that every operand, branch, or recovery path was covered, or that Bender’s direct backend lowered all 90. For example, the SBCL fiber workload implements the same request/reply protocol using continuations. Its checksum checks that protocol; it says nothing about the relative cost of VM fiber operations.

## Reproduce the 90-mnemonic gate

From the Bender checkout, with Python 3.9+, Clang, Make and native SBCL on `PATH`:

```sh
evidence=$(mktemp -d "${TMPDIR:-/tmp}/bender-bytecode.XXXXXXXX")
mkdir "$evidence/site-src"
git archive HEAD | tar -x -C "$evidence/site-src"
make -C "$evidence/site-src" clean
make -C "$evidence/site-src" -j4 CC=clang NATIVE_EXECUTORS=0 \
  CFLAGS='-O2 -DBENDER_TTFX_SITE_PROFILE' build/bender
make bench-bytecode-coverage SITE_VM="$evidence/site-src/build/bender" \
  OUT="$evidence/qualification"
```

The diagnostic interpreter runs with JIT disabled. [`replay-plan.py`](replay-plan.py) specifies the inputs; the probe counts original VM PCs only when the definition’s source matches the benchmark file. `coverage.json` separates existing and incremental coverage and gives the source, definition hash, original PC, and positive count for each mnemonic. Adjacent directories contain the raw VM logs, stdout and SBCL disassembly. The gate checks all planned processes, supplemental results, named witnesses, and dropped events. Rerunning `dispatch.py report` reconstructs the reported counts from the raw logs against the current source digests.

If a regular native-executor build is available at `build/bender`, add `AOT_VM="$PWD/build/bender"` to the last Make command to check the two supplemental programs as production images too (C on all supported hosts, direct on ARM64).

## Discover and compare the wider corpus

The opcode replay is smaller than the full catalog. Use [`catalog.py`](catalog.py) to inventory workload rows, source files (including archives and fragments), and Make targets. A row with no local Bender implementation stays in the catalog. Source-file counts and case counts are different: several workloads share a file, and one base workload can have multiple implementation variants.

The macOS ARM64 capture against runtime `049b1b221` produced these separate results:

| Question | Observation |
|---|---|
| What was present in original static bytecode? | 3,194 definitions, 41,525 instruction words, 78 mnemonics across 188 source files. 139 files captured without a reported error or skipped initializer; 49 partial captures are retained. |
| Do the generated function peers return the same values? | 102 definitions matched on all 537 selected inputs. Other definitions were refused or lacked a usable comparison. Top-level forms count as definitions. |
| How much direct machine code linked? | Both AOT build modes linked 164 of 188 sources. 17 ARM64 object bodies from 11 sources matched the bytes in their linked executable. An image built with `--backend direct` can use C or VM fallback throughout. |
| Which direct bodies were observed executing here? | LLDB stopped in `reduction`, `midpoint` and `swap`. The larger link census did not execute its images. |

```sh
python3 -B bench/bytecode-coverage/catalog.py --out "$evidence/catalog.json"
python3 -B bench/bytecode-coverage/benchmarks.py --catalog "$evidence/catalog.json" \
  --out "$evidence/bytecode" --bender "$PWD/build/bender"
python3 -B bench/bytecode-coverage/peers.py "$evidence/bytecode" --out "$evidence/peers"
```

`benchmarks.py` uses the ordinary compiler, records declaration replay and skipped top-level effects, and retains partial captures. `peers.py` compares supported closed definitions on a bounded input domain; admission or matching a few results is not a proof about all possible calls. Application-level peers have separate runners and oracles. `linked.py` records C and direct production-build results; seeing a linked ARM64 body does not by itself show that a call entered it. Generated artifacts and source provenance belong in private evidence directories.

| Comparison | Runner | Result to inspect |
|---|---|---|
| Warm and extended workloads | `standard.py --out DIR` | `results.json`: input sizes, libraries, declared tolerances, RNG differences, per-mode refusals |
| Common-input variants for parsing, matrix statistics and multiplication | `common-inputs.py --out DIR` | `results.json`: three fixtures per workload, shared inputs, numerical results and explicit adaptations; stock RNG and timing remain separate |
| Applications, panels and loops on macOS ARM64 | `applications.py --out DIR` | `coverage.json`, `functions.tsv`: which symbols were linked, sampled or reached under the debugger |
| Imported and generated workload rows | `imported.py --out DIR` | `report.json`: source availability, port identity, stdout and listed code |
| Startup and threaded program images | `thread-work.py --direct --out DIR` | `results.json`: expected and observed outputs for all worker counts |
| Study kernels and rounding probes | `study.py --out DIR` | `summary.json`: observed values, binary64 checks and SBCL listings |
| Joined catalog and mnemonic evidence | `results.py EVIDENCE --coverage FILE --out FILE` | One record per catalog row; one entry per mnemonic with original PCs, peer status and a dispatch witness |

Run each Python command with `python3 -B bench/bytecode-coverage/<runner>`; consult `--help` for platform, input, and tool overrides. Source discovery and comparison need a regular Bender build in `build/`. The instrumented interpreter is only needed for dynamic opcode counts.

The audit and supplemental workloads were AI-authored by OpenAI GPT-6.2 Astra under Pankaj Doharey’s direction for Bender, a language developed from Janet. No timings from the coverage run are production benchmark results.

### Numeric comparisons

These peers and capture extensions are AI-authored by OpenAI GPT-6.3 Astra under Pankaj Doharey's direction. On Apple Silicon, follow the [clean native build instructions](../aot-loops/README.md#experimental-direct-arm64-optimizations), then use a fresh private directory:

```sh
make bench-bytecode-numeric ARGS="--out $HOME/bender-numeric"
python3 -B bench/bytecode-coverage/numeric.py --out "$HOME/bender-numeric" --time-grid
```

Compare the 255-step grid, the 100-million-step integer recurrence and the fixed, indexed and nested layouts. The latter two reuse the fixed layout's batch driver. The SBCL and Clang recurrence peers use integers; the layout peers use binary64 arrays. Check the checksum or result bits, inspect `bytecode.tsv`, `sbcl.log` and `clang.log`, then check object/image instruction words and LLDB entry for each emitted direct body. The separate timing command requires a smaller, entered grid body. It alternates whole processes at `n=400` for two warm-up pairs and 24 measured pairs.

`peer-tests.py` includes straight-line keyword reads with numeric field inputs. `results.py` accepts `--listings FILE.tsv` to verify and index the original standard and imported listings alongside unmatched catalog rows. For the build-only census, use `linked.py --catalog FILE --out DIR --math` and repeat with `--verify`; add `--double` to both commands for the doubling experiment. The census requests machine selection in both backends. Inspect application-level production C results separately.

For zero-argument functions consisting solely of `retn` with one reserved slot, `peer-oracle.ben` uses a compiler-built nil return. The assembler cannot derive the reserved slot from this instruction. The check still requires identical words, decoded instructions, frame size, arity and constants. Preserve previous failures by rerunning `peers.py` in a fresh directory and passing that directory to `results.py --peers DIR --coverage FILE`.

### Historical matrix contexts

Run `python3 -B bench/bytecode-coverage/matrix-context.py --out "$HOME/bender-matrix-context"` with the clean native build, `patch` and local Git history containing `786569ef443e4755adf7c61cf314dba36c5d49e2`. The current micro suite has different matrix helpers. This AI-authored runner (OpenAI GPT-6.3 Astra) verifies the original scalar and row-offset source hashes, uses the existing driver generators and records the timer's expected-result substitution. The generated definitions and `fragment.jsonl` subsets are separate from the tracked source census. A successful compilation can still have `partial` status: the sandbox continues to block file output, native modules and scheduling initializers. These listings establish neither runtime correctness nor equivalence to the current matrix implementation.

### N-body receiver guards

With the same Apple Silicon prerequisites, run `make bench-bytecode-nbody ARGS="--out $HOME/bender-nbody"` in a clean native build. This AI-authored check (OpenAI GPT-6.3 Astra) compares all three extended Bender layouts on the VM, production C and direct builds with two C ports and stock optimized SBCL. It checks printed energies at 0, 1, 17, 1,000 and 10,000 steps. The ports differ in units or rounding order. The check does not establish bitwise equality of intermediate positions or velocities.

The private call ABI's numeric prefix scan applies to fixed array receivers. Record strips keep their record guards and existing bounds checks. Every protected PC requires a covering entry guard for its receiver; an unsupported writer or changing data pointer prevents the entry alias proof. Run `make test-native-record` for linked record execution checks.

`make bench-bytecode-variants ARGS="--out $HOME/bender-variants"` covers the extended suite's idiomatic and record variants at the manifest check sizes. It reuses one SBCL listing per workload, selecting the serial reader branch for threaded ports. It records each variant's bytecode, VM output, linked C and direct images, checks against the reviewed oracle, and byte equality to SBCL separately. These variants overlap the N-body comparison. Count each source once.

### Record, table, array and closure comparisons

`make bench-bytecode-layouts ARGS="--out $HOME/bender-layouts"` requires the
same Apple Silicon setup and a fresh external directory. It records the
original tree, Vec3 and closure-load bytecode, optimized SBCL disassembly
(including the closure body) and the linked Bender code. Four tree depths
and six update counts cover each layout. Four closure inputs test two
instances of one definition with different captures. The AI-authored
runner and peers (OpenAI GPT-6.3 Astra) compare node counts, checksums
and final positions at the Bender program's 12 significant digits.
These checks do not establish intermediate bit equality, native entry
or timing. SBCL uses structures, generic vectors and EQ hash tables.

### Measuring call and array transactions

On Apple Silicon with Apple Clang, LLDB, Python 3 and native SBCL, run
these steps from a clean checkout. Choose a fresh external directory.

```sh
export BENDER_NO_PROFILE=1
make clean
make CC=clang NATIVE_EXECUTORS=1 build/bender build/libbender.a build/libbender-vm.a build/bender.h
build/bender -v
make CC=clang NATIVE_EXECUTORS=1 test-wpo-state test-wpo-retain-i32
make CC=clang NATIVE_EXECUTORS=1 bench-bytecode-transactions ARGS="--out $HOME/bender-transactions"
```

The AI-authored runner (OpenAI GPT-6.3 Astra) records the original
bytecode and optimized SBCL assembly before building each set. It checks
the actual linked arithmetic or retained helper in LLDB, outside the
timing runs. When Clang duplicates FASTA's arithmetic, the probe sets
breakpoints at every matching instruction in the selected function.
`linked.candidates` records those offsets; `linked.offsets` records the
observed stop for each operation. A missing or unconfirmed stop aborts
the run. The generated C builds use production WPO with PGO, JIT and
incremental reuse off. It verifies forced recovery at small sizes and
checks every full process against reference output, including warmups.
Each order runs once per input (six for FASTA and 24 for Fannkuch); compare `median_ms` within
one input and session in `results.json`.

For FASTA (700000 and 360001), `prefix` disables `STATE_U32` and its
dependent passes; `pair` disables only `STATE_REPEAT`. For Fannkuch (10
and 9), `plain` disables forwarding, retention and index propagation;
`retained` enables `I32_EXACT`, `I32_ENTRY`, `I32_FORWARD` and `I32_RETAIN`;
`bounds` also enables `I32_BOUNDS`. Those three controls disable packed
banks, rotation traces and lookahead. All names take the `BENDER_WPO_`
prefix. `production` uses the unmodified profile, including the same
startup policy as the controls.

To isolate the recurrence, run the last command again with
`ARGS="--carry --out $HOME/bender-carry"`. This runs only FASTA,
alternating `boxed` (`STATE_CARRY=0`) and `carried` for 12 rounds
per input with `STATE_COUNTERS=0` in both builds. To isolate the
caller counters, use `ARGS="--counters --out $HOME/bender-counters"`.
This compares `carried` against `production` with `STATE_CARRY=1`
in both. Both builds must execute the constant remainder and binary64
division in the linked batch helper.

### Captured numeric state

On Apple Silicon with Apple Clang, LLDB, SBCL and a native-executor build, run
`make bench-bytecode-captured ARGS="--out $HOME/bender-captured"` with a new
external directory. This AI-authored experiment (OpenAI GPT-6.3 Astra) compares
FASTA at N=700,000 under Clang C, optimized SBCL, VM and both production
backends with `BENDER_WPO_STATE_U32` off and on. This comparison sets
`BENDER_WPO_STATE_CALL=0` so that the generator remains separately
observable. It checks the exact output
digest after each process, including warmups. The 14 balanced blocks include
startup and file output. PGO and JIT are off. Inspect `results.json` alongside
`bytecode.tsv`, `sbcl.log` and each `hot.log`: the breakpoint at N=1,000 checks
which instruction ran in the C executor outside the timing runs. Selection
of `--backend direct` alone cannot demonstrate direct object execution.

Production requests the five generated-C passes below on both backend
selectors. Set a switch to `0` to disable it and its dependents. With
`--release --wpo`, enable them explicitly. `--no-wpo` disables all five.

`BENDER_WPO_STATE_LITERALS=1` adds guarded constants to
`BENDER_WPO_STATE_U32=1` with `BENDER_WPO_STATE=1`. For a numeric prefix
feeding remainder, read at most 256 instructions of its lexical parent
up to the closure constructor. Literal loads and copies can suggest
positive signed 32-bit constants. Exclude cells written in the prefix.
Only an exact match of the live binary64 bits at the first load permits
substitution. On a miss the VM resumes at that load with earlier effects
published. This exposes integer constant divisors to the C compiler;
floating-point division retains its original rounding. AI-authored by
OpenAI GPT-6.3 Astra.

From a clean native-executor build with Clang or GCC and Python 3,
`make NATIVE_EXECUTORS=1 test-wpo-state` checks the linked paths,
including changed captures, every seed, all resume PCs and forced VM
recovery. `make NATIVE_EXECUTORS=1 test-build-profiles` checks profile
overrides.
On Apple Silicon, add `--literals` to the `ARGS` above to compare dynamic
uint32 against guarded literal uint32 on both backend selectors. The
experiment checks the constant remainder in generated C, rejects linked
integer division in the generator and requires an LLDB hit on `msub`.

`BENDER_WPO_STATE_CALL=1` with `STATE=1`, `STATE_U32=1` and `UNBOXED=1`
(all names prefixed by `BENDER_WPO_`) attempts a whole zero-argument
call in unpartitioned generated C. A complete CFG decode must show
straight-line unsigned loads, copies, checked addition, multiplication
or remainder, one numeric store and a return with optional final division.
The live callee, capture owner, frame room, GC pressure, observers and
poll budget are checked on each call. All arithmetic before the last
guard is integer-only. A refused call takes the original call path with
no changed cells. Success consumes one poll, stores the pending value
and returns the exact result. The ordinary captured executor is still
available for resumed calls. This does not inline a suspended frame.
Per-definition telemetry keeps the original calls. `BENDER_NATIVE_S1A=0`
disables this inliner at compilation or execution; `BENDER_NATIVE_S1B=0`
similarly disables the nested and repeated forms below.

`make NATIVE_EXECUTORS=1 test-wpo-state` includes linked call tests on
binary64 ARM64 and x86-64 macOS/Linux hosts with a default native
runtime. The test counts real commits separately from output checks,
tests observer and interrupt refusal, and checks a post-store failure
against the interpreter. `STATE_LITERALS=0` keeps dynamic operands while
allowing the remaining optimizations.
AI-authored by OpenAI GPT-6.3 Astra.

`BENDER_WPO_STATE_CHAIN=1` additionally attempts a two-argument
read-only consumer whose first operation calls the captured producer.
The consumer may compare numeric array elements, update integer indices,
branch and return an indexed string byte. A complete CFG proof checks
reaching definitions, push/tail pairing and primitive identities. Both
frames must fit. The limit is 64 instructions, 32 slots, 4,096 elements
and 128 backedges. Both calls, all taken backedges, primitive calls and
the indexed tail consume polls. Failure restores FP status and leaves
the argument stack and producer cell untouched for normal execution.
`test-wpo-state` also exercises this path. AI-authored by OpenAI
GPT-6.3 Astra.

`BENDER_WPO_STATE_REPEAT=1` with `STATE_CHAIN` and native telemetry off
can combine the calls with an immediate `buffer/push-byte` and a single
scalar path back to the same call. The caller and producer must use
the same live storage. Only available space in an owned buffer is used.
Up to 64 bytes, a private frame and one captured cell are staged before
the poll check. A failure restores FP status and falls through to the
original single-call site. Success publishes every frame slot and
resumes at the first unexecuted PC. The checks in `test-wpo-state`
require actual batches and compare forced recovery with the VM. They
also verify live and dead slots, the exact error PC after a late failed
lookup, the 128-backedge limit and every poll budget for a short loop.
AI-authored by OpenAI GPT-6.3 Astra.

`BENDER_WPO_STATE_CARRY=1` is enabled in production generated C and
requires `STATE_REPEAT`. A producer that reads its own single stored cell can
decode that cell and guard other captures once per batch. The compiler
bounds every successful store starting from an arbitrary uint32, guards
the initial input against that bound and verifies that one more step
preserves it. Addition and multiplication keep their overflow guards
unless the bounds prove the result fits. A dynamic divisor still needs
a zero check. The consumer sees the original binary64 quotient. A
failed step discards the private integer and all bytes. Only the final
successful commit boxes and writes the integer.

Production also enables `BENDER_WPO_STATE_COUNTERS=1`. Each guarded
unit counter must be an exact uint32 with room for 63 increments.
Counters are restored separately on exits between increments.
`BENDER_WPO_STATE_INPUT=1` is an independent experiment for short,
read-only inputs. It checks up to 32 elements at batch entry.

Run `make CC=clang NATIVE_EXECUTORS=1 test-wpo-state` on a clean native
build. The linked test runs every one of 139,968 starting residues for
three steps, with and without literal substitution. It also checks
rollback after a second-step overflow and a failed consumer lookup.
AI-authored by OpenAI GPT-6.3 Astra.

### Retained integer arrays

`BENDER_WPO_I32_RETAIN=1` is requested by production on macOS ARM64
and available by explicit selection elsewhere. It
requires `UNBOXED`, `I32_WRITERS` or a matching shared writer, and
`I32_FORWARD`, `I32_ENTRY` and `I32_EXACT` (all prefixed by `BENDER_WPO_`).
Use a native executor build without telemetry or retirement hooks.
`--no-wpo` switches the entire chain off.

At the original two-argument push the caller can keep a decoded source
and two destination banks across repeated calls. Only a proven complete
overwrite can use the inactive bank. On success, the caller charges the
polls, switches banks and updates the original frame slots. On failure,
the previous bank is still valid. Up to six disjoint arrays of 1–128
elements and 4,096 caller backedges are allowed. Unknown calls, exits
and refused guards publish dirty state before resuming at the first
unexecuted instruction. Allocation, callbacks and VM suspension all
end the borrow. Only exact int32 values can enter a bank; negative zero
and fractional values use the regular path.

With `BENDER_WPO_I32_BOUNDS=1`, eligible caller indices also keep an
int32 copy. A path from entry to a read before initialization requires
an exact live-value guard. Only integer loads, reads from the banks and
checked immediate updates can maintain the copy. The boxed frame stays
current at each instruction. Overflow resumes before the failed update.
An integer temporary may also feed a single adjacent subscript or store
when there is no other incoming edge. At each exit the runtime accounts
for completed writer calls. An unproven storage separation returns to
the original push before either writer can touch the destination. A
direct re-entry at the call itself leaves that call to the VM.

In a retained caller, `I32_BOUNDS` can also guard an ascending interval
once before a loop. A unique entry, a strict `i < end` test, an unchanged
limit and a single unit step must dominate the relevant accesses. For
`a[i]` the exclusive endpoint can equal the array length. For `a[i+1]`
it must be strictly smaller. An empty interval needs no bounds check.
If a guard fails, publish earlier changes and resume at the comparison.
Poll positions and boxed slots stay current, including on the backedge.
This refinement requires all retained-array
prerequisites. AI-authored by OpenAI GPT-6.3 Astra.

With the same switches, a store can reuse a saved int32 value across
branches and loops. Every path to that store must get the value from
the same read of the decoded source or the active destination bank.
For example, after `(def old (src i))` and `(put src i 71)`, a later
`(put dst j old)` still needs the original value. A different definition
on any path, or entry from a repeated writer without a fresh read,
prevents reuse. Each read still updates the boxed slot, so an interrupt
can discard the temporary and resume in the VM. The linked tests cover
both banks, changes to the loaded cell and GC during suspension.
AI-authored by OpenAI GPT-6.3 Astra.

Two extra cases use the same bounds proof. A straight-line
`(put counts k (- (counts k) 1))` followed by a reload and immediate
comparison can reserve the two read polls together. The live index
must be exact, the boxed array separate from both retained banks, and
the immediate addition or subtraction must fit int32. A checked ascending
loop copying `a[i+1]` to `b[i]` can reserve one read and one backedge
per element. This works in place because the next source element is
still untouched. The generated code restores the last index and value
temporaries and executes the original exit test. If either reservation
fails, the individual instructions still run up to the next required
poll. AI-authored by OpenAI GPT-6.3 Astra.

When the update proof succeeds, a retained caller can copy up to 64
frame slots and decode one extra counter array (up to 128 cells). Any
cell outside the exact int32 domain keeps that array boxed. The caller
checks a constant `not` binding at entry only when its load is the sole
predecessor. After a successful writer it can reserve 64 caller polls
if more than 64 remain or the quantum is disabled. The writer keeps its
own checks. A batch crossing the window must fit together with every
unpaid poll. Before writer reentry or VM recovery, charge just the work
done. All exits restore the frame and publish completed array changes.
Use the linked target below for quantum boundaries, partial shifts and
mutation during suspension. AI-authored by OpenAI GPT-6.3 Astra.

The retained caller borrows the current thread's poll addresses once
when the inline poll view is supported. Each reservation still reads the
live interrupt flag and quantum, and each debit updates the live balance.
A rejected borrow returns to the original `PUSH2` with no effects.
When compiling the generated C, `BENDER_RETAIN_CACHED_POLLS` restores
the per-operation lookup; `BENDER_RETAIN_NO_WINDOW` disables only the
64-poll reservation. AI-authored by OpenAI GPT-6.3 Astra.

An ARM64 Clang refinement of the same experiment keeps up to 16 byte
values in one NEON register. It requires a complete, unchanged copy
followed by one or more verified interval reversals. Both endpoints
can vary; only the two unit-step inductions may carry state through a
swap loop. Each exchange costs one latch and one poll per callable
read. The enclosing function keeps its original control flow, 128-latch
limit and final reservation. Wider values and larger arrays use the
scalar writer. Define `BENDER_RETAIN_SCALAR` when compiling the generated
C to disable this refinement. `make CC=clang NATIVE_EXECUTORS=1
test-wpo-retain-i32` compares 344,115 interval, bounds and poll cases
with scalar swaps in each mode, including every insufficient budget and
both choices of inactive bank. `build/bender --no-jit
test/suite-wpo-induction-bounds.ben` checks that all four accesses
are proved on the actual entry edge and rejects an extra loop-carried
value, a later write or an unsupported indexed read. AI-authored by
OpenAI GPT-6.3 Astra.

For an interval whose high endpoint comes from an immediate destination
read, the packed writer can duplicate the original byte directly from
its NEON register. Every incoming path must prove the same unchanged
lane. Mixed lanes, arithmetic and stale reads keep the scalar endpoint.
Define `BENDER_RETAIN_SCALAR_ENDPOINT` while compiling the generated C
to control this one choice. `test-wpo-retain-i32` also compares 344,115
cases in each endpoint mode, using lane 1 with variable lower bounds.
AI-authored by OpenAI GPT-6.3 Astra.

`BENDER_WPO_I32_PACKED_BANKS=1` additionally keeps a short source and the
last successful destination in two NEON vectors between calls. Enable
the retained caller and `BENDER_WPO_I32_BOUNDS=1` first. The caller
must leave the destination alone and access the source only through
proven rotations: save `src[L]`, copy `src[i+1]` to `src[i]` while
`i < H`, and put the saved byte at `H`. `L` is a constant lane; `H` can
vary. The source must have at most 16 cells, each an integer from 0
through 255. An empty or refused rotation expands both vectors into
the ordinary integer banks and continues there. A refused writer keeps
the last successful destination. On macOS ARM64, production also
requests [composed rotations and writer lookahead](../../docs/internals/specialization-progress.md#composed-rotations-in-retained-callers).
Use `BENDER_WPO_I32_PACKED_BANKS=0` to retain only the scalar banks.
AI-authored by OpenAI GPT-6.3 Astra.

With packed banks enabled, `BENDER_WPO_I32_REVERSE_RUNS=1` groups
reversals whose stopping condition compares an unchanged lane number's
contents to the lower endpoint. After the first terminal value, every
additional reversal in that group is the identity and costs no polls.
On little-endian ARM64 macOS or Linux with Clang and Python 3, run
`make CC=clang NATIVE_EXECUTORS=1 test-wpo-packed-runs` after a clean
native build. The test uses a scalar oracle, two different lower bounds,
all four group widths and a disabled control. AI-authored by OpenAI GPT-6.3 Astra.

On ARM64 or x86-64 macOS/Linux, `make NATIVE_EXECUTORS=1 test-wpo-retain-i32`
checks the caller graph, actual commits, alias and width refusals and
late overflow. The linked test limits the poll budget, checks all slots
before replay, then compares the resumed result and both arrays with
a fresh VM run. GC and scheduler probes require real commits. Linking
the same generated source against a full-barrier runtime must yield
zero commits. This experiment and its tests are AI-authored by OpenAI
GPT-6.3 Astra.

### FASTA source comparison

On macOS ARM64 with Apple Clang, LLDB, Python 3 and SBCL, start from a
clean native-executor build of the current revision. Use a fresh private
directory outside the checkout:

```sh
make CC=clang NATIVE_EXECUTORS=1 bench-bytecode-fasta ARGS="--out $HOME/bender-fasta"
```

The AI-authored runner (OpenAI GPT-6.3 Astra) compares Clang, both SBCL
ports and both Bender sources on VM, production C and direct mode.
It sets `BENDER_WPO_STATE_U32=0` to preserve the historical floating-point
generator and its instruction probes. Use `bench-bytecode-transactions`
above for the current defaults.
It also replays the C compiler command on a private copy of the buffered
variant's generated C with the search loop's speculation flag initially
off. This diagnostic control isolates choosing the generic loop up front.
Exclude it from compiler rankings. The runner expects this revision's
Apple ARM64 instruction and symbol shapes; inspect any mismatch before
using it with another compiler.

All ten configurations must match the independent oracle at 16 sizes
before timing. The ten balanced blocks time whole processes at N=700,000
including file output, with JIT and PGO disabled. Hash checks, work
profiles with loop counters, and LLDB stops run outside the timings.
Compare `buffered/bytecode.tsv`, `buffered/c-linked.log`, `clang.log` and
the inlined `FASTA-WRITE-RANDOM` in `sbcl-best.log`. Inspect the direct
build's admission log and `direct_bodies` before attributing execution
to an ARM64 object. Compare `original/` and `buffered/` as two source
implementations; their timing difference includes buffer and call costs.

### Nonnegative integer loop ranges

`BENDER_WPO_NONNEGATIVE_RANGES=1` tries a nonnegative interval first when widening loop header facts for generated C. If a positive initial interval expands to include zero, a nonnegative product followed by a positive-divisor remainder can stay in integer registers. Every incoming edge must sustain the range. Negative inputs, a possible negative zero, or an unsupported product still require the signed, floating-point or generic paths. The generated entry guards check live values, including resumed entries. This opt-in change also applies when a direct build uses the generated-C executor.

`BENDER_WPO_UNSIGNED_REM=1` lets the C compiler use unsigned reduction for a proven nonnegative dividend and a positive constant divisor. The divisor guard, negative-zero handling, and fallback paths remain in place. Both switches are experimental and disabled by `--no-wpo`.

With the same Apple Silicon prerequisites, run `make bench-bytecode-recurrence ARGS="--out $HOME/bender-recurrence"`. This AI-authored experiment (OpenAI GPT-6.3 Astra) runs the original CPU recurrence for 100 million iterations. It verifies the final value on every run and uses LLDB outside timing to check Apple Clang's `sdiv` (default), `smulh` (ranges) and `umulh` (both switches) in the executing C strip. The instruction check is compiler-specific. Eighteen balanced blocks measure whole-process time, including SBCL startup. JIT and PGO are disabled. Run `BENDER_WPO_NONNEGATIVE_RANGES=1 BENDER_WPO_UNSIGNED_REM=1 make test-native-int-ranges` for the linked differential and fallback checks.
