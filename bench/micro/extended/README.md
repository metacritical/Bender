# Extended multi-language benchmark suite

Layout (drops into the repo as `bench/micro/extended/`):

- `<benchmark>/<lang>/` - source(s) + `SOURCE.txt` (provenance/licence/translation label)
  (+ `Cargo.toml` for Rust, AI-authored build file)
- `<benchmark>/expected/<args>_out` - expected stdout (`check` = small PLB size, `bench` = perf size)
- `<benchmark>/data/` - input data (json-serde, sha256), used as the working directory
- `manifest.json` - per benchmark x language build/run/check description (placeholders `{repo} {out} {bender} ...`)
- `suite.py` - the plug-in `bench/micro/bench-all` loads (`run(ctx)` returns `(results, markdown)`); it builds each
  entry, verifies output, runs rotating single-thread blocks with the panel's spin and `measure.py`, and prints
  time / peak-RSS tables with ratios to C and Julia. Run: `bench/micro/bench-all --suites extended [--smoke]
  [--langs c,lua,...] [--include-mt] [--build-hl]`; both suites run by default.
- `VERSIONS.md` - tool versions on the preparation machine

Authorship: files marked **AI-authored** (translations, Bender ports, drivers, build files, this harness) were
written by an AI agent at the user's direction; they are labelled in their header comments and in `SOURCE.txt`.
Vendored files are unmodified copies of third-party work; each keeps its own header/attribution.

The LRU Go port uses `github.com/elliotchance/orderedmap` v1.8.0. Its
AI-authored `go.mod` pins the version in the existing `go.sum`. Go needs
access to the module on first build. From the repository root,
`make test-full-bench` checks that all files declared in the manifest are
present. Run `bench/micro/bench-all --suites extended --langs go --smoke`
to build the Go ports and check their outputs.

## Untimed correctness regressions

From the repository root, run the AI-authored LRU and SHA-256 checks:

```sh
make test-extended-regressions
make test-extended-regressions NATIVE_EXECUTORS=1 EXTENDED_AOT_FLAGS=--native
```

The first command uses plain AOT; the second also builds native AOT images.
Both compare VM and AOT results against independent Python references. The LRU
check compares every return and full least-to-most-recent cache state across
six adversarial traces. SHA-256 checks raw binary padding boundaries against
`hashlib`. Each compares stock functions and a temporary source variant, not a
replacement for the stock workloads. The only inputs are checked-in sources
and deterministic fixtures generated during the test; no prior worktree or
receipts are used. These default checks do not collect timings or assert native routes.

On ARM64 toolchains that support Bender's native loop strips, opt into the
AI-authored SHA-256 generated-code regression:

```sh
make test-extended-regressions NATIVE_EXECUTORS=1 EXTENDED_AOT_FLAGS=--native SHA_ROUTE_PROBE=1
```

It checks successful expanded schedule stores and compression-round continuation
sites at each index, with strips enabled and compiled out. Separate literal-mask
relinks distinguish the software budget check from the numeric guard and test
how diagnostic caps 250, 256, and 257 affect the handoff. An unsupported target
or generated path change fails this explicit opt-in. The probes don't measure
elapsed time, count all VM activity, or propose changing the runtime cap.

The AI-authored LRU workload gate is separate from the action-by-action trace:

```sh
make test-lru-workload
make test-lru-workload NATIVE_EXECUTORS=1 EXTENDED_AOT_FLAGS=--native
```

It checks boundary seeds against unbounded integer arithmetic and compares
stock, live-count, limb, and mask/floor variants (the latter two both with
and without live-count) against an independent LRU model. The mask/floor
control is exact on the nonnegative 31-bit seed domain; it is not an arm in
the frozen four-way factorial design. Separate instrumented images check both RNG streams before reducing
seeds to keys, plus live occupancy, evictions and list/map integrity. Add
`LRU_WORKLOAD_FULL=1` for the slower 10-million-iteration fixture. These are
untimed controls; they do not establish an A/B speedup.

`make test-lru-workload-trace` adds a bounded, operation-by-operation check
of the two benchmark streams for all nine source variants. It compares exact
seeds, keys, eviction victims, returned values, and the entire least-to-most-
recent order after each put and get.

