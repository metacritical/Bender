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

/* AI-authored: see native_redirect.h. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "fiber.h"
#include "state.h"
#include "native_redirect.h"
#endif

BENDER_API int bender_native_redirect(BenderCFunction self) {
    BenderFiber *fiber = bender_vm.fiber;
    if (NULL == fiber || NULL == self || fiber->frame <= 0) return 0;
    BenderStackFrame *frame = bender_fiber_frame(fiber);
    if (NULL != frame->func) return 0;
    if (frame->pc != (uint32_t *) self) return 0;
    if ((frame->flags & (BENDER_STACKFRAME_REDIRECT_OK | BENDER_STACKFRAME_REDIRECTED)) !=
            BENDER_STACKFRAME_REDIRECT_OK) return 0;
    frame->flags |= BENDER_STACKFRAME_REDIRECTED;
    return 1;
}
