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

/* AI-authored: code-placement controls for the interpreter hot path. */

#ifndef BENDER_LAYOUT_H_defined
#define BENDER_LAYOUT_H_defined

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