The workload check compares births, identity-proven reuse, and occupancy
writes for four source variants: stock, stable length (fresh replacement
node without redundant writes), reuse with writes, and reuse without writes.
The last two rekey the private evicted node on a full-cache miss. These
controls isolate source-level work, not time, and are separate from the
sealed live-count/limb factorial. They also verify that the original
workload map's put and get lookup outcomes, inserts, and deletes remain
identical. Those counters do not measure internal hash probes or rehashes. It accepts the same AOT option and does not
measure performance or replace the uninstrumented output checks. Add
`LRU_TRACE_PORTS=1` to require C, Julia, SBCL, and Rust (tool overrides:
`CC`, `JULIA`, `SBCL`, `CARGO`, and `RUSTC`). The target verifies the unchanged
ports' hit/miss totals and checks separate diagnostic copies from pinned
sources against the same per-operation oracle. The Rust port retains its
locked `hashbrown` dependency and uses `cargo --locked --offline`; the
registry cache must already be populated. The SBCL port returns a boolean
hit, so its diagnostic reads the hit value directly from the table without
performing a second cache access. Add `LRU_TRACE_PORTS_FULL=1` alongside
`LRU_TRACE_PORTS=1` to check the unmodified ports at the 10-million-iteration
manifest size. The independent summary model verifies the expected bytes;
full-size per-operation traces are not generated. These commands exercise
the checked-in sources, not the enrolled timing executables.

To add the separate AI-authored generated-helper witness, run:

```sh
make test-lru-workload NATIVE_EXECUTORS=1 EXTENDED_AOT_FLAGS=--native LRU_ROUTE_PROBE=1
```

The witness checks the stock and limb-only images at the canonical check size
(and at full size with `LRU_WORKLOAD_FULL=1`). It counts visits, attempts after
the budget check, and successful helper returns for both LCG call sites.
Forced deopt leaves visits intact but suppresses the helper. These instrumented
images are not timing artifacts; an unvisited site does not mean its logical
recurrence was skipped.

`make test-lru-factorial` replays the AI-authored offline analysis of the four
variants. It checks the counterbalanced eight-block order, discards warmup and
contaminated attempts, and reports same-block ratios and the interaction
`both × stock / (count × limbs)`. These are descriptive medians and ranges,
not confidence intervals or wins. The target also replays the raw audit against
synthetic packets in the historical LRU runner’s format. For an actual packet,
`python3 -B bench/micro/extended/lru/lru_raw_receipts.py /absolute/run/root
--preparation-sha256 DIGEST` requires a preparation digest from independent
review, not one computed from the inspected packet. The audit reads only; it
does not launch trials, authenticate sensor observations, or replace runtime
enrollment and an independent quiet repeat.

`make test-nbody-edge NATIVE_EXECUTORS=1` links an AI-authored ARM64 diagnostic
image from the stock **extended** nbody source. It validates the native
`main` → `advance` call-site outcome, selected strip counts, and exact energy
output with ordinary direct edges and with direct edges disabled. Add
`NBODY_EDGE_FULL=1` for 8 million steps. Disabling direct edges leaves AOT and
strip execution enabled; these instrumented images are never timing arms.

`make test-nbody-mass` checks a separate AI-authored source variant that loads
each mass once per group of three velocity updates. It compares exact energies
and 35 binary64 state fields against stock over the same workload, with a
separate diagnostic confirming the benchmark arrays are distinct. Use
`NBODY_MASS_FULL=1` for both the 5-million- and 8-million-step sizes, or
`NATIVE_EXECUTORS=1 NBODY_AOT_FLAGS=--native NBODY_MASS_SITES=1` to also verify
that the generated ARM64 strip has six stock mass-load sites versus two in the
variant. That static count is not a machine instruction census or a speedup.

The AI-authored binary/Merkle tree lifetime checks are separately runnable:

```sh
make test-extended-tree-roots
make test-extended-tree-roots NATIVE_EXECUTORS=1 EXTENDED_AOT_FLAGS=--native
```

The test compares stock, stretch-only and combined helper variants against
independent tree-count and Merkle leaf-sum formulas at depths 10 and 16. It
checks whether a weak entry survives immediately before long-lived or second
iteration construction, without reading the referent. Native mode verifies
that weak instrumentation changes only the designated closure selectors in
main's emitted descriptor. This is not a peak memory or allocator test.

