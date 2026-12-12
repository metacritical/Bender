/*
* Copyright (c) 2026 Calvin Rose and contributors
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

/* AI-authored: code-placement controls for the interpreter hot path. See
 * docs/internals/code-layout.md for the measurements behind them. */

#ifndef BENDER_LAYOUT_H_defined
#define BENDER_LAYOUT_H_defined

/* Hot text region. The interpreter's speed depends on the absolute address
 * of its hot code modulo the page size, not only on the code itself, so an
 * unrelated size change anywhere earlier in the program used to move
 * run_vm and its helpers and swing whole-program time by 1-4% with
 * identical instructions retired. BENDER_HOT places a function in a
 * dedicated text section that holds only the hot path; BENDER_HOT_ENTRY
 * (run_vm only) aligns it to a page, which makes the whole section
 * page-aligned. Every hot function then sits at a fixed page offset that
 * depends only on the hot functions themselves, wherever the rest of the
 * runtime, the AOT image code or the executable header put the section.
 *
 * Mach-O (ld64) appends __TEXT,__text_hot after __text; ELF linkers with
 * the GNU default script group .text.hot at the start of .text. Other
 * object formats (PE/COFF) and compilers without GNU attributes get the
 * default placement, as before. -DBENDER_NO_HOT_TEXT turns both macros
 * off, for measuring the unpinned layout. */
#if !defined(BENDER_NO_HOT_TEXT) && defined(__GNUC__) && defined(__APPLE__) && defined(__MACH__)
#define BENDER_HOT_SECTION "__TEXT,__text_hot,regular,pure_instructions"
#elif !defined(BENDER_NO_HOT_TEXT) && defined(__GNUC__) && defined(__ELF__)
#define BENDER_HOT_SECTION ".text.hot"
#endif

/* Entry phase: run_vm's byte offset within its page. Whole-program time
 * also depends on where run_vm's opcode-handler jump targets fall within
 * fetch groups (an 8-byte-period effect of about 0.7% on Apple M-series),
 * so a page-aligned run_vm is not automatically in the fast phase. The
 * value is a measured property of run_vm's current code on the machine it
 * was tuned on (Apple arm64), not a portable constant: re-run
 * bench/layout-phase-probe.sh whenever run_vm changes, and update it (see
 * docs/internals/code-layout.md). Other targets keep phase 0. It must be a
 * multiple of 4 below 4096; -DBENDER_HOT_ENTRY_PHASE=N overrides it for
 * the probe, and make test-layout asserts run_vm's address mod 4096.
 *
 * Current Apple arm64 value: 0, probed on an Apple M2 Pro for run_vm as of
 * master ab3469df. Every phase = 4 (mod 8) made mandelbrot about 0.8%
 * faster but revcomp about 0.8% slower, and most also slowed k-nucleotide
 * (up to 1.4%); the 52 candidate also cost ttfx-wipe AB 1.1% in the gate.
 * No phase was a net win without a regression, so 0 stays
 * (tmp/layout-phase-gate in the main checkout). */
#ifndef BENDER_HOT_ENTRY_PHASE
#if defined(__APPLE__) && defined(__aarch64__)
#define BENDER_HOT_ENTRY_PHASE 0
#else
#define BENDER_HOT_ENTRY_PHASE 0
#endif
#endif
#if (BENDER_HOT_ENTRY_PHASE) < 0 || (BENDER_HOT_ENTRY_PHASE) >= 4096 || (BENDER_HOT_ENTRY_PHASE) % 4 != 0
#error "BENDER_HOT_ENTRY_PHASE must be a multiple of 4 in [0, 4096)"
#endif

/* BENDER_HOT_LINE: start a hot function on a 64-byte cache line. The hot
 * functions emitted before run_vm in the hot section float with the sizes
 * of the hot functions between them and run_vm, so a size change in, say,
 * bender_in or bender_put moved bender_fiber_funcframe's offset within its
 * cache line (20 -> 56) and cost native binarytrees/merkletrees 3-5% with
 * identical code (records step 3 gate, docs/internals/code-layout.md).
 * Pinning the line offset removes that dependence for the function that
 * carries it. Use it only on measured-sensitive hot functions. */
#if !defined(BENDER_NO_HOT_TEXT) && defined(__GNUC__)
#define BENDER_HOT_LINE __attribute__((aligned(64)))
#else
#define BENDER_HOT_LINE
#endif

#ifdef BENDER_HOT_SECTION
#define BENDER_HOT __attribute__((section(BENDER_HOT_SECTION)))
#if (BENDER_HOT_ENTRY_PHASE) == 0
#define BENDER_HOT_ENTRY __attribute__((aligned(4096)))
#define BENDER_HOT_ENTRY_PAD_HERE(name)
#else
/* A never-called, page-aligned function of exactly PHASE bytes of dead
 * text, emitted directly in front of run_vm in the hot section. run_vm
 * (4-byte function alignment on arm64) follows it at that page offset. */
#define BENDER_HOT_ENTRY
#define BENDER_HOT_PHASE_STR_(x) #x
#define BENDER_HOT_PHASE_STR(x) BENDER_HOT_PHASE_STR_(x)
#define BENDER_HOT_ENTRY_PAD_HERE(name) \
    __attribute__((used, noinline, naked, aligned(4096), section(BENDER_HOT_SECTION))) void name(void); \
    __attribute__((used, noinline, naked, aligned(4096), section(BENDER_HOT_SECTION))) void name(void) { \
        __asm__ volatile(".space " BENDER_HOT_PHASE_STR(BENDER_HOT_ENTRY_PHASE)); \
    }
#endif
#else
#define BENDER_HOT
#define BENDER_HOT_ENTRY
#define BENDER_HOT_ENTRY_PAD_HERE(name)
#endif

/* Layout probe, for measurement only. Inert unless the runtime is compiled
 * with -DBENDER_LAYOUT_PAD=N (N > 0): BENDER_LAYOUT_PAD_HERE(name) then
 * defines a never-called function whose body is exactly N bytes of dead
 * text, which shifts every function the compiler emits after it in the
 * same section by N bytes (rounded up to the function alignment). It sits
 * directly in front of the interpreter loop (src/core/vm.c), so a probe
 * build shows how sensitive whole-program time is to an unrelated
 * code-size change ahead of run_vm. Release builds never define it. */
#if defined(BENDER_LAYOUT_PAD) && (BENDER_LAYOUT_PAD) > 0 && defined(__GNUC__)
#define BENDER_LAYOUT_STR_(x) #x
#define BENDER_LAYOUT_STR(x) BENDER_LAYOUT_STR_(x)
#define BENDER_LAYOUT_PAD_HERE(name) \
    __attribute__((used, noinline, naked)) void name(void); \
    __attribute__((used, noinline, naked)) void name(void) { \
        __asm__ volatile(".space " BENDER_LAYOUT_STR(BENDER_LAYOUT_PAD)); \
    }
#else
#define BENDER_LAYOUT_PAD_HERE(name)
#endif

#endif
