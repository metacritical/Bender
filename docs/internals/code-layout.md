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
- With every jump target 8-byte aligned, a second effect remains: moving the
  whole runtime by 64 or 128 bytes changes mandelbrot by about 1%, while
  moving it by 4096 bytes changes nothing. Speed also depends on the
  absolute address modulo the page, in cache-line steps (consistent with
  branch-predictor or fetch structures indexed by low address bits). No
  function-alignment flag removes that.
- `-falign-functions=64` alone fixes only the first effect, grows text by
  about 9%, and made ttfx-wipe up to 1.4% slower.
- Aligning every jump-only block to 8 bytes
  (`-mllvm -align-all-nofallthru-blocks=3`) was tried and dropped. It changes
  the layout of every function in the amalgamation and moved other
  interpreters the wrong way: the PEG matcher was 8.8% slower on
  regex-redux, and revcomp 1.4% slower.

## Mechanism

**Hot text region** (`src/core/layout.h`). `BENDER_HOT` places a function in
a dedicated text section: `__TEXT,__text_hot` on Mach-O, or `.text.hot` on
ELF, which the GNU default linker script groups at the start of `.text`.
`run_vm` also carries `BENDER_HOT_ENTRY`, a 4096-byte alignment, which makes
the whole section page-aligned. Each hot function therefore sits at a fixed
page offset that depends only on the hot functions themselves. The size of
the rest of the runtime, the AOT image's own code and the executable's load
commands no longer move it. `run_vm` is always at page offset 0. The section
costs under one page of padding. No linker flags are involved, so every link
of `libbender.a` (AOT images, embedders) gets the region. PE/COFF and
non-GNU compilers get the default placement. `-DBENDER_NO_HOT_TEXT` turns the
region off, for measurements.

The hot set is the union of the top functions in Time Profiler samples of
the ttfx effects (plain and native AB images) and the Benchmarks Game
programs:

- `run_vm`, the fiber call-frame and resume paths;
- table, struct and dictionary lookup;
- `bender_in`, `get`, `put`, `next` and `lengthv`;
- hashing and equality;
- the GC allocator, write barrier, slab lookup, mark and sweep;
- the PEG matcher `peg_rule` and `bender_buffer_extra`;
- the native-executor trampoline and helpers.

To add a function, put one `BENDER_HOT` token on its definition. Keep the
set small: everything in it shares the hot pages.

## Probe and gate

- `-DBENDER_LAYOUT_PAD=N` inserts N bytes of dead text in front of `run_vm`
  (in `.text`, outside the hot region). It is inert by default. A probe
  build is a layout control for gates: if a feature's effect is smaller than
  the spread across probe builds, it is not established.
- `make test-layout` (part of `make test`) checks that `run_vm` is
  page-aligned and, on Mach-O, that every `BENDER_HOT` function in the binary
  is in the hot section (on ELF only `run_vm`'s alignment is checked). It is
  skipped for cross builds (`RUN` set). With `BENDER_NO_AMALG=1` each
  translation unit gets its own hot section, so only `run_vm` stays pinned.

## Limits

The region pins hot code against changes *outside* it. A change to a hot
function still moves the hot functions emitted after it, and a change inside
`run_vm` still moves its later opcode handlers by 4-byte steps. That
8-byte-period effect (about 0.7%) is a real property of the new code, not
noise, but gates should know it exists. Data placement is not pinned, and
neither are the generated kernels of `--native` images, which sit in the
image's own `.text`. A function that becomes hot and is not in the set
floats as before.
