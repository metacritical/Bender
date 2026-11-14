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

/* AI-authored module split: native core-predicate recognition
 * (bender_native_register_predicates, bender_native_core_predicate). Moved
 * verbatim from src/core/bytecode.c (behavior-preserving refactor); see
 * docs/internals/bytecode-module-map.md. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif

/* Boot predicates are Bender functions with tiny, side-effect-free bodies.
 * Executors recognize the exact core function definitions and compute their
 * results inline. Identity, not the binding name, is the guard: a module
 * that shadows nil?/empty?/... has a different BenderFuncDef and therefore
 * falls back to the VM. native_init runs before boot.ben defines these
 * functions, so registration is retried lazily from the first predicate
 * call, by which point bender_vm.core_env is fully populated. */
typedef enum {
    BENDER_NATIVE_PRED_NIL,
    BENDER_NATIVE_PRED_EMPTY,
    BENDER_NATIVE_PRED_SYMBOL,
    BENDER_NATIVE_PRED_KEYWORD,
    BENDER_NATIVE_PRED_STRING,
    BENDER_NATIVE_PRED_NUMBER,
    BENDER_NATIVE_PRED_BOOLEAN,
    BENDER_NATIVE_PRED_FUNCTION,
    BENDER_NATIVE_PRED_CFUNCTION,
    BENDER_NATIVE_PRED_TABLE,
    BENDER_NATIVE_PRED_STRUCT,
    BENDER_NATIVE_PRED_ARRAY,
    BENDER_NATIVE_PRED_TUPLE,
    BENDER_NATIVE_PRED_BUFFER,
    BENDER_NATIVE_PRED_FIBER,
    BENDER_NATIVE_PRED_TRUTHY,
    BENDER_NATIVE_PRED_TRUE,
    BENDER_NATIVE_PRED_FALSE,
    BENDER_NATIVE_PRED_COUNT
} BenderNativePredicate;

static const char *const bender_native_pred_names[BENDER_NATIVE_PRED_COUNT] = {
    "nil?", "empty?", "symbol?", "keyword?", "string?", "number?",
    "boolean?", "function?", "cfunction?", "table?", "struct?", "array?",
    "tuple?", "buffer?", "fiber?", "truthy?", "true?", "false?"
};
static BenderFuncDef *bender_native_pred_defs[BENDER_NATIVE_PRED_COUNT];
static Bender bender_native_pred_keys[BENDER_NATIVE_PRED_COUNT];
static int bender_native_pred_keys_ready;
static int bender_native_preds_ready;

BENDER_API void bender_native_register_predicates(BenderTable *env) {
    int32_t i;
    int found = 0;
    if (!bender_native_pred_keys_ready) {
        for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
            Bender key = bender_csymbolv(bender_native_pred_names[i]);
            bender_gcroot(key);
            bender_native_pred_keys[i] = key;
        }
        bender_native_pred_keys_ready = 1;
    }
    if (!env) return;
    for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
        Bender v = bender_wrap_nil();
        BenderBindingType bt = bender_resolve(env,
            bender_unwrap_symbol(bender_native_pred_keys[i]), &v);
        bender_native_pred_defs[i] =
            (bt != BENDER_BINDING_NONE && bender_checktype(v, BENDER_FUNCTION))
                ? bender_unwrap_function(v)->def : NULL;
        if (bender_native_pred_defs[i]) found++;
    }
    /* native_init sees the pre-boot core env (no Bender-defined predicates).
     * Keep the defs unresolved so the first executor call retries against
     * the fully populated core env. Once any predicate is found, missing
     * ones are permanently left to the VM. */
    if (found > 0) bender_native_preds_ready = 1;
}

static void bender_native_predicates_lazy(void) {
    if (bender_native_preds_ready) return;
    if (bender_vm.core_env) bender_native_register_predicates(bender_vm.core_env);
}

