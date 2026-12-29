/*
* Copyright (c) 2026 Calvin Rose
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


/* AI-authored (Phase 3h step 5): the entry gate of loop strips with inlined
 * call sites (tools/native-loop-strip-call.ben).
 *
 * A strip lowers resolved calls in place. Each site checks nothing about
 * the fiber per call: no Bender code runs while the strip runs, so the
 * fiber's state that JOP_CALL consults is checked once here, at strip entry,
 * and a refusal (0) leaves the loop to the boxed executor, which performs the
 * real calls. The VM's call path would see:
 *   - the forced-deoptimization differential (every native inline refuses);
 *   - a fiber stopped at a breakpoint (the helpers' and inline bodies' gate);
 *   - vm_maybe_overflow's pending native-stack overflow;
 *   - no pending pushed argument (a site's pushes start at stackstart);
 *   - JOP_CALL's "stack overflow" limit for the frames the inlined calls
 *     would push (`headroom` slots above stackstart, the helper bodies'
 *     conservative bound: refusing more often is always exact);
 *   - with Bender callees (`fns`), the S1-a run-time switch helper sites obey.
 * The callee identities are proven separately (helper descriptors, function
 * pointers). */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#endif

BENDER_API int bender_native_strip_call_ok(BenderFiber *f, int32_t headroom, int fns) {
    if (bender_native_force_deopt) return 0;
    if (fns && !(bender_native_s1a & 1)) return 0;
    if (f->flags & BENDER_FIBER_BREAKPOINT) return 0;
    if (f->stack_overflowed) return 0;
    if (f->stacktop != f->stackstart) return 0;
    if (headroom < 0 || f->stackstart > f->maxstack - headroom) return 0;
    return 1;
}
