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

A fresh full panel on a quiet machine is pending; the 7 December figures below
remain the reference.

### Microbenchmarks

Eight classic microbenchmarks (recursion, parsing, a user-defined function,
sorting, a scalar loop, matrix statistics, matrix multiply and formatted
output), ported to every language in the panel. Measured on 6 December 2026
at Bender `d7f733e77` on an Apple M2 Pro (16 GB, macOS). All languages are
pinned to **one thread**, and each number is the median of 5 process runs,
taking each run's fastest in-process repetition, in **milliseconds** (lower is
better). "Bender native AOT" is `bender --aot app.ben --native`; "Bender
interp." runs the source file in the bytecode VM.

| Row (ms) | C | Rust | Zig | Swift | Julia | Java | JavaScript | LuaJIT | SBCL | Python | Haxe HL/C | Bender interp. | **Bender native AOT** |
|:---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Fibonacci | 0.0192 | 0.0186 | 0.0192 | invalid | 0.0246 | 0.0467 | 0.0447 | 0.0430 | 0.0400 | 0.7442 | 0.0172 | 0.4870 | **0.0320** |
| Parse integers | 0.0601 | 0.0311 | 0.0580 | 0.0650 | 0.0432 | 0.2144 | 0.2158 | 0.0610 | 0.0870 | 0.4537 | 12.394 | 0.0750 | **0.0750** |
| Mandelbrot | 0.0391 | 0.0383 | 0.0381 | 0.0398 | 0.0409 | 0.0632 | 0.1144 | 0.0770 | 0.0470 | 2.788 | 0.0432 | 0.3900 | **0.0480** |
| Quicksort | 0.2499 | 0.2527 | 0.2480 | 0.2799 | 0.2591 | 0.4851 | 0.3948 | 0.3560 | 0.3240 | 8.924 | 0.3259 | 1.809 | **1.140** |
| Pi sum | 4.634 | 4.612 | 4.454 | 4.538 | 4.451 | 4.487 | 4.604 | 4.521 | 4.477 | 243.1 | 4.591 | 43.614 | **4.495** |
| Matrix statistics | 2.222 | 2.706 | 1.961 | 3.789 | 3.344 | 12.145 | 32.155 | 5.055 | 141.0 | 18.457 | 24.335 | 2.818† | **2.779†** |
| Matrix multiply | 42.920 | 42.987 | 43.883 | 47.995 | 41.957 | 137.3 | 1105.0 | 47.167 | 6054.4 | 12.321 | 857.8 | 20.837† | **20.857†** |
| Print to file | 8.186 | 2.726 | 8.236 | 11.201 | 5.802 | 7.656 | 4.080 | 5.325 | 6.309 | 29.614 | 387.4 | 10.716 | **11.927** |
| **Geomean vs C** | 1.00 | 0.82 | 0.98 | 1.18 | 1.00 | 2.13 | 3.03 | 1.34 | 3.65 | 11.64 | 6.38 | 3.39 | **1.33** |

Go is missing here because its port needs the gonum library, which was not
installed. Swift's Fibonacci is flagged invalid: the compiler optimised the
work away (median under 1 µs). † On 6 December Bender's `linalg` still spread big matrix work over several
cores, while every other language ran on one. Those two cells are not a fair
comparison: see the single-thread numbers below.

Peak memory (whole process, MiB):

| | C | Rust | Zig | Swift | Julia | Java | JavaScript | LuaJIT | SBCL | Python | Haxe HL/C | Bender interp. | **Bender native AOT** |
|:---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Peak RSS (MiB) | 28.8 | 29.0 | 28.8 | 94.5 | 361.9 | 164.6 | 148.0 | 142.0 | 111.4 | 82.0 | 25.0 | 97.2 | 94.7 |

#### Bender since that run (7 December, current `master`)

The table above predates several merged changes. Re-measured `--native`
numbers, all single-threaded (`BENDER_NUM_THREADS=1`, now the panel
default):

| Row (ms) | 6 Dec | Now | C | Change |
|:---|---:|---:|---:|:---|
| Quicksort | 1.140 | **0.36** | 0.250 | recursive native code with loops and arrays |
| Print to file | 11.927 | **6.8** | 8.186 | direct C calls from native code, fused formatting |
| Matrix statistics | 2.779† | **4.21** | 2.25 | now one thread, like the others |
| Matrix multiply | 20.857† | **89.7** | 40.3 | now one thread, like the others |