## Coverage matrix (V = vendored upstream [Zig/Rust/Go entries carry small AI-authored build or API-port edits, see their SOURCE.txt], T = AI-authored translation/implementation, T* = AI-authored Bender, x = present but disabled, (mt) = upstream multi-threaded, excluded unless `--include-mt`)

| benchmark | c | rust | zig | go | julia | luajit | lua | haxe_hlc | haxe_hl | java | js | python | swift | fortran | sbcl | bender |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| binarytrees | T | V | V | V | V | V | V | V | V | V | V | V | V | - | V | T* |
| merkletrees | T | V | V | V | T | V | V | V | V | V | V | V | T | - | T | T* |
| nbody | V | V | V | V | V | V | V | V | V | V | V | V | V | V | V | T* |
| spectral-norm | V | V | V | V | V | V | V | V | V | V | T | V | T | V | V(mt) | T* |
| fannkuch-redux | T | V | V | V | V | T | T | T | T | V | T | T | V | - | V(mt) | T* |
| nsieve | V | V | V | V | V | T | T | T | T | V | T | V | T | - | V | T* |
| lru | T | V | V | V | T | T | T | V | V | T | V | V | T | - | T | T* |
| coro-prime-sieve | T | V | T | V | T | V | T | T | T | V | V | V | T | - | T | T* |
| json-serde | T | V | T | V | T | T | T | x | x | T | V | V | T | - | T | T* |
| sha256 | T | T | T | T | T | T | T | T | T | T | T | T | T | - | T | T* |
| opensimplex | T | T | T | T | T | T | T | T | T | T | T | T | T | - | T | T* |

Empty cells (`-`) are **missing** (Fortran is opt-in and deliberately left at the PLB-provided entries only). Notes on the gaps and
on what was filled in the second pass (all AI-authored, labelled in each header and `SOURCE.txt`):

- **Filled**: C coro-prime-sieve and json-serde; Rust/Zig/Go sha256 and opensimplex; Zig json-serde; Swift merkletrees, spectral-norm, nsieve,
  lru, coro-prime-sieve, json-serde, sha256, opensimplex; Java lru, json-serde, sha256, opensimplex; SBCL merkletrees, lru, coro-prime-sieve,
  json-serde, sha256, opensimplex; Julia/Lua/LuaJIT json-serde; Haxe coro-prime-sieve.
