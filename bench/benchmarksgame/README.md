# Benchmarks Game suite for Bender

AI-authored programs for the [Language Benchmarks Game][clbg] (CLBG),
written in Bender and implemented by an AI agent. Sizes, algorithms and output
formats follow the official single-threaded program descriptions; no
parallelism is used anywhere.

[clbg]: https://benchmarksgame-team.pages.debian.net/benchmarksgame/

## Integrated compiler comparisons

The [Stage 1 results](../../docs/benchmarks.md) use nine programs for the
production WPO and C comparison. The [Go ports](ports/go) cover
Mandelbrot, spectral norm, Fannkuch, binary trees and N-body. The separate
seven-runtime runner uses the same five inputs. See the
[reproduction guide](../results/stage1-688345da3/README.md) for exact
versions, flags, output checks and timing order.

## Julia cross-language arms

The nine Julia ports in `ports/julia/` are AI-authored translations of the
suite's existing algorithms, not copied Benchmarks Game submissions. They run
with `-t 1 --startup-file=no`, matching the single-threaded C and Rust ports;
no custom sysimage is used. The verified runtime was Homebrew Julia **1.13.4**
on Darwin arm64. The runner records the executable version and platform in its
manifest and prints the Julia version in its report.

`julia` measures whole-process wall time, including startup and JIT, comparable
to C, Rust, Node, and Bender native. `julia-warm` first runs the program once
in the same process with output discarded, then reopens its input and measures
an output-checked second invocation. This excludes initial JIT compilation,
comparable to SBCL's precompiled FASL kernel timing. The cross-language report
otherwise uses whole-process wall times, including for SBCL; the `julia-warm`
row is explicitly an in-process measurement and should not be mistaken for a
whole-process comparison.

Example output-check smoke (not a quiet-machine performance study):

```sh
python3 bench/benchmarksgame/compare-languages.py build /tmp/julia-smoke --arms julia,julia-warm
python3 bench/benchmarksgame/compare-languages.py measure /tmp/julia-smoke --arms julia,julia-warm --size small --pairs 1 --skip-quiet-check
```

## Programs

| Program | File | Small reference run | Performance run | Notes |
| --- | --- | --- | --- | --- |
| fasta | `fasta.ben` | `fasta.ben 1000` | `fasta.ben 700000` | Naive LCG, two weighted alphabets |
| binary-trees | `binary-trees.ben` | `binary-trees.ben 10` | `binary-trees.ben 16` | One allocation per node, leaf included |
| mandelbrot | `mandelbrot.ben` | `mandelbrot.ben 200` | `mandelbrot.ben 1600` | Binary PBM (P4) on stdout |
| reverse-complement | `revcomp.ben` | `revcomp.ben < input.fa` | FASTA 400000 | FASTA on stdin |
| k-nucleotide | `k-nucleotide.ben` | `k-nucleotide.ben < input.fa` | FASTA 400000 | Uses the built-in `table` |
| regex-redux | `regex-redux.ben` | `regex-redux.ben < input.fa` | FASTA 400000 | PEG rules in place of regex |
| n-body | `nbody.ben` | `nbody.ben 1000` | `nbody.ben 5000000` | Pre-existing, exit status fixed |
| spectral-norm | `spectralnorm.ben` | `spectralnorm.ben 100` | `spectralnorm.ben 5500` | Pre-existing, exit status fixed |
| fannkuch-redux | `fannkuch.ben` | `fannkuch.ben 7` | `fannkuch.ben 10` | Pre-existing, exit status fixed |

Use `expected/input.1000.fa` for correctness runs. For the performance
runs, `400000` is the FASTA size parameter. The three records together
contain 4,000,000 sequence characters. From the repository root, generate
the performance input and check its digest with
`python3 bench/benchmarksgame/game_fasta_reference.py input.fa`.
Choose a new path; the generator refuses to overwrite an existing file.

Run a program directly:

```sh
bender bench/benchmarksgame/fasta.ben 1000
bender bench/benchmarksgame/revcomp.ben < bench/benchmarksgame/expected/input.1000.fa
```

Every program exits 0 on success and writes its result to stdout.

## Running the suite

Correctness gate (fast, a few seconds):

```sh
make test-benchmarksgame
```

