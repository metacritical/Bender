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
#define BENDER_HOT __attribute__((section("__TEXT,__text_hot,regular,pure_instructions")))
#define BENDER_HOT_ENTRY __attribute__((aligned(4096)))
#elif !defined(BENDER_NO_HOT_TEXT) && defined(__GNUC__) && defined(__ELF__)
#define BENDER_HOT __attribute__((section(".text.hot")))
#define BENDER_HOT_ENTRY __attribute__((aligned(4096)))
#else
#define BENDER_HOT
#define BENDER_HOT_ENTRY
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
