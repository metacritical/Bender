# Hot-path code placement

AI-authored design note for the layout-hardening change (agent-implemented;
the problem statement and acceptance criteria came from the project owner).
Measurements and raw data: `tmp/layout-hardening/FINDINGS.md` in the main
checkout.

## Problem

Unrelated runtime changes moved the interpreter's code, and whole-program
time moved with it by 1-4% with identical instructions retired. Two cases
were on record: a 36-byte change in `native_structure_matches` that cost
about 4% on the native ttfx images, and the bytecode increment 3 runtime,
whose `run_vm` is byte-identical to master's yet ran ttfx, nbody and
mandelbrot plain images 0.7-1.7% slower. Gates could not tell a codegen
improvement from a placement accident.

## Why placement matters here

- The interpreter is front-end bound. xctrace's CPU Bottlenecks counters on
  the mandelbrot image: about 51.5% useful issue slots and 47% lost to
  instruction delivery.
- Moving `run_vm` in 4-byte steps (an inert probe function of N bytes in
  front of it, `-DBENDER_LAYOUT_PAD=N`) gives two speed levels with an
  8-byte period, about 0.7% apart: the alignment of the opcode-handler jump
  targets within fetch groups matters.
- After 8-byte target alignment, a further effect remains: moving the whole
  runtime by 64 or 128 bytes changes mandelbrot by about 1%, while moving it
  by 4096 bytes changes nothing. That is a dependence on the absolute
  address modulo the page, in cache-line steps (consistent with branch
  predictor or fetch structures indexed by low address bits), and no
  function-alignment flag removes it.
- `-falign-functions=64` alone fixes only the first effect, grows text by
  8.6%, and made ttfx-wipe up to 1.4% slower.

## Mechanism

1. **Hot text region** (`src/core/layout.h`). `BENDER_HOT` places a function
   in a dedicated text section: `__TEXT,__text_hot` on Mach-O, `.text.hot`
   on ELF (the GNU default linker script groups it at the start of
   `.text`). `run_vm` also carries `BENDER_HOT_ENTRY`, a 4096-byte
   alignment, which makes the whole section page-aligned. Each hot function
   therefore sits at a fixed page offset that depends only on the hot
   functions themselves, not on the size of the rest of the runtime, the
   AOT image's own code, or the executable's load commands. `run_vm` is
   always at page offset 0. The section costs at most one page of padding.
   PE/COFF and non-GNU compilers get the default placement.
   `-DBENDER_NO_HOT_TEXT` turns the region off for measurements.
2. **Jump-target alignment** (`LAYOUT_CFLAGS` in the Makefile, the same flag
   in `meson.build`). On clang/AArch64,
   `-mllvm -align-all-nofallthru-blocks=3` aligns every branch target that
   is only reached by a jump (each opcode handler, among others) to 8
   bytes. The padding is never executed. Text grows by about 2.6%. GCC and
   other targets keep their defaults. Override with `LAYOUT_CFLAGS=` to
   measure without it.

The hot set is the union of the top functions in Time Profiler samples of
the ttfx effects (plain and native AB images) and the Benchmarks Game
programs: `run_vm`, the fiber call-frame and resume paths, table, struct and
dictionary lookup, `bender_in` / `get` / `put` / `next`, hashing and
equality, the GC allocator, write barrier, slab lookup, mark and sweep, and
the native-executor trampoline and helpers. Add a function with one
`BENDER_HOT` token on its definition. Keep the set small: everything in it
shares the hot pages.

## Probe and gate

- `-DBENDER_LAYOUT_PAD=N` inserts N bytes of dead text in front of `run_vm`
  (in `.text`, outside the hot region). It is inert by default. A probe
  build is a layout control for gates: if a feature's effect is smaller than
  the spread across probe builds, it is not established.
- `make test-layout` (part of `make test`) checks that `run_vm` is
  page-aligned and that every `BENDER_HOT` function in the binary is in the
  hot section.

## Limits

The region pins hot code against changes *outside* it. A change to a hot
function still moves the hot functions emitted after it within the region,
and the 8-byte target alignment then bounds what that can do to the
handlers. Data placement and the generated code of `--native` images are
not pinned.
