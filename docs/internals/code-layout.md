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
The section is page-aligned: either `run_vm` itself carries a 4096-byte
alignment (`BENDER_HOT_ENTRY`, phase 0), or a page-aligned dead pad sits in
front of it (see the entry phase below). Each hot function therefore sits at
a fixed page offset that depends only on the hot functions themselves. The
size of the rest of the runtime, the AOT image's own code and the
executable's load commands no longer move it. The section costs under one
page of padding. No linker flags are involved, so every link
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

**Entry phase** (`BENDER_HOT_ENTRY_PHASE` in `src/core/layout.h`). `run_vm`
starts at this byte offset within its page. A non-zero phase is made by
`BENDER_HOT_ENTRY_PAD_HERE` in `src/core/vm.c`: a never-called, page-aligned
function of exactly that many bytes, emitted in the hot section directly in
front of `run_vm`. The hot functions emitted after `run_vm` shift with it;
the ones before it do not. The phase decides which class of the
8-byte-period effect each opcode handler's jump target falls in, and that
is per handler: a 4-byte shift moves every handler to the other class, so
it speeds up the programs whose hot handlers were slow and slows down the
programs whose hot handlers were fast.

For `run_vm` as of master ab3469df on an Apple M2 Pro (AI-authored
measurements in `tmp/layout-phase-gate/` in the main checkout), every phase
= 4 (mod 8) made mandelbrot img about 0.8% faster than phase 0 (that
recovers its 0.4% cost of pinning) but made revcomp img about 0.8% slower,
and most also slowed k-nucleotide img, by up to 1.4%. The candidate gated
against master (phase 52) also cost ttfx-wipe AB 1.1% and spectralnorm AB
0.3%. No phase recovered mandelbrot without a regression elsewhere, so the
default stays 0 on every target. `-DBENDER_HOT_ENTRY_PHASE=N` (a multiple of 4
below 4096) overrides it.

**Re-run the probe when `run_vm` changes.** The phase is a property of
`run_vm`'s current code, not a portable constant. A change that moves
`run_vm`'s later handlers by 4 bytes (any odd number of instructions added or
removed ahead of them) can flip the class, so a feature that changes
`run_vm` should re-run `bench/layout-phase-probe.sh OUTDIR` on a quiet
machine and update the constant only if a phase is better with no cell
credibly slower:

    TTFX=/path/to/ttfx bench/layout-phase-probe.sh /tmp/phase-probe-new

It copies the working tree, rebuilds the runtime once per phase (default
0, 4, ..., 60), checks every runtime's and image's `run_vm` page offset,
builds the workload images (by default mandelbrot, nbody, regex-redux, and
with `TTFX` set ttfx expand/wipe plain images and a five-effect PGO native
image; `WORKS` adds revcomp, k-nucleotide, binary-trees, fannkuch, fasta,
spectralnorm and some native images; include revcomp and k-nucleotide,
which moved the other way last time), and
prints a table of paired cycles ratios against phase 0 with bootstrap 95%
CIs. Pick the phase that is best overall with no cell credibly slower, and
gate the change against master with a phase-0 build of the same source as
the layout control.

**Cache-line pins** (`BENDER_HOT_LINE` in `src/core/layout.h`). The hot
functions emitted *before* `run_vm` sit at `run_vm` minus the sizes of the
hot functions between them, so a size change in one of those moves them.
The records step 3 gate (2026-12-12, AI-authored measurement) caught one:
`bender_get`, `bender_in`, `bender_put`, `bender_next_impl` and
`bender_lengthv` grew and `bender_native_array_put_fast` shrank, a net
-100 bytes, which moved `bender_fiber_funcframe` from offset 20 to 56 in
its cache line. Its code was byte-identical, but its samples in native
binarytrees rose from 97 to 155, and native binarytrees and merkletrees
were 3.3% and 4.7% slower. With `BENDER_HOT_LINE` (64-byte alignment) on
`bender_fiber_funcframe` the same build measured 0.995x and 1.006x against
master. Add the pin only to a function whose sensitivity has been measured
this way.

## Probe and gate

- `-DBENDER_LAYOUT_PAD=N` inserts N bytes of dead text in front of `run_vm`
  (in `.text`, outside the hot region). It is inert by default. A probe
  build is a layout control for gates: if a feature's effect is smaller than
  the spread across probe builds, it is not established.
- `make test-run-vm-inline` (part of `make test`) disassembles `run_vm` and
  fails if it calls any helper listed in `test/run-vm-inline-must-inline.txt`
  (the allocator fast paths and `bender_check_can_resume`), which means clang
  stopped inlining it. It prints `run_vm`'s size and out-of-line call count,
  and skips non-clang, `-O0`, and cross builds.
- `make test-layout` (part of `make test`) checks that `run_vm`'s address
  mod 4096 equals `BENDER_HOT_ENTRY_PHASE` (the default for the binary's
  target, or a `-DBENDER_HOT_ENTRY_PHASE=N` in the build flags) and, on Mach-O, that every `BENDER_HOT` function in the binary
  is in the hot section (on ELF only `run_vm`'s page offset is checked). It is
  skipped for cross builds (`RUN` set). With `BENDER_NO_AMALG=1` each
  translation unit gets its own hot section, so only `run_vm` stays pinned.

## Limits

The region pins hot code against changes *outside* it. A change to a hot
function still moves the hot functions emitted after it, and a change inside
`run_vm` still moves its later opcode handlers by 4-byte steps. That
8-byte-period effect (about 0.7%) is a real property of the new code, not
noise, but gates should know it exists, and the entry phase only fixes it
for the `run_vm` it was tuned on. Data placement is not pinned, and
neither are the generated kernels of `--native` images, which sit in the
image's own `.text`. A function that becomes hot and is not in the set
floats as before.
