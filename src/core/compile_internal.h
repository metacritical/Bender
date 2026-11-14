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

/* AI-authored module split: private interface between the modules split
 * from src/core/compile.c and src/core/specials.c (behavior-preserving
 * refactor); see docs/internals/compiler-module-map.md.
 *
 * Every function declared here was static before the split. In the
 * amalgamation, which is one translation unit and builds the shipped
 * runtime, BENDERC_PRIVATE keeps it static, so the generated code and its
 * layout are unchanged. Separately compiled objects (the bootstrap
 * compiler, meson) need external linkage across the split modules. */

#ifndef BENDER_COMPILE_INTERNAL_H
#define BENDER_COMPILE_INTERNAL_H

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "compile.h"
#endif

#ifdef BENDER_AMALG
#define BENDERC_PRIVATE static
#else
#define BENDERC_PRIVATE
#endif

/* Special forms, referenced by the table in specials_table.c. */
BENDERC_PRIVATE BenderSlot benderc_quote(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_splice(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_quasiquote(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_unquote(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_varset(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_var(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_def(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_if(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_do(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_upscope(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_break(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_while(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE BenderSlot benderc_fn(BenderFopts opts, int32_t argn, const Bender *argv);

/* Binding helpers: destructuring and the def leaf, used by fn. */
BENDERC_PRIVATE int destructure(BenderCompiler *c,
                                Bender left,
                                BenderSlot right,
                                int (*leaf)(BenderCompiler *c,
                                            const uint8_t *sym,
                                            BenderSlot s,
                                            BenderTable *attr),
                                BenderTable *attr);
BENDERC_PRIVATE int defleaf(
    BenderCompiler *c,
    const uint8_t *sym,
    BenderSlot s,
    BenderTable *tab);

/* Add a funcdef to the top most function scope (while and fn). */
BENDERC_PRIVATE int32_t benderc_addfuncdef(BenderCompiler *c, BenderFuncDef *def);

/* Jump-range checks (destructure, if, while). */
BENDERC_PRIVATE void check_16bit_jump(BenderCompiler *c, int32_t lab1, int32_t lab2);
BENDERC_PRIVATE void check_24bit_jump(BenderCompiler *c, int32_t lab1, int32_t lab2);

/* Branch-condition lowering (bytecode increment 1), used by if and while.
 * The enum moved here verbatim from specials.c. */
typedef enum {
    BENDERC_COND_TRUTHY,  /* branch on truthiness of the inner form */
    BENDERC_COND_FALSY,   /* condition holds when the inner form is falsy */
    BENDERC_COND_NIL,     /* condition holds when the inner form is nil */
    BENDERC_COND_NOTNIL   /* condition holds when the inner form is not nil */
} BendercCondKind;
BENDERC_PRIVATE int benderc_check_nil_form(Bender x, Bender *capture, uint32_t fun_tag);
BENDERC_PRIVATE BendercCondKind benderc_branch_cond(BenderCompiler *c, Bender form, Bender *inner);
BENDERC_PRIVATE uint8_t benderc_cond_false_jump(BendercCondKind kind);

/* Call compilation (compile_call.c), used by benderc_value. */
BENDERC_PRIVATE BenderSlot benderc_call(BenderFopts opts, BenderSlot *slots, BenderSlot fun, const Bender *form);

#endif
