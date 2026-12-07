<img src="https://static.wikitide.net/greatcharacterswiki/thumb/c/c5/BenderBendingRodr%C3%ADguez.png/600px-BenderBendingRodr%C3%ADguez.png" alt="Bender Bending Rodriguez" width=200 align="left">
<img src="assets/bender.svg" alt="Bender logo" width=200 align="left">

<pre>
        O
        |
      ,'~'.
     /     \
    |   ____|_
    |  '___,,_'    .----------------------------.
    |  ||(o |o)|  ( BYTE MY SHINY METAL COMPILER! )
    |   -------   ,-----------------------------'
    |  ______|  -'
    \  '####| "
     --------`
 Bender Bending Rodriguez.
 (banner adapted from src/banner.cr of the original Bender attempt)
</pre>

# Bender

**Bender** is a fork of [Janet](https://janet-lang.org), the language and
interpreter created by Calvin Rose. The Bender fork is maintained by Pankaj
Doharey and preserves Janet's syntax and ecosystem compatibility while
rebuilding the implementation underneath as a full-fledged compiler:
widening type inference with
optional `{:hint}` contracts compiles numeric code to native C kernels,
a hybrid boxed/native VM runs the rest, Erlang-style actors handle
concurrency, and a profile-guided (PGO) loop learns types from real
runs. Ease of use above all — performance above backward
compatibility. Named for the hardest-working robot in television; Bender
sources use `.ben`, compiled images use `.benx`, and the C API is `bender_*`.

There is an interactive REPL with line editing, persistent history
(`BENDER_HISTFILE`), inline docs, and a debugger — develop dynamically,
ship compiled:

```
$ ./build/bender
Bender 1.43.0-dev ... - '(doc)' for help
repl:1:> (+ 1 2 3)
6
repl:2:> (doc map)
...
```

Type-driven development without leaving the language: run with
`BENDER_PROFILE=1 BENDER_PROFILE_OUT=types.jdn` to record observed types,
then `debug/profile-dump`; the next widening cycle seeds from evidence
instead of `:unknown`. What the compiler can't prove stays in the VM;
hints move more into static kernels; higher-level values stay boxed.

## Why Bender

Bender is a high-performance, Clojuresque (Clojure-like) compiler for game
development. It keeps the ergonomics of a dynamic language, but it does not
stop at interpretation: it infers types, feeds typed code through an AOT
compiler, and lowers it to native machine code.

Native AOT takes priority. On arm64 macOS, ordinary scripts and compiled
images also use [automatic guarded leaf specialization](docs/internals/auto-jit.md)
for eligible code left to the VM. `bender --aot app.ben --native --no-jit`
builds an image without the runtime code generator; offline PGO still works.
The automatic backend is excluded on iOS and Nintendo Switch targets.

On arm64 macOS, `make desktop-jit` also builds a separate experimental
command. `BENDER_JIT=clang build/bender-jit --threshold 1 --calls 32
examples/desktop-jit/reciprocal-squares.ben 1 10001 0` starts in the
interpreter and compiles the hot reduction between calls. See the
[supported function forms, measurements and checks](tools/desktop-jit/README.md).

Profile-guided optimisation (PGO) closes the loop. When you ask for it, the
VM records call counts, value shapes, and unboxed type information observed
at runtime: `bender --aot app.ben --native --pgo ARGS` trains on a workload
you choose, and an AOT binary records a profile on its first run. The
compiler uses that profile to generate native executors: specialised,
unboxed kernels for the hot paths. The next build consumes that profile and
produces a faster binary.

*Choosing a C compiler:* `--native` compiles its generated C with `$CC`, or
`cc` when `CC` is unset. GCC and Clang both produce correct, bit-exact
results, but Clang currently generates noticeably faster code for Bender's
native kernels (for example, matrix multiply runs about 1.6x faster). For the
best performance, build Bender and your native images with Clang, e.g.
`make CC=clang` and `CC=clang bender --aot app.ben --native`.

Ordinary `bender app.ben` runs do not profile, so everyday development stays
fast. Set `BENDER_PROFILE=1` to record a development profile for a script
run; `BENDER_NO_PROFILE=1` turns off AOT-binary profiling as well.

*Upgrading:* earlier versions profiled every script run by default and kept
those development profiles under `~/.cache/bender/pgo/interpreter/` (or
`$XDG_CACHE_HOME/bender/pgo/interpreter/`). Nothing reads them
automatically, and they stay on disk until you remove them. To reclaim the
space, delete that one directory, for example
`rm -rf ~/.cache/bender/pgo/interpreter`. Leave the rest of
`bender/pgo/` alone: it holds the AOT profiles that `--aot` builds use.

Bender is a dynamic language, so it is slower than C. The design has headroom:
fully specialised native code can in principle approach C or Rust speeds.
Where Bender stands today is measured, not assumed: see
[Benchmarks](#benchmarks-where-bender-stands-today) below. Native AOT covers
selected hot regions, not whole programs; results depend on the workload.

<br>

## How Bender got 18x faster (a true story)

<table>
<tr>
<td align="center" valign="top" width="25%">
<b>PANEL 1: THE GRIND</b><br>
<pre>
  O
  |
,'~'.
| ____|_
| '___,,_'
| ||(o |o)|
  -------
| ______|
Bender, running 200,000 RNG draws... boxed.
</pre>
<i>1029ms of pure <code>run_vm</code>. Sweating in binary.</i>
</td>
<td align="center" valign="top" width="25%">
<b>PANEL 2: THE SQUINT</b><br>
<img src="assets/bender.svg" alt="the compiler squints" width="150"><br>
<i>Widening inference proves every limb an int. No JIT, no warmup. AOT, baby.</i>
</td>
<td align="center" valign="top" width="25%">
<b>PANEL 3: THE HEIST</b><br>
<img src="assets/bender.png" alt="Bender after fusing the kernel" width="140"><br>
<i>One fused kernel, 167 unrolled lines, zero allocation: <b>58ms</b>. That's 18x, meatbag.</i>
</td>
<td align="center" valign="top" width="25%">
<b>PANEL 4: THE CATCHPHRASE</b><br><br>
<b>BITE MY SHINY METAL COMPILER!</b><br><br>
<i>Every golden still byte-identical. Speed is nothing without correctness.</i>
</td>
</tr>
</table>

## Benchmarks: where Bender stands today

*This section and the measurements behind it are AI-authored, run by AI
agents under the project owner's direction.*

### Eight Julia microbenchmarks

Same-host rerun at Bender `6e798421f` against Julia 1.13.4 on Apple Silicon.
These are median in-process times in **milliseconds** across five launches
per configuration. Bender used the unchanged vendored port, without PGO or
the separate cumulative AOT benchmark transformations.

| Workload | Bender source | Plain AOT | Native AOT | Julia | Native / Julia |
|:---|---:|---:|---:|---:|---:|
| Fibonacci | 0.538 | 0.532 | 0.556 | 0.0245 | 22.66× |
| Parse integers | 0.094 | 0.097 | 0.090 | 0.0428 | 2.10× |
| Mandelbrot | 0.508 | 0.505 | 0.195 | 0.0405 | 4.82× |
| Quicksort | 2.068 | 2.036 | 1.576 | 0.2575 | 6.12× |
| Pi sum | 73.839 | 73.762 | 123.411 | 4.473 | 27.59× |
| Matrix statistics | 835.091 | 833.470 | 460.120 | 3.189 | 144.29× |
| Matrix multiply | 90.739 | 90.961 | 173.046 | 40.858 | 4.24× |
| Print to file | 12.074 | 11.936 | 12.157 | 5.863 | 2.07× |

Julia led all eight rows. Native AOT helped Mandelbrot, quicksort, and
matrix statistics versus plain AOT, but was slower on pi sum and matrix
multiply. The native audit confirmed AOT execution and no live JIT entries.
The host was under memory pressure, and the ports differ in output demand
and numerical libraries; this is not the full-demand parity gate.

[All language results and method](bench/micro/README.md#latest-eight-workload-results) ·
[Primary JSON](bench/micro/refresh-6e798421.json) ·
[Java/EJML and Fortran follow-up JSON](bench/micro/refresh-followup-6e798421.json)

Scalar strips later became the default for `--aot --native`: pi sum falls to
**8.039 ms** and the suite total to **656.07 ms**, with the eight returned
values and print file unchanged. The table above records the pre-change panel.
[Probe receipt](bench/micro/scalar-strip-default.json)

Native per-operation telemetry is now opt-in (`--native-telemetry`): the
suite total falls another **12.4%** to **573.29 ms**, and matrix multiply from
172.038 to **124.227 ms**. `--pgo`/`--pgo-auto` force it on and
`--work-profile` refuses an image built without it.
[Probe receipt](bench/micro/native-telemetry-default.json)

The [separate tuned AOT rerun](bench/micro/README.md#tuned-aot-experiment)
used the earlier benchmark-specific transformations, with JIT off. It
brought matrix statistics to 41.953 ms and pi sum to 8.348 ms. Against the
Julia measurements taken alongside it, tuned Bender's print time was within
3%, and matrix multiply took 14.134 vs 41.243 ms with different BLAS backends.
The other six rows still trailed Julia.

### One-million-fiber trampoline wave

One token passed through a serial chain of a million fibers, goroutines,
processes, or tasks on the same Apple Silicon Mac. All 44 timed launches
returned exactly one million. Bender was built in a fresh checkout at
`6e798421f`, and its AOT images were compiled before timing.

| Runtime / mode | Workload median | Process median |
|:---|---:|---:|
| Bender source, JIT off | 1.613 s | 1.831 s |
| Bender source, JIT auto | 1.722 s | 1.988 s |
| Bender plain AOT, JIT off | 1.932 s | 2.342 s |
| Bender plain AOT, JIT auto | 1.741 s | 1.966 s |
| Bender native AOT, JIT off | 1.852 s | 2.066 s |
| Bender native AOT, ARM64 JIT | 1.793 s | 2.028 s |
| Bender native AOT, TinyCC JIT | 1.436 s | 1.690 s |
| Bender native AOT, Clang JIT | 1.752 s | 1.985 s |
| Go | 2.325 s | 2.382 s |
| Erlang | 2.937 s | 3.108 s |
| Rust/Tokio | **0.615 s** | **0.634 s** |

Rust/Tokio led this run. Bender was ahead of the single-scheduler Go and
Erlang references on this workload, not in general. The references use
different channel and scheduling semantics. There were four samples per
mode under memory pressure. The Bender audits found **zero AOT native entries
and zero JIT entries**, so the TinyCC row is not evidence of a JIT speedup.
[Method](bench/micro/trampoline-wave-screen/README.md#one-command-all-modes-and-reference-runtimes) ·
[JSON](bench/micro/trampoline-wave-screen/million-hop-matrix-6e798421.json)

### ttfx

**ttfx** is a terminal text-effects renderer ported to each language: five
effects, seed 42, the same logo input, 400 frames. Every engine's output is
checked byte-for-byte against Rust before anything is timed. Each number is the
median of 7 rotated rounds after a warm-up, for a whole process, startup
included, at commit `b08173f0a` on an Apple Silicon Mac that was not idle (load
average about 6–10), so treat small differences as noise. "Native AOT" is the
PGO-trained `--aot --native` build.

Median milliseconds per run (lower is better):

| Effect | Rust | Bender from source | Bender image (`--aot`) | Bender native AOT | Lua 5.5 | LuaJIT | Chez compiled |
|---|---:|---:|---:|---:|---:|---:|---:|
| wipe | 4.6 | 73.7 | 41.6 | 36.8 | 56.4 | 26.7 | 62.2 |
| highlight | 4.6 | 74.8 | 43.0 | 37.8 | 61.5 | 26.5 | 68.2 |
| expand | 5.4 | 97.4 | 68.1 | 65.0 | 73.9 | 35.5 | 65.5 |
| randomsequence | 5.2 | 93.8 | 60.4 | 48.1 | 85.5 | 33.6 | 73.2 |
| scattered | 6.1 | 116.9 | 86.5 | 71.4 | 101.4 | 49.3 | 79.7 |

Native AOT Bender now beats Lua 5.5 on every effect and Chez on all five
(expand is a near tie), while LuaJIT stays ahead and Rust is still 8–12×
faster. Against the previous README table (commit `8a1d0d8c`), the native
build improved 24–32% per effect (e.g. wipe 50.3 → 36.8 ms, scattered
93.4 → 71.4 ms). Details:
[ttfx results](docs/internals/ttfx-results-2026-11-28-b08173f0a.md).

### Benchmarks Game

The cross-language suite compares plain and native Bender with SBCL, C, Rust
and Node across several programs. Results depend strongly on the program and
implementation; see the [AI-authored reports](docs/internals/cross-language-results-2026-11-28.md)
for methodology and earlier measurements.

Best Bender time (plain or native AOT) as a multiple of SBCL's best port and
of C, at commit `b08173f0a`, at the Benchmarks Game perf sizes with every
output checked against the reference (lower is better; 1.0 means parity):

| Program | Bender / SBCL-best | Bender / C |
|---|---:|---:|
| k-nucleotide | 1.01 | 10.37 |
| regex-redux | 1.77 | 0.80 |
| revcomp | 3.96 | 2.12 |
| mandelbrot | 4.70 | 6.29 |
| fasta | 10.78 | 14.40 |
| fannkuch | 14.23 | 19.14 |
| spectralnorm | 15.60 | 21.39 |
| binary-trees | 16.41 | 8.06 |
| nbody | 39.28 | 48.52 |
| **geometric mean** | **7.19** | **8.59** |

This run was heavily contaminated: other applications pushed the one-minute
load average from about 3 up to 30 during the numeric programs, and every
pair was flagged and re-run once. The previous refresh the same day under
lighter load (commit `7b2708b18`, load about 4–5) measured a geometric mean
of 6.58 against SBCL-best, so read these as ranges rather than exact
figures. The pattern is stable across runs: Bender is near SBCL on string
and regex work, and far behind on numeric and allocation-heavy kernels. That
gap is what typed vectors (Track F) and the GC work (Track N) target. See the
[full report](docs/internals/cross-language-results-2026-11-28-b08173f0a.md)
and the [history](docs/internals/cross-language-history.md).

### What these numbers taught us

- Startup matters for short programs; prebuilt images skip source compilation.
  Script profiling is now opt-in (`BENDER_PROFILE=1`).
- Native AOT compiles selected regions: typed kernels, VM-frame executors and
  mixed-operation regions coexist with interpreted code. Guards, unsupported
  operations and VM transitions have costs, so native can be slower than plain
  AOT on some workloads. Shift lowering and a frame-transition attach probe
  have improved coverage and overhead, not eliminated those costs. See
  [native executors](docs/internals/native-loop-executors.md).
- Flat `tvec/` numeric storage avoids scanning each element during GC; native
  access still crosses the VM boundary. Agent measurements and design tradeoffs
  are in [flat typed vectors](docs/internals/flat-typed-vectors-design.md).
- Sweep and drain cost matters for allocation-heavy programs. A non-moving
  collector also supports the million-fiber design, where collections are
  rare and amortized, rather than promising every collection is small.

### The plan these benchmarks set

1. **Track F:** build on typed vectors with native direct loads and stores.
2. **Track N:** improve sweep/drain and non-moving page reclamation, preserving
   the million-fiber property; see the [GC design](docs/internals/copying-nursery-design.md#8-fit-with-the-per-fiber-design-user-question).
3. **Scheduling:** work toward a time-based ~1 ms slice through the
   [poll API redesign](docs/internals/poll-api-redesign.md); today the default
   remains count-based.
4. **Native coverage:** reduce costly VM boundaries and extend hot-region
   coverage, checking correctness and measuring each change.

## Goals (imported from the original Bender attempt, ticked as landed)

- [x] Self-contained AOT images, with a hard `--no-jit` build option
- [~] As fast as or faster than Lua (native AOT beats Lua 5.5 on every ttfx effect; LuaJIT still ahead)
- [x] Type inference: call-site widening + fixpoint over `{:hint}` contracts (not Hindley-Milner — no unification-based principal types; the PGO loop supplies what widening alone cannot)
- [x] Immutable data structures (tuple/struct)
- [x] Tail call optimisation
- [~] Lazy/delayed evaluation (fibers, generators)
- [x] Optional types through metadata (`{:hint}` contracts)
- [x] Compiled to native code (`bender-aot.sh --native`, hybrid binaries)
- [x] Interpreted while developing (REPL + scripts, boxed tier)
- [x] Linked with C/C++ libs (built-in FFI, extern declarations)
- [~] Efficient GC (non-moving slab mark-sweep with scoped minors; sweep/drain work continues)
- [x] Designed with game development in mind (raylib proven end to end)
- [~] Cross platform (macOS/Linux/Windows build; mobile/consoles later)
- [~] Automatic JIT for eligible residual arithmetic leaves on arm64 macOS;
  separate Clang-based desktop experiments also cover bounded reductions
- [ ] Faster than Chez by a factor of 3 at least (unmeasured)
- [x] Ease of use over dogma and tradition
- [~] Profiler and database for type detection (collector + dump shipped; seeded widening next)
- [x] Easier function names over stdlib dogma
- [x] Ease of use above performance, performance above backward compatibility
- [x] Erlang-styled concurrency (threads, mailboxes, monitors, shared structs)
  - Fairness: `ev/timeslice` is on by default, with a quantum of 200
    back-edge/call polls; unpolled native or C work cannot be preempted.
    `BENDER_TIMESLICE=0` (or `(ev/timeslice false)`) opts out. See
    [messaging](docs/internals/messaging-guide.md#9-fairness-evtimeslice-step-2-on-by-default).
- [ ] Use ML to detect types
- [~] Automatic deterministic memory management (GC exists; optional/deterministic modes later)
- [x] Inferred static types for speed (native kernels)
- [ ] Rust-styled optional borrowed ownership
- [ ] Logic programming (Shen-compatible)
- [x] No *concealed* performance penalties: allocation and boxing are explicit and inspectable (`unsafe/` module), and every AOT kernel ships with a byte-parity gate — bulk paths that skip safety machinery (e.g. `array/push`'s memcpy missing the generational write barrier, fixed 2026-10) are bugs to fix, not features
- [x] Straightforward integration with existing C code
- [x] Lisp macros, compile-time scripting, helpful REPL
- [~] Threads and atomic references (threads shipped; atomics partial)
- [x] Async programming via fibers and the event loop
- [ ] Functional Reactive Programming
- [ ] Software-Transactional Memory
- [x] The actor model
- [ ] JVM/CLR/Neko targets (C target only)
- [ ] Clojure syntax compatibility (superseded: Bender syntax kept instead)

<br>

## Examples

See the examples directory for all provided example programs.

### Game of Life

```bender
# John Conway's Game of Life