That target runs every program at its small reference size twice -- once from
source and once as a plain `--aot` image -- and requires exit status 0 and
output byte-identical to `expected/`. It is deliberately not part of
`make test`.

The AI-authored Mandelbrot PBM regression is a separate, untimed check:

```sh
make test-mandelbrot-pbm
# Optional: repeat with native AOT images (requires native executors).
make test-mandelbrot-pbm NATIVE_EXECUTORS=1 PBM_AOT_FLAGS=--native
```

It uses the checkout's Bender build, Python 3, and the checked-in 200-pixel
oracle. It checks all widths 1–96 plus 127, 128, 129, and 200. A temporary copy
with only the buffer-capacity expression changed must match an independent
PBM reference in VM and AOT. The stock benchmark remains unchanged; its
fractional-capacity rejections are checked separately. No archived binaries,
prior benchmark receipts, or machine-specific worktrees are needed. See the
[qualification test migration checklist](../../docs/internals/qualification-test-migration.md)
for other checks that still need to be made runnable from a clone.

The AI-authored nbody alias regression compares stock and a pair-local
mass-cache variant against independent binary64 states for all 877 ways seven
ordinary array arguments can share storage. It doesn't modify the benchmark.

```sh
make test-nbody-alias
# Optional exact generated-site probe (requires ARM64 loop strip support):
make test-nbody-alias NATIVE_EXECUTORS=1 NBODY_AOT_FLAGS=--native NBODY_ROUTE_PROBE=1
```

`make test-game-nbody` checks stock printed energies against an independent,
AI-authored strict C reference and an uncontracted build of the local C port.
Add `GAME_NBODY_FULL=1` for 5,000,000 steps, `GAME_NBODY_PORTS=1` for all five
comparator entries, or `NATIVE_EXECUTORS=1 GAME_NBODY_AOT_FLAGS=--native` for
native AOT. The pair count is measured in the oracle only. Matching printed
energies does not establish bitwise cross-port state or enroll a new C arm.

The optional probe separately observes the last velocity and position store in
specialized strips and in an ordinary-native relink with strips compiled out.
It fails if an expected generated site or route changes, and neither counts
hidden VM stores nor measures elapsed time.

The AI-authored tree lifetime regression compares the stock benchmark with a
variant that constructs and reports the stretch tree in a separate frame:

```sh
make test-game-tree-lifetime
make test-game-tree-lifetime NATIVE_EXECUTORS=1 TREE_AOT_FLAGS=--native
```

Both check complete benchmark output against an independent tree-count formula,
anchored to the checked-in reference files. The lifetime witness checks only
weak-table entry count after collection and before constructing the long-lived
tree; it never reads the referent. The native mode also checks that the probe
preserves the main frame's emitted descriptor shape apart from two closure
selection operands. This tests reachability in the fixture, not actual bytes
freed or peak RSS.

Run `make test-game-receipts` to exercise the Game measurement writer and
strict six-arm, nine-row perf receipt reader on AI-authored synthetic data.
The replay starts no child processes, checks whole-block retry and warmup
exclusion, and deliberately rejects several malformed packets. The reader
reconciles the raw logs with separately supplied commands and oracles; it is
not a provenance seal, quiet-host attestation, or speed score.

`make test-game-window-seal` extends the synthetic replay to a single sealed
window. The read-only verifier checks the recorded exit seal, raw logs, sample
ordering and artifact hashes against independently supplied preparation. A seal
can establish consistency, not authenticate who produced it or prove the host
was quiet at every instant. Neither reader emits wins or qualifies replication.
`make test-game-window-pair` verifies that two synthetic sealed windows retain
separate samples and rejects duplicate elapsed matrices (even if only warmup
records vary), mismatched manifests, and overlapping or reversed sample bounds.
Real comparisons still require independently reviewed work and run conditions.
`make test-game-threshold-screen` checks the AI-authored advisory reporting
layer, using an exact percentile interval over all `6^6` paired resamples in
**each** window. It uses Bender/comparator ratios, a strict `<1` screen for
Julia and each SBCL variant, and a provisional `≤1.20` screen for C/Rust.
Excluded comparisons carry descriptive figures only. The exact calculation
is distinct from the historical sampled bootstrap, and even two favorable
screens do not enroll an executable, certify host independence, or award a win.