With these numbers Bender native AOT's geometric mean over the eight rows is
about **1.37× C**: just behind LuaJIT (1.34×) and Swift (1.18×), ahead of Java
(2.13×), JavaScript (3.03×) and SBCL (3.65×). It runs at C speed on pi sum, beats C on print to
file, and is within 1.2–1.7× of C on Fibonacci, parsing, Mandelbrot and
quicksort. Single-threaded matrix multiply (2.2× C) is the largest gap left;
a register-blocked kernel is planned.

### Extended suite

Eleven more programs, from the Programming Language Benchmarks and Haxe
benchmark collections, with each language's output checked. Times here are
**whole-process wall time in milliseconds**, so they include start-up and,
for Julia, JIT compilation. Same machine, date and commit as above; one
thread; median of 5 runs. `–` means no port, or a port that could not be
built or did not produce the expected output.

| Program (ms) | C | Rust | Zig | Go | Swift | Julia | Java | JavaScript | LuaJIT | Lua 5.5 | SBCL | Python | Haxe HL/C | Haxe HL/JIT | Bender interp. | **Bender native AOT** |
|:---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 244 | 323 | 316 | 349 | 437 | 577 | 175 | 273 | 575 | 1367 | 415 | 1145 | 4401 | 416 | 1790 | **1852** |
| merkletrees | 334 | 340 | 311 | 575 | 509 | 738 | 282 | 328 | 3230 | 3089 | 253 | 4278 | 8699 | 749 | 2022 | **1995** |
| nbody | 336 | 255 | 210 | 555 | 336 | 1062 | 498 | 570 | 668 | 12943 | 476 | 34166 | 586 | 1157 | 17865 | **10506** |
| spectral-norm | 296 | 295 | 295 | 304 | 305 | 915 | 443 | 694 | 357 | 12060 | – | 10500 | 316 | 1166 | 17443 | **4774** |
| fannkuch-redux | 180 | 153 | 205 | 47.6 | 173 | 831 | 276 | 383 | 294 | 2342 | – | 4804 | 3282 | 558 | 3362 | **1875** |
| nsieve | 292 | 300 | 281 | 293 | 281 | 803 | 438 | 525 | 1087 | 2398 | 936 | 10170 | 303 | 581 | 3483 | **2672** |
| lru | 342 | 549 | 194 | – | 724 | 1144 | 593 | 4850 | 8907 | 5488 | 1100 | 6915 | 1225 | 990 | 13491 | **12942** |
| coro-prime-sieve | 14.7 | 224 | 14.6 | 136 | 27.2 | 32215 | 707 | 336 | 62.7 | 123 | 50.0 | 321 | 25.5 | 26.8 | 229 | **222** |
| json-serde | 215 | 112 | 210 | 106 | 843 | 1074 | 652 | 196 | 507 | 726 | 330 | 288 | – | – | 1007 | **909** |
| sha256 | 205 | 214 | 186 | 204 | 209 | 842 | 337 | 461 | 283 | 8520 | 425 | 92595 | 1324 | 565 | 39437 | **18552** |
| opensimplex | 233 | 221 | 214 | 199 | 208 | 1043 | 376 | 526 | 301 | 8820 | 456 | 23694 | 251 | 360 | 8684 | **1906** |
| **Geomean vs C** | 1.00 | 1.24 | 0.91 | 1.16 | 1.39 | 6.10 | 2.00 | 2.51 | 2.96 | 14.54 | 1.94 | 26.94 | 3.85 | 2.43 | 22.17 | **13.95** |

Peak memory (MiB):