(def- window
  (seq [x :range [-1 2]
         y :range [-1 2]
         :when (not (and (zero? x) (zero? y)))]
       [x y]))

(defn- neighbors
  [[x y]]
  (map (fn [[x1 y1]] [(+ x x1) (+ y y1)]) window))

(defn tick
  "Get the next state in the Game Of Life."
  [state]
  (def cell-set (frequencies state))
  (def neighbor-set (frequencies (mapcat neighbors state)))
  (seq [coord :keys neighbor-set
         :let [count (get neighbor-set coord)]
         :when (or (= count 3) (and (get cell-set coord) (= count 2)))]
      coord))

(defn draw
  "Draw cells in the game of life from (x1, y1) to (x2, y2)"
  [state x1 y1 x2 y2]
  (def cellset @{})
  (each cell state (put cellset cell true))
  (loop [x :range [x1 (+ 1 x2)]
         :after (print)
         y :range [y1 (+ 1 y2)]]
    (file/write stdout (if (get cellset [x y]) "X " ". ")))
  (print))

# Print the first 20 generations of a glider
(var *state* '[(0 0) (-1 0) (1 0) (1 1) (0 2)])
(for i 0 20
  (print "generation " i)
  (draw *state* -7 -7 7 7)
  (set *state* (tick *state*)))
```

### TCP Echo Server

```bender
# A simple TCP echo server using the built-in socket networking and event loop.

(defn handler
  "Simple handler for connections."
  [stream]
  (defer (:close stream)
    (def id (gensym))
    (def b @"")
    (print "Connection " id "!")
    (while (:read stream 1024 b)
      (printf " %v -> %v" id b)
      (:write stream b)
      (buffer/clear b))
    (printf "Done %v!" id)
    (ev/sleep 0.5)))

(net/server "127.0.0.1" "8000" handler)
```

### Windows FFI Hello, World!

```bender
# Use the FFI to popup a Windows message box - no C required

(ffi/context "user32.dll")

(ffi/defbind MessageBoxA :int
  [w :ptr text :string cap :string typ :int])

(MessageBoxA nil "Hello, World!" "Test" 0)
```

## Language Features

* 600+ functions and macros in the core library
* Built-in socket networking, threading, subprocesses, and file system functions.
* Parsing Expression Grammars (PEG) engine as a more robust Regex alternative
* Macros and compile-time computation
* Per-thread event loop for efficient IO (epoll/IOCP/kqueue)
* First-class green threads (continuations) as well as OS threads
* Erlang-style supervision trees that integrate with the event loop
* First-class closures
* Non-moving mark-sweep GC: slab pages carry owner, mixed and isolated state;
  per-fiber scoped minors coexist with global minors and majors. Small-object
  allocation has an inline bump fast path, and sweeping reuses a page lookup
  cache. Strict-proc slot reuse preserves isolation. An experimental small-array
  backing cell pool is opt-in at build and runtime with `BENDER_ARRAY_CELLS=1`.
  The generational minor-skip gate is currently inert, not an effective
  generational tracing optimization; see the [GC module map](docs/internals/gc-module-map.md)
  and [minor-skip analysis](docs/internals/gc-generational-minor-skip-design.md).
* Distributed as bender.c and bender.h for embedding into a larger program.
* Python-style generators (implemented as a plain macro)
* Mutable and immutable arrays (array/tuple); flat, fixed-length `tvec/`
  vectors support signed and unsigned 8–64-bit integers and f32/f64. They are
  GC-opaque: an AI-authored measurement found a major GC of a live 100M-element
  f64 vector took 0.25 ms versus 497 ms for a boxed array (commit `263264c25`).
  Native direct loads/stores are planned; access currently crosses the VM boundary.
* Defined shifts: number counts are masked to 5 bits, `int/s64` and `int/u64`
  counts to 6 bits. `brushift` on `int/s64` now shifts logically (a behavior
  change); see [shift semantics](docs/internals/vm-shift-semantics-options.md).
* Mutable and immutable hashtables (table/struct)
* Mutable and immutable strings (buffer/string)
* Tail recursion
* Interface with C functions and dynamically load plugins ("natives").
* Built-in C FFI for when the native bindings are too much work; `ffi/signature`
  accepts at most 32 arguments. Signature return-struct lifetime and foreign
  NaN handling have been fixed: foreign double bits, including shared-blob
  reads, are canonicalized when NaN so they cannot masquerade as tagged values.
* REPL development with debugger and inspectable runtime

## Documentation

* [JIT backends and internals](docs/jit.md): default ARM64, in-memory TinyCC,
  Clang dylibs, the live executor experiment, and the LLVM ORC research branch.
* [Pipeline macros in `bender/thread`](docs/bender-thread.md): optional
  nil-aware and conditional pipelines for the interpreter and AOT.
* Upstream Janet's [introduction](https://janet-lang.org/docs/index.html) and
  [core API](https://janet-lang.org/api/index.html) are useful starting points;
  Bender differs where its implementation and APIs have evolved.

Documentation is also available locally in the REPL.
Use the `(doc symbol-name)` macro to get API
documentation for symbols in the core library. For example,
```
(doc apply)
```
shows documentation for the `apply` function.

To get a list of all bindings in the default
environment, use the `(all-bindings)` function. You
can also use the `(doc)` macro with no arguments if you are in the REPL
to show bound symbols.

## Source

The Bender fork is available on [GitHub](https://github.com/metacritical/Bender).
Its upstream is [Janet](https://github.com/janet-lang/janet).

## Spork and JPM

Spork and JPM are optional upstream Janet companion projects; compatibility
with this fork is not guaranteed. The Makefile's optional installation targets
still reference Bender-specific hosting and may not work.

Upstream [Spork](https://github.com/janet-lang/spork) provides utility
modules and tools; [JPM](https://github.com/janet-lang/jpm) is Janet's older
package manager. Consult those projects for their current requirements.

## Building

When building from source, for stability, please use the latest tagged release. For
example, run `git checkout $(git describe --tags --abbrev=0)` after cloning but
before building. For the latest development, build directly on the master
branch. The master branch is not-necessarily stable as most Bender development
happens directly on the master branch.

### macOS and Unix-like

The Makefile is non-portable and requires GNU-flavored make.

```sh
cd somewhere/my/projects/bender
make
make test
make repl
make install
```

Find out more about the available make targets by running `make help`.

### Alpine Linux

To build a statically-linked build of Bender, Alpine Linux + MUSL is a good
combination. Bender can also be built inside a docker container or similar in
this manner. This is a great way to try Bender without committing to a full
install or needing to customize the default install.

```sh
docker run -it --rm alpine /bin/ash
$ apk add make gcc musl-dev git
$ git clone https://github.com/metacritical/Bender.git bender
$ cd bender
$ make -j10
$ make test
$ make install
```

Note that for a true statically-linked binary with MUSL, one needs to add `-static` to the Makefile flags. This
will also disable runtime loading of native modules (plugins) as well as the FFI.

### 32-bit Haiku

32-bit Haiku build instructions are the same as the UNIX-like build instructions,
but you need to specify an alternative compiler, such as `gcc-x86`.

```sh
cd somewhere/my/projects/bender
make CC=gcc-x86
make test
make repl
make install
```

### FreeBSD

FreeBSD build instructions are the same as the UNIX-like build instructions,
but you need `gmake` to compile.

```sh
cd somewhere/my/projects/bender
gmake
gmake test
gmake repl
gmake install
```

### NetBSD

NetBSD build instructions are the same as the FreeBSD build instructions.

### illumos

Building on illumos is exactly the same as building on FreeBSD.

### Windows

1. Install [Visual Studio](https://visualstudio.microsoft.com/thank-you-downloading-visual-studio/?sku=Community&rel=15#) or [Visual Studio Build Tools](https://visualstudio.microsoft.com/thank-you-downloading-visual-studio/?sku=BuildTools&rel=15#).
2. Run a Visual Studio Command Prompt (`cl.exe` and `link.exe` need to be on your PATH) and `cd` to the directory with Bender.
3. Run `build_win` to compile Bender.
4. Run `build_win test` to make sure everything is working.

To build an `.msi` installer executable, in addition to the above steps, you will have to:

5. Install, or otherwise add to your PATH the [WiX 3.14 Toolset](https://github.com/wixtoolset/wix3/releases).
6. Run `build_win dist`.

Now you should have an `.msi`. You can run `build_win install` to install the `.msi`, or execute the file itself.

### Meson

Bender also has a build file for [Meson](https://mesonbuild.com/), a cross-platform build
system. Although Meson has a Python dependency, Meson is a very complete build system that
is maybe more convenient and flexible for integrating into existing pipelines.
Meson also provides much better IDE integration than Make or batch files, as well as support
for cross-compilation.

For the impatient, building with Meson is as follows. The options provided to
`meson setup` below emulate Bender's Makefile.

```sh
git clone https://github.com/metacritical/Bender.git bender
cd bender
meson setup build \
          --buildtype release \
          --optimization 2 \
          --libdir /usr/local/lib \
          -Dgit_hash=$(git log --pretty=format:'%h' -n 1)
ninja -C build

# Run the binary
build/bender

# Installation
ninja -C build install
```

## Development

Bender can be hacked on with pretty much any environment you like, but an
environment that understands Meson out of the box will likely yield the easiest
setup.

## Installation

If you just want to try out the language, you don't need to install anything.
In this case you can also move the `bender` executable wherever you want on
your system and run it.  However, for a fuller setup, please see the
[upstream Janet introduction](https://janet-lang.org/docs/index.html) for background,
noting that Bender differs from Janet.

## Usage

A REPL is launched when the binary is invoked with no arguments. Pass the `-h` flag
to display the usage information. Individual scripts can be run with `./bender myscript.ben`.

If you are looking to explore, you can print a list of all available macros, functions, and constants
by entering the command `(all-bindings)` into the REPL.

```
$ bender
Bender 1.43.0-dev ... - '(doc)' for help
bender:1:> (+ 1 2 3)
6
bender:2:> (print "Hello, World!")
Hello, World!
nil
bender:3:> (os/exit)
$ bender -h
usage: bender [options] script args...
...
```

If installed, you can also run `man bender` to get usage information.

## Embedding

Bender can be embedded in a host program very easily. The normal build
will create a file `build/c/bender.c`, a C source code file that
that contains the amalgamated source to Bender. This file, along with
`src/include/bender.h` and `src/conf/benderconf.h`, can be dragged into any C
project and compiled into it. Bender should be compiled with `-std=c99`
on most compilers, and will need to be linked to the math library, `-lm`, and
the dynamic linker, `-ldl`, if one wants to be able to load dynamic modules. If
there is no need for dynamic modules, add the define
`-DBENDER_NO_DYNAMIC_MODULES` to the compiler options.

See the [upstream Janet embedding guide](https://janet-lang.org/capi/embedding.html)
for background, accounting for Bender's API and implementation differences.

## Discussion

For this fork, use the [Bender repository](https://github.com/metacritical/Bender).

## FAQ

### How fast is it?

It depends on the workload. Bender combines an interpreter with optional PGO
and native AOT for selected hot kernels and regions, not whole programs.
Native code can lose to plain AOT when guards, VM exits or unsupported operations
outweigh its savings. See [Benchmarks](#benchmarks-where-bender-stands-today)
for comparisons rather than assuming a universal speedup.

The non-moving collector has per-fiber scoped minors as well as global minors
and majors within a VM; separate lane VMs have separate heaps. Scoped
collection does not imply that every collection is independent of the global
live set. Cross-lane captured values are generally copied, while explicit
threaded carriers provide sharing; see [lanes and captured state](docs/internals/lanes-and-captured-state.md).

YMMV.

### Where is (favorite feature from other language)?

It may exist, it may not. If you want to propose a major language feature, go ahead and open an issue, but
it will likely be closed as "will not implement". Often, such features make one usecase simpler at the expense
of 5 others by making the language more complicated.

### Is there a language spec?

There is no separate formal Bender language specification; see the repository
and the upstream Janet documentation, noting fork differences.

### Is this Scheme/Common Lisp? Where are the cons cells?

Nope. There are no cons cells here.

### Is this a Clojure port?

No. It's similar to Clojure superficially because I like Lisps and I like the aesthetics.
Internally, Bender is not at all like Clojure, Scheme, or Common Lisp.

### Are the immutable data structures (tuples and structs) implemented as hash tries?

No. They are immutable arrays and hash tables. Don't try and use them like Clojure's vectors
and maps, instead they work well as table keys or other identifiers.

### Can I do object-oriented programming with Bender?

To some extent, yes. However, it is not the recommended method of abstraction, and performance may suffer.
That said, tables can be used to make mutable objects with inheritance and polymorphism, where object
methods are implemented with keywords.

```clj
(def Car @{:honk (fn [self msg] (print "car " self " goes " msg)) })
(def my-car (table/setproto @{} Car))
(:honk my-car "Beep!")
```

### Why can't we add (feature from Clojure) into the core?

Usually, one of a few reasons:
- Often, it already exists in a different form and the Clojure port would be redundant.
- Clojure programs often generate a lot of garbage and rely on the JVM to clean it up.
  Bender does not run on the JVM and has a more primitive garbage collector.
- We want to keep the Bender core small. With Lisps, a feature can usually be added as a library
  without feeling "bolted on", especially when compared to ALGOL-like languages. Adding features
  to the core also makes it a bit more difficult to keep Bender maximally portable.

### Can I bind to Rust/Zig/Go/Java/Nim/C++/D/Pascal/Fortran/Odin/Jai/(Some new "Systems" Programming Language)?

Probably, if that language has a good interface with C. But the programmer may need to do
some extra work to map Bender's internal memory model to that of the bound language. Bender
also uses `setjmp`/`longjmp` for non-local returns internally. This
approach is out of favor with many programmers now and doesn't always play well with other languages
that have exceptions or stack-unwinding.

### Why is my terminal spitting out junk when I run the REPL?

Make sure your terminal supports ANSI escape codes. Most modern terminals will
support these, but some older terminals, Windows consoles, or embedded terminals
will not. If your terminal does not support ANSI escape codes, run the REPL with
the `-n` flag, which disables color output. You can also try the `-s` flag if further issues
ensue.

## Why is it called "Bender"?

Bender is named after Bender Bending Rodríguez from *Futurama*.
