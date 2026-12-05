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

## Coverage matrix (V = vendored upstream, T = AI-authored translation, T* = AI-authored Bender, (mt) = upstream multi-threaded, excluded unless `--include-mt`)

| benchmark | c | rust | zig | go | julia | luajit | lua | haxe_hlc | haxe_hl | java | js | python | swift | fortran | sbcl | bender |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| binarytrees | T | V | V | V | V | V | V | V | V | V | V | V | V | - | V | T* |
| merkletrees | T | V | V | V | T | V | V | V | V | V | V | V | - | - | - | T* |
| nbody | V | V | V | V | V | V | V | V | V | V | V | V | V | V | V | T* |
| spectral-norm | V | V | V | V | V | V | V | V | V | V | T | V | - | V | V(mt) | T* |
| fannkuch-redux | T | V | V | V | V | T | T | T | T | V | T | T | V | - | V(mt) | T* |
| nsieve | V | V | V | V | V | T | T | T | T | V | T | V | - | - | V | T* |
| lru | T | V | V | V | T | T | T | V | V | - | V | V | - | - | - | T* |
| coro-prime-sieve | - | V | V | V | T | V | V | - | - | V | V | V | - | - | - | T* |
| json-serde | - | V | - | V | - | - | - | V | V | - | V | V | - | - | - | T* |
| sha256 | T | - | - | - | T | T | T | T | T | - | T | T | - | - | - | T* |
| opensimplex | T | - | - | - | T | T | T | T | T | - | T | T | - | - | - | T* |

Empty cells (`-`) are **missing**: no upstream implementation exists and no translation was written (yet).
Notes on the gaps:

- **Fortran**: only where PLB has an implementation (nbody, spectral-norm).
- **Java** is vendored but was not compiled here; JDK is at `/opt/homebrew/opt/openjdk` (not on PATH) -> manifest var `java_home`.
- **Rust / Zig / Go / Swift / Java translations** for missing pairs (e.g. Rust sha256/opensimplex, Go sha256, Zig json) were not
  written: they could not be compiled/verified during preparation (heavy build in progress), and unverified translations were
  judged worse than gaps.  All translations that exist were run against the expected output.
- **Haxe json-serde** is vendored but disabled in `manifest.json` (HL `haxe.Json.stringify` does not reproduce the expected md5); it needs `fmt.hdll` linked for md5.
- **Haxe coro-prime-sieve**: Haxe 4.3.7 has no coroutines/channels; not translated.  Haxe json-serde is vendored.
- **json-serde / coro** for C, Zig, Julia, Lua etc.: no JSON library / no upstream; not translated.
- **SBCL / Swift / Julia** json: none.

## Sizes, expected output