| Program (MiB) | C | Rust | Zig | Go | Swift | Julia | Java | JavaScript | LuaJIT | Lua 5.5 | SBCL | Python | Haxe HL/C | Haxe HL/JIT | Bender interp. | **Bender native AOT** |
|:---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| binarytrees | 5.4 | 9.6 | 9.7 | 18.7 | 13.7 | 241.8 | 149.1 | 197.5 | 64.8 | 49.2 | 122.1 | 22.0 | 10.1 | 15.7 | 438.0 | **438.6** |
| merkletrees | 13.5 | 13.6 | 17.8 | 27.8 | 21.7 | 244.0 | 162.2 | 131.6 | 85.5 | 73.4 | 136.6 | 82.8 | 26.1 | 29.7 | 690.9 | **723.2** |
| nbody | 1.4 | 1.5 | 1.6 | 3.7 | 5.7 | 252.2 | 47.2 | 45.3 | 1.9 | 1.7 | 40.5 | 14.5 | 2.2 | 4.1 | 6.1 | **5.7** |
| spectral-norm | 1.5 | 1.6 | 1.7 | 4.2 | 5.7 | 235.2 | 47.3 | 44.9 | 2.0 | 1.9 | – | 23.7 | 2.6 | 4.3 | 6.0 | **5.7** |
| fannkuch-redux | 1.4 | 1.5 | 1.6 | 4.1 | 1.8 | 224.0 | 43.9 | 42.8 | 2.0 | 1.7 | – | 14.1 | 2.5 | 4.2 | 5.9 | **5.5** |
| nsieve | 69.8 | 69.9 | 70.1 | 72.5 | 54.6 | 220.0 | 116.4 | 111.5 | 703.0 | 954.6 | 589.2 | 479.0 | 60.8 | 43.0 | 74.5 | **74.0** |
| lru | 1.4 | 1.7 | 3.3 | – | 5.8 | 246.5 | 276.8 | 72.0 | 3.2 | 2.8 | 365.5 | 15.0 | 2.5 | 4.2 | 7.9 | **7.5** |
| coro-prime-sieve | 1.5 | 3.8 | 1.7 | 8.0 | 5.8 | 227.3 | 115.8 | 62.7 | 3.2 | 3.8 | 40.4 | 26.1 | 2.4 | 4.1 | 31.4 | **31.0** |
| json-serde | 53.1 | 135.2 | 61.2 | 31.3 | 54.1 | 335.2 | 315.0 | 94.2 | 62.2 | 56.5 | 114.0 | 68.9 | – | – | 94.5 | **96.1** |
| sha256 | 4.0 | 4.2 | 4.5 | 9.8 | 9.0 | 256.9 | 53.4 | 104.4 | 13.0 | 20.6 | 50.6 | 22.6 | 12.4 | 14.7 | 30.8 | **30.8** |
| opensimplex | 1.4 | 1.5 | 1.7 | 3.7 | 5.6 | 229.1 | 47.0 | 46.2 | 2.1 | 1.7 | 94.8 | 14.2 | 2.5 | 4.3 | 7.5 | **6.8** |

Where Bender stands here: native AOT is 2–5× faster than the Bender
interpreter on numeric programs (opensimplex, spectral-norm, sha256), but
still far behind compiled languages on integer-heavy code (sha256, about 90×
C), on lru (hash tables), and on the allocation-heavy tree programs, which
also use 50–80× C's memory. Those are the next targets (integer typing, and a
dedicated phase for tree allocation and GC memory).

Full tables (all six Bender modes, ratios, spreads, toolchain versions and
build status) are in [bench/micro/results/2026-12-06](bench/micro/results/2026-12-06/table.md),
with [comparability notes](bench/micro/results/2026-12-06/comparability.md)
and the raw [results.json](bench/micro/results/2026-12-06/results.json).
To reproduce on your machine: `bench/micro/bench-all` (it builds Bender with
a plain `make` and every installed language, then prints these tables).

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

1. **Integer typing** for bit-heavy code such as sha256.
2. **A register-blocked matrix kernel** for single-threaded matrix multiply.
3. **x86-64 loop strips**, so Linux and Windows PCs get the same native loops
   as arm64.
4. **Tree allocation and GC memory**: smaller nodes, cheaper allocation from
   native code, and a GC pause histogram, aimed at the binarytrees and
   merkletrees gap and at games.
5. **GPU and accelerator backends**, then an **interpreter JIT** that reuses
   the AOT analysis so plain `bender app.ben` gets native speed too.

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

## Clojure-style Bender

*AI-authored (agent-implemented) under the project owner's direction.* Bender
reads like Clojure where that costs nothing: `defn` with multiple arities,
destructuring with `:keys`/`:as`, `->`/`->>`, `map`/`filter`/`reduce`,
`declare`, and `adjust`/`adjust-in` as the immutable update (Bender's `update`
keeps mutating tables, so the Clojure behaviour has a different name). Lookup
works both as `(m :k)` and `(get m :k)`. Nothing that existed changed meaning;
see [Clojure-style forms](docs/clojure-style.md) for the full table.