`python3 -B bench/benchmarksgame/game_work_policy.py` prints the AI-authored
source-level comparison policy for the reviewed local perf profile. It first
checks pinned source, recipe, and reference bytes; `make test-game-work-policy`
exercises the matrix and drift rejections. The 35 conditional logical-work
cells are not scores. The five regex pairs, C k-nucleotide, Julia immutable-leaf
tree, and three historical fused C FP pairs remain separate. A new compiler,
build, input, or source variant must be reviewed independently: matching this
inventory alone does not qualify a real measurement or settle any threshold.

`make test-game-fasta` runs the AI-authored FASTA oracle against the original
and [single-buffer variant](variants/fasta-buffered.ben) in VM and plain AOT.
It checks wrapping boundaries, the generator period, state transfer between
the two alphabets and exact output for both canonical sizes. Add
`NATIVE_EXECUTORS=1 GAME_FASTA_AOT_FLAGS=--native` to check native AOT packaging.
Add `FASTA_PORTS=1` to require C, Rust, cold Julia, SBCL and SBCL-best as well.
These use the checked-in source entries with no timing harness; `CC`, `RUSTC`,
`JULIA`, and `SBCL` may name the executables. To generate the pinned `N=400000` input independently, choose a new output path:

```sh
python3 -B bench/benchmarksgame/game_fasta_reference.py /path/to/new/input.400000.fa
```

The generator verifies the checked-in digest before writing and refuses to
replace an existing path. It does not prepare or authorize a timing run.

