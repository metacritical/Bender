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

/* AI-authored module split: the special-form table and benderc_special
 * lookup. Moved verbatim from src/core/specials.c (behavior-preserving
 * refactor); see docs/internals/compiler-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "util.h"
#include "vector.h"
#include "emit.h"
#include "state.h"
#endif

/* Keep in lexicographic order */
static const BenderSpecial benderc_specials[] = {
    {"break", benderc_break},
    {"def", benderc_def},
    {"do", benderc_do},
    {"fn", benderc_fn},
    {"if", benderc_if},
    {"quasiquote", benderc_quasiquote},
    {"quote", benderc_quote},
    {"recur", benderc_recur},
    {"set", benderc_varset},
    {"splice", benderc_splice},
    {"unquote", benderc_unquote},
    {"upscope", benderc_upscope},
    {"var", benderc_var},
    {"while", benderc_while}
};

/* Find a special */
const BenderSpecial *benderc_special(const uint8_t *name) {
    return bender_strbinsearch(
               &benderc_specials,
               sizeof(benderc_specials) / sizeof(BenderSpecial),
               sizeof(BenderSpecial),
               name);
}