```clojure
(declare total)

(defn greet
  ([] (greet "world"))
  ([name] (string "hello, " name))
  ([name & more] (string (greet name) " and " (string/join more ", "))))

(defn summarize [{:keys [name scores] :as person}]
  (let [[best & rest] (sort-by - scores)]
    (assoc person :best best :others (length rest) :total (total scores))))

(defn total [xs] (reduce + 0 xs))

(def people [{:name "ada" :scores [3 9 4]} {:name "bob" :scores [7 2]}])

(print (greet))
(print (greet "ada" "bob" "cy"))
(pp (map summarize people))
(pp (->> (range 10) (filter odd?) (map |(* $ $)) (reduce + 0)))
(pp (-> {:a {:b 1}} (adjust-in [:a :b] + 41) (get :a)))
(def m {:k 1})
(pp [(m :k) (get m :k) (adjust m :k inc) m])
```

Output:

```
hello, world
hello, ada and bob, cy
@[{:best 9 :name "ada" :others 2 :scores (3 9 4) :total 16} {:best 7 :name "bob" :others 1 :scores (7 2) :total 9}]
165
{:b 42}
(1 1 {:k 2} {:k 1})
```

## Self tail calls compile to loops

*AI-authored (agent-implemented).* There is no `recur`. A function that calls
itself in tail position is compiled to parameter moves plus a jump, so it runs
at `while`-loop speed in the VM and in native AOT code, and it stays
preemptible like any loop:

```clojure
(defn sum-to [n]
  ((fn go [i acc] (if (> i n) acc (go (+ i 1) (+ acc i)))) 1 0))
(print (sum-to 100))   # 5050
```

Measured: a native AOT 1e8-iteration self-recursive loop went from 1.65 s to
0.086 s, and the VM at 1e7 iterations from 0.137 s to 0.050 s. If a closure
captures the function's frame the compiler falls back to a real tail call, so
the meaning never changes. The rewrite only applies to plain symbol
parameters and an exact-arity call; details are in the header of
`src/core/compile_selftail.c`.

## Examples

See the examples directory for all provided example programs. The snippets are
Bender; GitHub uses Clojure syntax highlighting for them.

### Game of Life

```clojure
# John Conway's Game of Life, in Clojure style

(def window
  (seq [x :range [-1 2] y :range [-1 2] :when (not (and (zero? x) (zero? y)))] [x y]))

(defn neighbors [[x y]]
  (map (fn [[dx dy]] [(+ x dx) (+ y dy)]) window))

(defn tick
  "Get the next state in the Game Of Life."
  [state]
  (let [alive (frequencies state)
        counts (frequencies (mapcat neighbors state))]
    (->> (pairs counts)
         (filter (fn [[cell n]] (or (= n 3) (and (alive cell) (= n 2)))))
         (map first))))

(defn draw
  "Draw cells in the game of life from (x1, y1) to (x2, y2)"
  [state x1 y1 x2 y2]
  (let [alive (frequencies state)]
    (doseq [y (range y1 (inc y2))]
      (print (string/join (map (fn [x] (if (alive [x y]) "X " ". ")) (range x1 (inc x2))) "")))
    (print)))

# Print the first 3 generations of a glider
((fn gen [state i]
   (when (< i 3)
     (print "generation " i)
     (draw state -3 -3 3 3)
     (gen (tick state) (inc i))))
 [[0 0] [-1 0] [1 0] [1 1] [0 2]] 0)
```

### TCP Echo Server

```clojure
# A simple TCP echo server using the built-in socket networking and event loop.

(defn handler
  "Echo everything a client sends back to it."
  [stream]
  (defer (:close stream)
    (let [id (gensym) b @""]
      (print "Connection " id "!")
      (while (:read stream 1024 b)
        (printf " %v -> %v" id b)
        (:write stream b)
        (buffer/clear b))
      (printf "Done %v!" id)
      (ev/sleep 0.5))))

(net/server "127.0.0.1" "8000" handler)
```

### Windows FFI Hello, World!

```clojure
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
```clojure
(doc apply)
```
shows documentation for the `apply` function.

To get a list of all bindings in the default
environment, use the `(all-bindings)` function. You
can also use the `(doc)` macro with no arguments if you are in the REPL
to show bound symbols.

A self-documenting `bender doc` generator (RDoc-style, with a Clojure-style
example for each function) is coming; it is not published yet.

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

`make test` runs the test suites in parallel, using all cores by default. Set
`TEST_JOBS=N` to choose the job count; `TEST_JOBS=1` runs serially (passing an
explicit `-j` to `make` also wins).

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

```clojure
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
