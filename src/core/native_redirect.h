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

/* AI-authored: exact boxed redirect for generated Tier-A wrappers.
 *
 * A Tier-A wrapper (tools/callgraph-wrappers.ben) that cannot produce the
 * VM's result for an input -- a type or arity guard, or an out-of-domain
 * kernel deopt, always detected before any visible side effect -- hands the
 * call to the function's boxed original. When the VM itself called the
 * wrapper (JOP_CALL / JOP_TAILCALL cfunction path), the C frame it pushed is
 * marked BENDER_STACKFRAME_REDIRECT_OK. The wrapper then asks
 * bender_native_redirect to mark that frame BENDER_STACKFRAME_REDIRECTED and
 * returns the original function; the VM pops the C frame, restores the
 * pushed arguments and performs the ordinary call (or tail call) of the
 * original at the same PC. Frames, error points, tail flags and stack
 * traces are therefore exactly those of the interpreted program.
 *
 * Any other caller (executors, C code, bender_call) sees no flag; the
 * wrapper then calls the original through bender_call, which is correct but
 * leaves the wrapper's C frame below the original's. The flags live in the
 * C frame itself, so they can never outlive the call they describe. */

#ifndef BENDER_NATIVE_REDIRECT_H_defined
#define BENDER_NATIVE_REDIRECT_H_defined

/* Frame flag bits (BenderStackFrame.flags; TAILCALL = 1, ENTRANCE = 2,
 * marshal's transient HASENV = INT32_MIN). Only ever set on C frames. */
#define BENDER_STACKFRAME_REDIRECT_OK 4
#define BENDER_STACKFRAME_REDIRECTED 8

#endif
