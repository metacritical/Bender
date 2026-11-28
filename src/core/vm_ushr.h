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

/*
 * AI-authored overload dispatch for the logical right shift opcodes, sru
 * and sruim, which brushift compiles to. Their non-number path calls :>>>
 * (reversed :r>>>). A receiver with no such method, on itself or its
 * prototypes, uses its own :>> (:r>>) instead, so overloads written before
 * :>>> existed keep working. The order is lhs :>>>, lhs :>>, rhs :r>>>, rhs
 * :r>>. Only these two opcodes use these helpers: every other operator, the
 * VM's method lookup and the public bender_mcall are unchanged (bender_mcall
 * with ">>>" does not fall back). Private to vm.c, whose static method
 * invoker is declared here; the amalgamation places this header before vm.c
 * in the same translation unit.
 */
#ifndef BENDER_VM_USHR_H
#define BENDER_VM_USHR_H

#ifndef BENDER_AMALG
#include <bender.h>
#endif

static Bender bender_method_invoke(Bender method, int32_t argc, Bender *argv);

static inline Bender bender_ushr_method(Bender x, const char *name, const char *fallback) {
    Bender m = bender_get(x, bender_ckeywordv(name));
    return bender_checktype(m, BENDER_NIL) ? bender_get(x, bender_ckeywordv(fallback)) : m;
}

/* sru: same shape and error text as bender_binop_call (":>>>", ":r>>>"). */
static inline Bender bender_ushr_binop_call(const char *lmethod, const char *rmethod,
        Bender lhs, Bender rhs) {
    Bender lm = bender_ushr_method(lhs, lmethod, ">>");
    if (!bender_checktype(lm, BENDER_NIL)) {
        Bender argv[2] = { lhs, rhs };
        return bender_method_invoke(lm, 2, argv);
    }
    Bender rm = bender_ushr_method(rhs, rmethod, "r>>");
    if (bender_checktype(rm, BENDER_NIL))
        bender_panicf("could not find method :%s for %v or :%s for %v", lmethod, lhs, rmethod, rhs);
    Bender argv[2] = { rhs, lhs };
    return bender_method_invoke(rm, 2, argv);
}

/* sruim: same shape and error text as bender_mcall (":>>>"). */
static inline Bender bender_ushr_mcall(const char *name, int32_t argc, Bender *argv) {
    Bender m = bender_ushr_method(argv[0], name, ">>");
    if (bender_checktype(m, BENDER_NIL))
        bender_panicf("could not find method :%s for %v", name, argv[0]);
    return bender_method_invoke(m, argc, argv);
}

#endif