static int bender_native_empty_p(Bender x, Bender *out) {
    switch (bender_type(x)) {
        case BENDER_ARRAY:
            *out = bender_wrap_boolean(bender_unwrap_array(x)->count == 0);
            return 1;
        case BENDER_TUPLE:
            *out = bender_wrap_boolean(bender_tuple_length(bender_unwrap_tuple(x)) == 0);
            return 1;
        case BENDER_TABLE:
            *out = bender_wrap_boolean(bender_unwrap_table(x)->count == 0);
            return 1;
        case BENDER_STRUCT:
            *out = bender_wrap_boolean(bender_struct_length(bender_unwrap_struct(x)) == 0);
            return 1;
        case BENDER_STRING:
            *out = bender_wrap_boolean(bender_string_length(bender_unwrap_string(x)) == 0);
            return 1;
        case BENDER_SYMBOL:
            *out = bender_wrap_boolean(bender_string_length(bender_unwrap_symbol(x)) == 0);
            return 1;
        case BENDER_KEYWORD:
            *out = bender_wrap_boolean(bender_string_length(bender_unwrap_keyword(x)) == 0);
            return 1;
        case BENDER_BUFFER:
            *out = bender_wrap_boolean(bender_unwrap_buffer(x)->count == 0);
            return 1;
        default:
            return 0;
    }
}

BENDER_API int bender_native_core_predicate(Bender callee, int32_t argc,
        const Bender *argv, Bender *out) {
    int32_t i;
    BenderFuncDef *d;
    Bender x;
    if (argc != 1 || !bender_checktype(callee, BENDER_FUNCTION)) return 0;
    if (!bender_native_preds_ready) bender_native_predicates_lazy();
    d = bender_unwrap_function(callee)->def;
    x = argv[0];
    for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
        if (d != bender_native_pred_defs[i]) continue;
        switch (i) {
            case BENDER_NATIVE_PRED_NIL:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_NIL));
                return 1;
            case BENDER_NATIVE_PRED_EMPTY:
                return bender_native_empty_p(x, out);
            case BENDER_NATIVE_PRED_SYMBOL:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_SYMBOL));
                return 1;
            case BENDER_NATIVE_PRED_KEYWORD:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_KEYWORD));
                return 1;
            case BENDER_NATIVE_PRED_STRING:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_STRING));
                return 1;
            case BENDER_NATIVE_PRED_NUMBER:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_NUMBER));
                return 1;
            case BENDER_NATIVE_PRED_BOOLEAN:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_BOOLEAN));
                return 1;
            case BENDER_NATIVE_PRED_FUNCTION:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_FUNCTION));
                return 1;
            case BENDER_NATIVE_PRED_CFUNCTION:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_CFUNCTION));
                return 1;
            case BENDER_NATIVE_PRED_TABLE:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_TABLE));
                return 1;
            case BENDER_NATIVE_PRED_STRUCT:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_STRUCT));
                return 1;
            case BENDER_NATIVE_PRED_ARRAY:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_ARRAY));
                return 1;
            case BENDER_NATIVE_PRED_TUPLE:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_TUPLE));
                return 1;
            case BENDER_NATIVE_PRED_BUFFER:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_BUFFER));
                return 1;
            case BENDER_NATIVE_PRED_FIBER:
                *out = bender_wrap_boolean(bender_checktype(x, BENDER_FIBER));
                return 1;
            case BENDER_NATIVE_PRED_TRUTHY:
                *out = bender_wrap_boolean(bender_truthy(x));
                return 1;
            case BENDER_NATIVE_PRED_TRUE:
                *out = bender_wrap_boolean(
                    bender_checktype(x, BENDER_BOOLEAN) && bender_unwrap_boolean(x));
                return 1;
            case BENDER_NATIVE_PRED_FALSE:
                *out = bender_wrap_boolean(
                    bender_checktype(x, BENDER_BOOLEAN) && !bender_unwrap_boolean(x));
                return 1;
            default:
                return 0;
        }
    }
    return 0;
}