PLB (Programming-Language-Benchmarks) per-benchmark sizes live in its `bench/bench.yaml`.  The suite uses the PLB
*small* size (`check`, with PLB's own expected output file) for correctness and a perf size (`bench`) chosen so C runs
roughly 0.1-5 s.  Perf-size expected outputs were generated once with the C implementation (nbody, spectral-norm, nsieve,
binarytrees, merkletrees, lru, fannkuch, opensimplex), Python hashlib (sha256) and the Python PLB program (json-serde,
coro) and cross-checked against several languages.  Sizes are **not calibrated** - they are first guesses to be adjusted
after the first timing pass.

| benchmark | check args (PLB expected) | bench args | check |
|---|---|---|---|
| binarytrees | `10` -> `binarytrees/expected/10_out` | `16` -> `binarytrees/expected/16_out` | exact |
| merkletrees | `10` -> `merkletrees/expected/10_out` | `15` -> `merkletrees/expected/15_out` | exact |
| nbody | `1000` -> `nbody/expected/1000_out` | `5000000` -> `nbody/expected/5000000_out` | numeric tol=2e-09 |
| spectral-norm | `100` -> `spectral-norm/expected/100_out` | `2000` -> `spectral-norm/expected/2000_out` | numeric tol=2e-09 |
| fannkuch-redux | `7` -> `fannkuch-redux/expected/7_out` | `10` -> `fannkuch-redux/expected/10_out` | exact |
| nsieve | `4` -> `nsieve/expected/4_out` | `10` -> `nsieve/expected/10_out` | exact |
| lru | `100 10000` -> `lru/expected/100_10000_out` | `1000 3000000` -> `lru/expected/1000_3000000_out` | exact |
| coro-prime-sieve | `100` -> `coro-prime-sieve/expected/100_out` | `1000` -> `coro-prime-sieve/expected/1000_out` | exact |
| json-serde | `sample 10` -> `json-serde/expected/sample_10_out` | `sample 5000` -> `json-serde/expected/sample_5000_out` | exact-or-md5-lines |
| sha256 | `2` -> `sha256/expected/2_out` | `1000` -> `sha256/expected/1000_out` | exact |
| opensimplex | `1` -> `opensimplex/expected/1_out` | `8` -> `opensimplex/expected/8_out` | numeric tol=0.0001 |

Comparison kinds: `exact` byte-equal; `numeric` token-wise float compare with absolute tolerance (FMA/contraction differences:
nbody/spectral print 9 decimals, opensimplex sums ~1e4 over 8M terms); `exact-or-md5-lines` json-serde (reference programs print
md5 of the serialisation; Bender prints the serialisations and the harness md5s each line - see non-equivalences).

## Sources and licenses

| material | origin | license |
|---|---|---|
| `<benchmark>/<lang>/` files marked "vendored" in `SOURCE.txt` (about 87), expected `*_out`, `json-serde/data/{sample,canada}.json` | https://github.com/hanabi1224/Programming-Language-Benchmarks @ ad18b203dd1769724f4eea94fc3ac1e99f6593e0 | MIT, (c) 2021 hanabi1224 (`LICENSE-PLB`). Many files are themselves derived from the Computer Language Benchmarks Game (revised BSD, header kept in the file) or other public contributors (header kept) |
| `sha256/c/sha256_bcon.c`, `sha256.h` | https://github.com/B-Con/crypto-algorithms (Brad Conte) | public domain per its README (attribution kept in the files and `SOURCE.txt`) |
| OpenSimplex noise algorithm | Kurt Spencer, https://gist.github.com/KdotJPG/b1270127455a94ac5d19 | released into the public domain; every opensimplex port here is an AI-authored implementation of that published algorithm, labelled "AI-authored implementation" |
| SHA-256 algorithm | FIPS 180-4 | public standard; the sha256 ports (other than Brad Conte's C core) are AI-authored implementations |
| HashLink runner/headers (not vendored; `haxelib install hashlink`, and `--build-hl` builds tag 1.16 from source) | https://github.com/HaxeFoundation/hashlink | MIT |
| all other files marked AI-authored (translations, Bender ports, drivers, build files, `suite.py`, `sha256/data/data.txt`) | this repository | repository license |

Material from repositories **without a license file is not included**: the earlier drafts vendored OpenSimplex files
from `haddock7/hashlink_benchmark` (Haxe and C++) and the sha256 Haxe case plus its data from
`HaxeBenchmarks/benchmark-runner`; those files were removed and replaced by AI-authored implementations of the same
published algorithms (`opensimplex/haxe`, `opensimplex/c`, `sha256/haxe`) and AI-generated workload data
(`sha256/data/data.txt`, with expected outputs regenerated from Python hashlib). Cross-language results were
re-verified against the existing C and Python versions. The workload shape (1024x1024 grid at step 1/64, seed =
pass number; 100 strings of 1000 characters hashed repeatedly) is a plain description, not copied code. The other
opensimplex ports were originally written as translations of those removed files; they implement the same
public-domain algorithm with this suite's own file headers, but a licensing review of them is advisable before publication.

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

- **json-serde (Bender)**: Bender has no JSON/md5 library; the port contains its own parser/serialiser (objects as ordered
  pair lists) and prints the two serialisations; the harness md5s them.  Other languages call library parsers (serde_json, encoding/json,
  V8/JSON...) and library md5, so this compares a library-free implementation against native libraries.
- **sha256**: all implementations are explicit (no OpenSSL/hashlib/node:crypto/Go stdlib): Haxe uses `haxe.crypto.Sha256`
  (pure Haxe stdlib).  Bender's version works on signed int32 words because its bit operators are 32-bit signed.  Rust/Go/Zig/Java/Swift/SBCL/Fortran: missing.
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
- **Zig sources** are PLB's, written against older Zig; the installed Zig is 0.17.1 and may need API fixes (not compiled yet).
- **Java nbody** uses `1.java` (no incubator vector); other Java files not compiled/verified here.
- **Julia** includes JIT compile time in every run (PLB uses a sysimage).

Smoke (`--smoke`, check size) verified every entry of c, python, javascript, lua, luajit, julia, bender and haxe (HL/C) in the integration pass.

## Verification performed (no timing)

python, node, lua (5.5), luajit: every vendored/translated implementation at the PLB small size vs expected;
Julia merkletrees/lru/sha256/opensimplex/coro; Haxe (`haxe --run`) fannkuch/nsieve/sha256, Haxe HL/C opensimplex; C versions
(clang -O2); Bender interpreter + AOT for all 11.  Not compiled/run: Rust, Zig, Go, Swift, Java, Fortran, SBCL builds, HL/JIT.