The AI-authored variant (OpenAI GPT-6.3 Astra) follows the layout of
`sbcl-best/fasta.lisp`: typed double thresholds, a local seed carried from
TWO into THREE, inlined generation and linear search, and one output buffer.
It generates the repeated fragment one byte at a time. At N=700,000 the
buffer holds 7,116,745 bytes. It requires the complete result to fit memory
and a signed 32-bit buffer length. `fasta.ben` remains the bounded-buffer
workload in existing comparisons. Keep their results separate.
See the [comparison procedure](../bytecode-coverage/README.md#fasta-source-comparison).

`make test-game-revcomp` checks Bender against an AI-authored byte oracle
at both canonical sizes and across mixed-case IUPAC and wrap boundaries. The
large input is regenerated and digest-checked in memory. Three malformed-input
observations are checked separately, not treated as common parser semantics.
Add `NATIVE_EXECUTORS=1 GAME_REVCOMP_AOT_FLAGS=--native` for native AOT, and
`REVCOMP_PORTS=1` to require the C, Rust, cold Julia and both SBCL source ports
(`CC`, `RUSTC`, `JULIA`, `SBCL` may name their executables). No timings are collected.

`make test-game-regex-redux` verifies the stock overlapping counts and a
separate AI-authored greedy-count variant against independent oracles. It checks
both canonical outputs, all nine overlap discriminators, dense matches, and
substitution stages across line and header boundaries. Add
`NATIVE_EXECUTORS=1 GAME_REGEX_AOT_FLAGS=--native` for native packaging or
`REGEX_REDUX_PORTS=1` to require C, Rust, cold Julia and both SBCL source ports.
Canonical bytes agree, but the stock overlap difference remains an exclusion
from matched-work scoring; no variant is substituted into the timing packet.

`make test-game-knucleotide` verifies complete overlapping-window histograms
at seven widths with two independent oracles. A separate AI-authored Bender
probe checks every post-loop bucket, while untouched source and AOT programs
check exact canonical and mixed-case tie/wrap output. Add
`NATIVE_EXECUTORS=1 GAME_KNUCLEOTIDE_AOT_FLAGS=--native` for native packaging or
`KNUCLEOTIDE_PORTS=1` for all five comparator entries. Comparator checks cover
stdout, not their internal tables. The stock C source uses its own table and
remains outside the matched-work rule; none of these checks is timed.

`make test-game-fannkuch` checks exact stock output for `N=1–8` and `N=10`
against an AI-authored factoradic permutation oracle. A separate bounded
Bender probe verifies each permutation and flip count at `N=1–7`. The
full-size flip and swap totals are oracle work counts, not runtime counters.
Add `NATIVE_EXECUTORS=1 GAME_FANNKUCH_AOT_FLAGS=--native` for native packaging
or `FANNKUCH_PORTS=1` to require all five comparator source entries.

`make test-game-spectralnorm` checks an AI-authored strict C reference against
an independently materialized Python matrix and exact stock Bender output.
The output-only comparison includes C compiled with contraction disabled.
At `N=3`, direct division and reciprocal-first multiplication disagree in
binary64 even though they print the same value. Add `SPECTRALNORM_FULL=1` for
`N=5500`, `SPECTRALNORM_PORTS=1` for all five comparator entries, or
`NATIVE_EXECUTORS=1 GAME_SPECTRALNORM_AOT_FLAGS=--native` for native AOT. These
are untimed tests, not bitwise cross-port evidence or enrollment of a new C arm.

`make test-game-mandelbrot` compares canonical stock PBM bytes at widths 200
and 1600 plus smaller aligned widths against an AI-authored strict C oracle.
The separate `test-mandelbrot-pbm` sweep covers the integer-capacity variant
and unaligned-width rejections. Use `MANDELBROT_PORTS=1` for all comparator
entries or `NATIVE_EXECUTORS=1 GAME_MANDELBROT_AOT_FLAGS=--native` for native
packaging. The strict oracle records pixels escaping on the final update;
matching PBMs do not establish bitwise cross-port trajectories or qualify a
new C timing arm. A separate local C build disables contraction for this test.

`make test-game-julia-tree-storage` runs an AI-authored Julia-only diagnostic
on the reviewed stock immutable tree source and a temporary mutable variant.
It checks canonical output and the distinct identities of every node in four
bounded mutable trees. It also reports GC counters around isolated, warmed
retained constructors. Set `JULIA=/path/to/julia` if needed; opt into the
validated Julia 1.13.4 profile with `REQUIRE_JULIA_TREE_COUNTS=1`. These are not
whole-program allocation counts, allocator requests, live bytes, or RSS. The
mutable variant is not a substitute for stock Julia in the timing packet.

Timings, with the native and PGO build path:

```sh
bench/benchmarksgame/run.sh [reps]
```

`run.sh` first repeats the correctness checks against `expected/` (and fails
before timing anything if one does not match), then reports mean/min/max
elapsed seconds. It builds `--aot --native` images for the three programs that
had native builds before this suite existed.

Matched Bender/SBCL study (AI-authored harness; requires SBCL, default
`/opt/homebrew/bin/sbcl`, override with `SBCL=/path/to/sbcl`):

```sh
root=$(mktemp -d /private/tmp/benchmarksgame-XXXXXXXX)
mkdir -p "$root/checkout"
ln -s "$PWD/bench" "$root/checkout/bench"
ln -s "$PWD/build" "$root/checkout/build"
ln -s "$PWD/tools" "$root/checkout/tools"
opts="--programs nbody,fannkuch --arms off,default,sbcl --size small --pairs 10"
python3 bench/benchmarksgame/compare-tuples.py build "$root" $opts
python3 bench/benchmarksgame/compare-tuples.py sbcl-build "$root" $opts
python3 bench/benchmarksgame/compare-tuples.py check "$root" $opts
python3 bench/benchmarksgame/compare-tuples.py measure "$root" $opts
python3 bench/benchmarksgame/audit-tuple-comparison.py "$root"
```

`--arms` also accepts `sbcl-core` (preloaded saved core) and `sbcl-best`
(sibling `sbcl-best/<program>.lisp`, falling back with a warning). Build the
same selected arms before checking or measuring. Every SBCL invocation uses
2048 MiB dynamic space, 8 MiB control stack and `LC_ALL=C`. The SBCL driver
loads the FASL before timing `game-main` with `get-internal-real-time`, checks
for at least microsecond clock resolution, flushes stdout, and reports kernel
seconds on stderr. Both kernel time and process wall time are recorded. Bender
arms only report process wall time: no non-invasive main-call hook is available,
so do not compare SBCL kernel times directly with Bender wall times. Process
wall comparisons include startup, loading and output flushing for both arms.

One warmup precedes ten pairs by default (`--pairs` overrides), in alternating
arm order. Paired geometric ratios use a fixed-seed bootstrap 95% interval.
Every output is checked exactly against the small reference bytes or, for
`--size perf` (the default), the independently supplied
`expected/perf/<program>.<size>.sha256` (or the corresponding `.out` bytes); missing perf references fail closed. The
manifest records command line, selected arms, CPU/OS, tool versions, git HEAD,
SBCL flags, and SHA-256 paths for inputs, sources, tools and binaries. Each
trial records argv, relevant environment, stdout hash, wall and kernel times;
the auditor rehashes artifacts and recalculates summaries. Use fresh result
roots; do not mix runs. SBCL ports are algorithm/output-equivalent rather than
necessarily representation-identical; regex-redux compares different matcher
implementations and is program-level evidence, not an engine comparison.

Individual native/PGO build, which the suite is expected to support:

```sh
bender --aot bench/benchmarksgame/fasta.ben --native --pgo "1000" -o /tmp/fasta
/tmp/fasta 1000 | cmp - bench/benchmarksgame/expected/fasta.1000.out
```

## Expected-output provenance

Everything in `expected/` is either the official CLBG file or derived from it
with this suite's own programs. The official files were downloaded from the
CLBG `download/` directory:

| File | Origin |
| --- | --- |
| `expected/fasta.1000.out` | `download/fasta-output.txt` (md5 `60cbd78a7793bcc8032ef153b4a37b56`) |
| `expected/binary-trees.10.out` | `download/binarytrees-output.txt` |
| `expected/mandelbrot.200.out` | `download/mandelbrot-output.txt` (5011-byte P4, 200x200) |
| `expected/revcomp.1000.out` | `download/revcomp-output.txt` |
| `expected/knucleotide.1000.out` | `download/knucleotide-output.txt` |
| `expected/regexredux.1000.out` | `download/regexredux-output.txt` |
| `expected/input.1000.fa` | This suite's `fasta.ben 1000` output |

`expected/input.1000.fa` is byte-identical to the official
`download/knucleotide-input.txt`, `download/revcomp-input.txt` and
`download/regexredux-input.txt` (all the same file, md5
`60cbd78a7793bcc8032ef153b4a37b56`). It is checked in so the gate needs no
network access, and `make test-benchmarksgame` regenerates it and compares it
before feeding it to the three FASTA readers.

The reference outputs for the three pre-existing programs
(`nbody.1000.out`, `spectralnorm.100.out`, `fannkuch.7.out`) are their
documented results, which the programs already produced.

Description pages used as the specifications:

- fasta &mdash; <https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/fasta.html>
- binary-trees &mdash; <https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/binarytrees.html>
- mandelbrot &mdash; <https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/mandelbrot.html>
- reverse-complement &mdash; <https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/revcomp.html>
- k-nucleotide &mdash; <https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/knucleotide.html>
- regex-redux &mdash; <https://benchmarksgame-team.pages.debian.net/benchmarksgame/description/regexredux.html>

## Implementation notes

**regex-redux uses PEGs.** Bender has no regular-expression engine; it has
PEGs, which are equally expressive for these patterns. Each regex from the
spec is translated to an equivalent PEG rule and the translation is documented
next to the pattern: `[cgt]` becomes `(set "cgt")`, `a|b` becomes
`(choice ...)`, and literals stay literals. The three recorded lengths and all
nine 8-mer counts match the official output.

**mandelbrot is sensitive to two details.** The coordinate must scale as
`(2.0*i)/N` rather than `(2.0/N)*i` (the two associate differently and round
differently at escape boundaries), and the escape test must run *after* the z
update. Testing before the update flips ten boundary pixels at N=200.

**binary-trees allocates one node per tree node.** A node is a two-slot array
and a leaf is the same array left empty, so leaves are the same allocation as
interior nodes, as the benchmark requires.

**k-nucleotide uses the built-in table.** The spec forbids a custom hash
table, so counting goes through `table/new` and a single `update-count`
procedure. Frequencies are relative to `len - k + 1` k-mers.

## Not ported

**pidigits.** Bender has no arbitrary-precision integer type; `pidigits`
requires streaming bignum arithmetic, so it is out of scope for this suite.
Adding it would mean either a bignum library as a separate module or a
hand-rolled digit-array long-division, which is a language feature, not a
benchmark port.

**The parallel / threaded variants.** CLBG also publishes multi-threaded
programs for several tasks (notably `binary-trees`, `mandelbrot` and
`fannkuch-redux`). Only the single-threaded shapes are ported here; the
task instructions for this suite called for single-threaded programs with no
parallelism.

The optional `regex-redux` task *is* ported (see above), using PEGs.

## Fairness stance per program

This AI-authored comparison identifies implementation choices; the current
`sbcl-best` arm is an AI-authored best-effort implementation. An elapsed-time
ratio compares entire implementations, including these data representations and
I/O choices; it is not a pure VM-versus-compiler speed ratio.

| Program | As-shipped SBCL stance | Current best-arm change | Algorithm or representation mismatch versus Bender |
| --- | --- | --- | --- |
| binary-trees | Cons cells; safety 1; textual output | Fixnum recursive return types; avoid recursive inline expansion | Cons cells versus two-slot arrays |
| fannkuch | Typed arrays; safety 1; textual output | Copy, unchanged except header | No documented algorithm mismatch |
| fasta | Typed arrays and buffered output; safety 1 | Bounded fixnum LCG; identical floating-point conversion | Slab buffering versus a single big array |
| mandelbrot | Numeric declarations; safety 3; binary output | Safety 0 and fixnum loop bounds | No documented algorithm mismatch |
| nbody | General boxed vectors and safety 3 | Specialized double arrays, declarations, safety 0 | Array element representation differs |
| spectralnorm | Boxed simple vectors and safety 3 | Specialized double arrays, fixnums, inline helper, safety 0 | Array element representation differs |
| revcomp | Character streams and safety 3 | Buffered binary streams and byte-vector processing | As-shipped character streams versus Bender byte buffer |
| k-nucleotide | Character streams and safety 3 | Buffered binary streams, byte-vector processing, fixnum k-mer counts | As-shipped character streams versus Bender byte buffer |
| regex-redux | Character streams, fixed hand matcher, safety 3 | Buffered binary streams and fixnum-indexed byte-vector hand matcher | Hand matcher versus PEG |

Compiler notes outside the hot loops remain in initialization and formatting;
measurements and algorithmic differences should accompany any published ratio.

## Cross-language comparison

The AI-authored `compare-languages.py` builds and compares the Bender plain and
native images, SBCL and SBCL best, C, Rust, Node, Bun, Deno, Python, Chez,
Lua, LuaJIT, and Ruby ports. It checks every warmup and timed stdout against the
checked-in small or perf oracle before recording a result. Missing ports and
configured skips are reported explicitly; a timeout or mismatch fails the run.

```sh
python3 bench/benchmarksgame/compare-languages.py build /tmp/bg-languages
python3 bench/benchmarksgame/compare-languages.py measure /tmp/bg-languages --size small --pairs 1 --skip-quiet-check
python3 bench/benchmarksgame/compare-languages.py report /tmp/bg-languages
```

Select subsets with `--arms` and `--programs` (comma-separated); build the same
selection before measuring. Measurement defaults to perf, five pairs, one
warmup, a 600-second per-invocation timeout, and two 60-second quiet-check
windows. `--skip-quiet-check` is for smoke tests only and is recorded in the
manifest. Override the timeout with `--per-language-timeout`. The embedded JSON
skip configuration is `{"perf": {}}`; pass `--skip-config FILE` with a JSON
mapping of sizes to program names to arm lists, e.g.
`{"perf":{"spectralnorm":["python"]}}`. Update the configuration using the
port-verification report when it records a run exceeding 600 seconds. Report
ratios are paired median ratios with paired bootstrap 95% intervals. The
summary includes only programs for which all selected arms ran. A one-pair
smoke interval is degenerate and is not a performance claim. Use
`report ROOT --append-history` only for a deliberate historical record.

Every pair is also guarded by AI-authored one-second process-CPU sampling.
The benchmark runner and its descendants are excluded from contamination;
Anton, Blueant, c0ntext, WindowServer, and Anton-owned WebKit content/GPU
processes are exempt. A pair with another process over 15% CPU is flagged and
repeated once. Both attempts and their load readings are retained; the report
uses the original attempts for statistics and labels absolute times as
load-caveated. The manifest records the preflight mode separately from this
always-on pair guard. Sampling cannot detect activity between samples.