- **Fortran**: only where PLB has an implementation (nbody, spectral-norm).
- **coro-prime-sieve mechanisms**: languages without coroutines or channels use the closest idiom - C and Zig: stackless generator objects
  (explicit state advanced by a pull call); Swift: `IteratorProtocol` objects; SBCL: closures; Haxe 4.3.7 (no coroutines): pull-generator
  objects; Lua: coroutines driven by a flat loop (the vendored PLB Lua program overflows Lua's ~195-deep nested-resume C-stack limit and was replaced);
  Zig: the vendored PLB program uses removed `async`/`suspend`/`resume` and was replaced. These are not equivalent to goroutine/channel versions
  (the C/Zig/Swift/SBCL/Haxe versions have no scheduler cost), so compare coro-prime-sieve across languages with that in mind.
- **Haxe json-serde is disabled**: the vendored PLB program (library `haxe.Json`) cannot reproduce the expected md5 on HashLink because HL's Float to
  String conversion emits at most 15 significant digits (it prints -65.613617 where the reference needs the 17-digit shortest round-trip form).
  Haxe has no printf, and a correctly rounded shortest-float printer was judged out of scope; the entry stays in the manifest as `disabled`.
- **Java** is compiled with the JDK at `/opt/homebrew/opt/openjdk` (manifest var `java_home`).
- **Zig sources** from PLB were written against old Zig; those entries (binarytrees, merkletrees, nbody, spectral-norm, fannkuch-redux, nsieve, lru) were
  edited (AI-authored) only for the Zig 0.17.1 std API (`process.Init` arguments, `Io` stdout writer, no `async`).
- **Rust json-serde** needs `serde_json` with `preserve_order` and `float_roundtrip` (the reference serialisation keeps document key order and exact
  floats) and `anyhow`; Cargo.toml was edited accordingly (network on first build). **Go lru** needs `github.com/elliotchance/orderedmap` (go.mod/go.sum added).

## Sizes, expected output

PLB (Programming-Language-Benchmarks) per-benchmark sizes live in its `bench/bench.yaml`.  The suite uses the PLB
*small* size (`check`, with PLB's own expected output file) for correctness and a perf size (`bench`) calibrated on the
preparation machine (macOS arm64, single thread) so that the C implementation (the fastest compiled one) runs roughly
0.1-0.3 s per run, see the calibration table below.  Perf-size expected outputs were generated with the C implementation
(nbody, spectral-norm, nsieve, binarytrees, merkletrees, lru, fannkuch, opensimplex, json-serde md5-lines, coro), checked against Python
hashlib (sha256) and the Rust ports (merkletrees, nbody, spectral-norm, nsieve, lru, opensimplex, json-serde).  Different sizes are never
compared in one ratio: every language runs the same `bench` arguments.

| benchmark | check args (PLB expected) | bench args | check |
|---|---|---|---|
| binarytrees | `10` -> `binarytrees/expected/10_out` | `16` -> `binarytrees/expected/16_out` | exact |
| merkletrees | `10` -> `merkletrees/expected/10_out` | `16` -> `merkletrees/expected/16_out` | exact |
| nbody | `1000` -> `nbody/expected/1000_out` | `8000000` -> `nbody/expected/8000000_out` | numeric tol=2e-09 |
| spectral-norm | `100` -> `spectral-norm/expected/100_out` | `2800` -> `spectral-norm/expected/2800_out` | numeric tol=2e-09 |
| fannkuch-redux | `7` -> `fannkuch-redux/expected/7_out` | `10` -> `fannkuch-redux/expected/10_out` | exact |
| nsieve | `4` -> `nsieve/expected/4_out` | `12` -> `nsieve/expected/12_out` | exact |
| lru | `100 10000` -> `lru/expected/100_10000_out` | `1000 10000000` -> `lru/expected/1000_10000000_out` | exact |
| coro-prime-sieve | `100` -> `coro-prime-sieve/expected/100_out` | `1500` -> `coro-prime-sieve/expected/1500_out` | exact |
| json-serde | `sample 10` -> `json-serde/expected/sample_10_out` | `sample 10000` -> `json-serde/expected/sample_10000_out` | exact-or-md5-lines |
| sha256 | `2` -> `sha256/expected/2_out` | `400` -> `sha256/expected/400_out` | exact |
| opensimplex | `1` -> `opensimplex/expected/1_out` | `16` -> `opensimplex/expected/16_out` | numeric tol=0.0001 |

Calibration (single runs, 2026-12-06; C = `cc -O3`, Python 3.14, Lua 5.5.1, Bender interpreter `build/bender`, seconds):

| benchmark | C | Python | Lua | LuaJIT | Julia | Haxe HL/C | Haxe HL/JIT | bender-interp |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 0.24 | 1.2 | 1.3 | 0.55 | 0.21 | 4.3 | 0.39 | 2.1 |
| merkletrees | 0.34 | 4.1 | 3.0 | 2.3 | 0.34 | 8.5 | 0.70 | 2.0 |
| nbody | 0.33 | 33.9 | 12.7 | 0.68 | 0.68 | 0.58 | 1.1 | 17.6 |
| spectral-norm | 0.29 | 10.5 | 12.2 | 0.36 | 0.62 | 0.30 | 1.1 | 17.5 |
| fannkuch-redux | 0.17 | 4.7 | 2.3 | 0.29 | 0.42 | 3.2 | 0.54 | 3.6 |
| nsieve | 0.26 | 9.4 | 2.5 | 1.2 | 0.42 | 0.28 | 0.57 | 4.4 |
| lru | 0.36 | 7.0 | 5.3 | 8.6 | 0.76 | 1.2 | 0.98 | 13.0 |
| coro-prime-sieve | 0.01 | 0.28 | 0.12 | 0.05 | 32.8 | 0.01 | 0.03 | 0.21 |
| json-serde | 0.21 | 0.26 | 0.69 | 0.50 | 0.97 | - | - | 1.1 |
| sha256 | 0.20 | 91 | 8.3 | 0.27 | 0.51 | 1.3 | 0.55 | 40.7 |
| opensimplex | 0.22 | 23.4 | 8.5 | 0.29 | 0.59 | 0.24 | 0.35 | 8.9 |

(C column measured at the final sizes with `/usr/bin/time -p`; Julia includes JIT compile; Haxe json-serde is disabled.  One block per language, so
these are calibration numbers, not benchmark results.)  Exceptions to the 0.2-2 s C target: **coro-prime-sieve** - the C/Zig/Swift/SBCL/Haxe versions are stackless
generator chains that cost ~10 ms even at 1500 primes, while the coroutine-based ports (Julia Tasks+Channels 33 s, Java virtual threads, Rust
async-std, Python async generators) take seconds; 1500 is the largest size that keeps Julia near 30 s (Julia scales roughly quadratically: 15 s at 1000, 57 s at 2000; Python
is limited by its recursion limit 5000 and Lua by its C-stack limit, handled by the flat Lua driver).  **sha256** - the pure-Python SHA-256 takes 91 s at 400 rounds
(the only run over the 60 s guideline; C is 0.20 s, so raising the size further was not an option).  Everything else is under ~41 s in the slowest language measured; the one other long run is bender-aot-native sha256 (52 s, signed-int32 word emulation), still under the cap. A one-block check of c, rust, zig, go, swift, sbcl, java, javascript and bender-aot-native at the final sizes produced no invalid samples.

Comparison kinds: `exact` byte-equal; `numeric` token-wise float compare with absolute tolerance (FMA/contraction differences:
nbody/spectral print 9 decimals, opensimplex sums ~1e4 over 8M terms); `exact-or-md5-lines` json-serde (reference programs print
md5 of the serialisation; Bender and all AI-authored json-serde ports print the serialisations and the harness md5s each line (`check_override: md5-lines`) - see non-equivalences).

## Sources and licenses

| material | origin | license |
|---|---|---|
| `<benchmark>/<lang>/` files marked "vendored" in `SOURCE.txt` (about 87), expected `*_out`, `json-serde/data/{sample,canada}.json` | https://github.com/hanabi1224/Programming-Language-Benchmarks @ ad18b203dd1769724f4eea94fc3ac1e99f6593e0 | MIT, (c) 2021 hanabi1224 (`LICENSE-PLB`). Many files are themselves derived from the Computer Language Benchmarks Game (revised BSD, header kept in the file) or other public contributors (header kept) |
| `sha256/c/sha256_bcon.c`, `sha256.h` | https://github.com/B-Con/crypto-algorithms (Brad Conte) | public domain per its README (attribution kept in the files and `SOURCE.txt`) |
| OpenSimplex noise algorithm | Kurt Spencer, https://gist.github.com/KdotJPG/b1270127455a94ac5d19 | released into the public domain; every opensimplex port here is an AI-authored implementation of that published algorithm, labelled "AI-authored implementation" |
| SHA-256 algorithm | FIPS 180-4 | public standard; the sha256 ports (other than Brad Conte's C core) are AI-authored implementations |
| HashLink runner/headers (not vendored; `haxelib install hashlink`, and `--build-hl` builds tag 1.16 from source) | https://github.com/HaxeFoundation/hashlink | MIT |
| all other files marked AI-authored (translations, Bender ports, drivers, build files, `suite.py`, `sha256/data/data.txt`) | this repository | repository license |

Material from repositories **without a license file is not included**. History: the earlier drafts vendored OpenSimplex files
from `haddock7/hashlink_benchmark` (Haxe and C++) and the sha256 Haxe case plus its data from
`HaxeBenchmarks/benchmark-runner`; those were removed and replaced by AI-authored implementations of the same published
algorithms (`opensimplex/haxe`, `opensimplex/c`, `sha256/haxe`) and AI-generated workload data (`sha256/data/data.txt`, expected outputs
from Python hashlib). The opensimplex ports for Python, JavaScript, Lua, LuaJIT, Julia and Bender had been derived from those removed files;
**they were discarded and regenerated** as fresh AI-authored translations of our own `opensimplex/c/opensimplex.c` (Kurt Spencer's
public-domain algorithm). Lineage for every opensimplex port: public-domain algorithm -> our AI-authored C file -> the port (stated in each
file header and `SOURCE.txt`); the Rust, Zig, Go, Swift, Java and SBCL opensimplex ports were written the same way. All outputs still match the expected values.
A final audit (grep for URLs/attributions in every non-vendored source) found no other material from unlicensed repositories; remaining
third-party material is the MIT-licensed PLB set (`LICENSE-PLB`) and Brad Conte's public-domain SHA-256 in `sha256/c`.
The workload shape (1024x1024 grid at step 1/64, seed = pass number; 100 strings of 1000 characters hashed repeatedly) is a plain description, not copied code.

## Selection rules / single-threaded policy

One implementation per benchmark x language: the single-threaded, non-SIMD (`-i`/`-m` variants avoided), plain-library variant
that reproduces the PLB expected output, preferring variants listed active in PLB's `bench_<lang>.yaml`.  **"Fastest"
could not be determined** (no timing in preparation), so variants were chosen by those criteria; the harness/measurer may swap a
variant by editing `manifest.json` (all upstream candidates are in `upstream/` of the preparation tree, not vendored).
Where upstream is multi-threaded and no single-threaded variant exists the manifest forces one thread through the runtime
(`GOMAXPROCS=1`, `JULIA_NUM_THREADS=1`/`-t 1`, `-XX:ActiveProcessorCount=1`, `ASYNC_STD_THREAD_COUNT=1`, virtual-thread
scheduler parallelism 1, OpenMP pragmas ignored by building without `-fopenmp`).  Exceptions (SBCL spectral-norm / fannkuch use
`sb-thread` with nproc / 4 workers, cannot be pinned on macOS) are flagged `single_thread: false` and skipped by default.

## Build/run recipes (see manifest.json for the exact commands)

c: `cc -O3 -fno-fast-math -ffp-contract=off`; rust: `cargo build --release` (opt-level 3, lto, codegen-units 1 as PLB; needs
network for hashbrown/serde_json/md5/async-std); zig: `zig build-exe -O ReleaseFast -lc`; go: `go build`; swift: `swiftc -Ounchecked`
(file copied to `main.swift`); fortran: `gfortran -O3`; sbcl: `save-lisp-and-die` executable with `main` toplevel (as PLB);
java: `javac` + `java -XX:ActiveProcessorCount=1`; julia/node/python/luajit/lua run directly (Julia timing includes JIT);
haxe HL/C: `haxe -m App -lib hashlink --hl c/main.c` + `cc ... -lhl` (verified for opensimplex); haxe HL/JIT: same `.hl` run by
the `hl` VM, which Homebrew does not ship -> the manifest `setup` step clones HashLink 1.16 and runs `make hl`; it runs only with `--build-hl` (or `BENDER_EXT_BUILD_HL=1`) and has not been run yet, so the `haxe-jit` column is skipped until then;
Bender: AOT native image with the commands from the task (`{bender}` is the single variable selecting the Bender build). The manifest's `bender` entries are templates: `suite.py` expands each into six columns (`bender-interp`, `bender-jit`, `bender-aot`, `bender-aot-jit`, `bender-aot-native`, `bender-aot-native-jit`; definitions in `panel/bender_modes.py`, commands and env in results.json `bender_modes`, explanation in `panel/README.md`).
`haxelib install hashlink` into `{haxelib}` runs automatically (required) (Haxe refuses `--hl` output otherwise).
Lua: the installed Lua, 5.5.1, is what the `lua` column measures (it is not labelled 5.4); sources use no 5.5-only features, except `sha256/lua` and `opensimplex/lua`
which need 5.3+ integer operators.  First execution of a freshly built binary on macOS takes ~0.5 s (signature scan): `suite.py`
does an untimed warm-up run of every entry at the check size first.

## Bender ports (all AI-authored, `bender/<name>.ben`)

All 11 verified at the PLB small size(s) with the interpreter `build/bender` **and** as AOT native images built with the
manifest commands (`aot_check.sh`).  binarytrees, nbody, spectral-norm, fannkuch-redux are the repo's `bench/benchmarksgame/*.ben`
ports (unchanged algorithm, header added); nsieve, merkletrees, lru, coro-prime-sieve, json-serde, sha256, opensimplex are new.
Idiomatic features used: arrays/buffers/tables, fibers (coro), optional `:hint` on numeric kernels only where the existing
benchmarksgame ports/idiom use it (nbody, spectral-norm, fannkuch, opensimplex).  No benchmark-specific tricks.

## Known non-equivalences

- **json-serde (Bender, C, Zig, Java, Swift, SBCL, Julia, Lua, LuaJIT)**: these do not use a JSON or md5 library; each port contains its own parser/serialiser (objects as ordered
  pair lists) and prints the two serialisations; the harness md5s them.  Other languages call library parsers (serde_json, encoding/json,
  V8/JSON...) and library md5, so this compares a library-free implementation against native libraries.
- **sha256**: all implementations are explicit (no OpenSSL/hashlib/node:crypto/Go stdlib): Haxe uses `haxe.crypto.Sha256`
  (pure Haxe stdlib).  Bender's version works on signed int32 words because its bit operators are 32-bit signed.  Rust, Go, Zig, Java, Swift and SBCL are AI-authored explicit implementations of the same workload (no crypto libraries); Fortran: missing.
- **lru**: structures differ per upstream program (Rust hashbrown + own list, Go container/list, Python OrderedDict, JS Map ...); the
  C/Lua/Julia/Bender versions are AI-authored hash-table + intrusive doubly linked list; the LCG's 64-bit product is computed
  exactly (16-bit split) in Bender and Lua so LuaJIT/doubles stay correct.
- **binarytrees / merkletrees**: allocation strategy differs (Rc/Box, GC objects, malloc/free per node in the C translation,
  Bender arrays).  The upstream C binarytrees (apr pools + OpenMP) was not used; the C version is a plain malloc/free translation.
- **coro-prime-sieve**: mechanism differs by language (goroutines/channels, async-std tasks, virtual threads, generators, fibers,
  Julia Tasks+Channels, Lua coroutines).  Not meaningful for C (no translation).
- **opensimplex**: the pass count is an argument (bench: 8); the C version is an AI-authored implementation of the public-domain algorithm. Bender uses `int/s64` for the seed LCG and hinted numeric kernels.
- **nbody/spectral-norm**: FMA contraction differs by compiler (Go/Rust/Swift on arm64 may fuse); outputs compared with tolerance.
- **spectral-norm C** (`3.c`) carries OpenMP pragmas; built without OpenMP = single thread.
- **fannkuch-redux**: Rust/Zig/Swift/Julia/Java/Go upstream variants differ (Java/Go/Julia/SBCL are multi-worker designs pinned to one thread).
- **Zig sources** are PLB's, ported (AI-authored edits only for the std API) to Zig 0.17.1 and compiled and verified at check size.
- **Java nbody** uses `1.java` (no incubator vector); all Java entries compile with the JDK 27 at `java_home` and pass the check-size run.
- **Julia** includes JIT compile time in every run (PLB uses a sysimage).

Smoke status (`bench/micro/bench-all --suites extended --smoke --langs <lang> [--build-hl]`, check size, every manifest entry built and compared with the
expected output, run language by language): **clean, no failures** for c, rust, zig, go, swift, sbcl (spectral-norm and fannkuch-redux are `single_thread: false`
and need `--include-mt`), java, javascript, python, lua, luajit, julia, haxe (HL/C) and haxe-jit (`--build-hl`), and all six Bender modes (`bender-all`).
The only skipped entries are the two disabled Haxe json-serde entries and fortran (opt-in via `--all-langs`).

## Verification performed

Every non-disabled entry of every language above was built (sequentially) and run at the check size and matched the expected output
(see smoke status).  Perf-size outputs of the calibration runs (previous section) were verified for the same entries by the harness
(a mismatch invalidates the sample).  Java builds with `/opt/homebrew/opt/openjdk`.  HL/JIT needs the `hl` VM from HashLink *master* (commit
2c65b3183e0acb1532f59d7b2d93052397dad857, "AArch64 backend for the IR-based JIT"): tag 1.16's `hl` segfaults on Apple Silicon even for hello-world, so the
manifest `setup` step builds that commit with `--build-hl` (compatible with haxelib hashlink 1.16.0 bytecode).
Tool versions: see `VERSIONS.md`.
