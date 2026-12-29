/* AI-authored: VM-level arity dispatch for multi-arity functions
 * (`(defn f ([x] ...) ([x y] ...))`, docs/clojure-style.md).
 *
 * A multi-arity function is an ordinary BenderFunction (the dispatcher)
 * whose FuncDef is marked by an impossible arity range, min_arity >
 * max_arity (min 1, max 0). The compiler never produces such a def, so the
 * strict arity test at the top of bender_fiber_funcframe and
 * bender_fiber_funcframe_tail always rejects a dispatcher BEFORE touching
 * any state. Every call path already has a cold branch for that rejection
 * (it raises the arity error); that branch now asks bender_multi_frame for
 * the clause instead. The single-arity hot path is therefore unchanged:
 * no new load, compare or branch on it.
 *
 * The dispatcher's constants are the clause table:
 *
 *   constants[0 .. T-1]  the clause closure for exactly argc arguments
 *                        (a fixed clause, else the best variadic one), or nil
 *   constants[T]         the variadic clause for argc >= T, or nil
 *   constants[T+1]       the "takes ..." text for the arity error
 *
 * so selection is one bounds test and one load. The clause is then pushed
 * with the same funcframe call (tail or not), so a call through a
 * dispatcher is an ordinary call to the clause: no allocation, a normal
 * stack frame that names the clause, and tail calls stay tail calls.
 *
 * The bytecode is `ldc 0 <msg>; err 0`: nothing can enter it through
 * funcframe, and anything else that tried (a tool, a bad image) gets an
 * error rather than a silent wrong value. Tools that read min/max arity
 * (native executors, inlining, known-call linkage) see a range no argc
 * satisfies and treat the dispatcher as opaque.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "fiber.h"
#include "gc.h"
#include "util.h"
#include "fn_multi.h"
#endif

#include <string.h>

/* Panic with the multi-arity error for `argc` arguments. */
static void multi_arity_error(const BenderFuncDef *def, int32_t argc) {
    Bender takes = def->constants[def->constants_length - 1];
    bender_panicf("arity mismatch in %s: got %d argument%s, takes %S",
                  def->name ? (const char *) def->name : "fn",
                  argc, argc == 1 ? "" : "s",
                  bender_checktype(takes, BENDER_STRING) ? bender_unwrap_string(takes)
                                                        : (const uint8_t *) "");
}

Bender bender_multi_lookup(const BenderFuncDef *def, int32_t argc) {
    int32_t t = def->constants_length - 2;
    if (t < 0 || argc < 0) return bender_wrap_nil();
    return ((uint32_t) argc < (uint32_t) t) ? def->constants[argc] : def->constants[t];
}

BenderFunction *bender_multi_clause(const BenderFunction *dispatch, int32_t argc) {
    const BenderFuncDef *def = dispatch->def;
    Bender c;
    if (!bender_multi_def_p(def) || def->constants_length < 2) return NULL;
    c = bender_multi_lookup(def, argc);
    if (!bender_checktype(c, BENDER_FUNCTION) || bender_multi_def_p(bender_unwrap_function(c)->def))
        multi_arity_error(def, argc);
    return bender_unwrap_function(c);
}

/* Kept flat (no nested calls before the clause's frame push): this is the
 * whole cost a runtime-dispatched multi-arity call adds. */
BENDER_HOT BenderFunction *bender_multi_frame(BenderFiber *fiber, BenderFunction *dispatch, int tail) {
    const BenderFuncDef *def = dispatch->def;
    int32_t argc, t;
    Bender c;
    BenderFunction *clause;
    if (def->min_arity <= def->max_arity) return NULL;
    t = def->constants_length - 2;
    if (t < 0) return NULL;
    argc = fiber->stacktop - fiber->stackstart;
    c = ((uint32_t) argc < (uint32_t) t) ? def->constants[argc] : def->constants[t];
    if (!bender_checktype(c, BENDER_FUNCTION)) multi_arity_error(def, argc);
    clause = bender_unwrap_function(c);
    if (tail ? bender_fiber_funcframe_tail(fiber, clause)
             : bender_fiber_funcframe(fiber, clause)) {
        /* Only a malformed table (an image) gets here: never a nested dispatcher. */
        multi_arity_error(def, argc);
    }
    return clause;
}

BenderFunction *bender_multi_try_frame(BenderFiber *fiber, BenderFunction *dispatch) {
    Bender c;
    if (!bender_multi_def_p(dispatch->def) || dispatch->def->constants_length < 2) return NULL;
    c = bender_multi_lookup(dispatch->def, fiber->stacktop - fiber->stackstart);
    if (!bender_checktype(c, BENDER_FUNCTION)) return NULL;
    if (bender_fiber_funcframe(fiber, bender_unwrap_function(c))) return NULL;
    return bender_unwrap_function(c);
}

int bender_function_accepts(BenderFunction *f, int32_t n) {
    const BenderFuncDef *def = f->def;
    if (bender_multi_def_p(def)) {
        Bender c = bender_multi_lookup(def, n);
        return bender_checktype(c, BENDER_FUNCTION) && !bender_multi_def_p(bender_unwrap_function(c)->def);
    }
    return n >= def->min_arity && n <= def->max_arity;
}

BenderFunction *bender_multi_resolve_entry(BenderFunction *f, int32_t maxargs) {
    if (!bender_multi_def_p(f->def)) return f;
    for (int32_t n = 0; n <= maxargs; n++) {
        Bender c = bender_multi_lookup(f->def, n);
        if (bender_checktype(c, BENDER_FUNCTION) && !bender_multi_def_p(bender_unwrap_function(c)->def))
            return bender_unwrap_function(c);
    }
    return NULL;
}

static int accepts(const BenderFuncDef *def, int32_t argc) {
    return argc >= def->min_arity && argc <= def->max_arity;
}

/* (fn/multi-make name takes table overflow) */
BENDER_CORE_FN(cfun_fn_multi_make,
              "(fn/multi-make name takes table overflow)",
              "Build a multi-arity function. `table` is a tuple whose element i is "
              "the function to call with exactly i arguments, or nil; `overflow` is "
              "a variadic function for more arguments than `table` covers, or nil. "
              "`takes` is the text used in arity errors. Used by `fn/multi`, which "
              "is what multi-arity `fn` and `defn` expand to.") {
    static const uint32_t bytecode[] = {
        JOP_LOAD_CONSTANT, /* slot 0 <- constant (patched below) */
        JOP_ERROR
    };
    bender_fixarity(argc, 4);
    const uint8_t *name = bender_checktype(argv[0], BENDER_NIL) ? NULL : bender_to_string(argv[0]);
    const uint8_t *takes = bender_getstring(argv, 1);
    BenderView table = bender_getindexed(argv, 2);
    Bender overflow = argv[3];
    if (table.len > 0xFFFF) bender_panic("too many arities");
    for (int32_t i = 0; i < table.len; i++) {
        Bender c = table.items[i];
        if (bender_checktype(c, BENDER_NIL)) continue;
        if (!bender_checktype(c, BENDER_FUNCTION)) bender_panicf("clause %d is not a function: %v", i, c);
        if (bender_multi_def_p(bender_unwrap_function(c)->def) ||
                !accepts(bender_unwrap_function(c)->def, i))
            bender_panicf("clause %v does not take %d arguments", c, i);
    }
    if (!bender_checktype(overflow, BENDER_NIL)) {
        if (!bender_checktype(overflow, BENDER_FUNCTION)) bender_panicf("overflow clause is not a function: %v", overflow);
        const BenderFuncDef *od = bender_unwrap_function(overflow)->def;
        if (bender_multi_def_p(od) || od->max_arity != INT32_MAX || od->min_arity > table.len)
            bender_panicf("overflow clause %v does not take %d or more arguments", overflow, table.len);
    }
    BenderFuncDef *def = bender_funcdef_alloc();
    int32_t nconst = table.len + 2;
    def->arity = 0;
    def->min_arity = 1; /* the multi-arity marker: min > max */
    def->max_arity = 0;
    def->slotcount = 1;
    def->name = name;
    def->bytecode = bender_malloc(sizeof(bytecode));
    def->constants = bender_malloc(sizeof(Bender) * (size_t) nconst);
    if (!def->bytecode || !def->constants) {
        BENDER_OUT_OF_MEMORY;
    }
    def->bytecode_length = 2;
    def->constants_length = nconst;
    for (int32_t i = 0; i < table.len; i++) def->constants[i] = table.items[i];
    def->constants[table.len] = overflow;
    def->constants[table.len + 1] = bender_wrap_string(takes);
    memcpy(def->bytecode, bytecode, sizeof(bytecode));
    /* ldc 0 (T+1): the error text; err 0 */
    def->bytecode[0] = JOP_LOAD_CONSTANT | ((uint32_t)(table.len + 1) << 16);
    bender_def_addflags(def);
    /* The runtime-only "not an ordinary body" marker that JOP_CALL already
     * tests on every call: a dispatcher is caught there and its clause
     * entered with no extra test on the single-arity path. Every alias
     * consumer also requires a single cfunction constant, which a
     * dispatcher never has, and every native installer refuses the flag. */
    def->flags |= BENDER_FUNCDEF_FLAG_FFI_ALIAS;
    return bender_wrap_function(bender_thunk(def));
}

BENDER_CORE_FN(cfun_fn_multi_p,
              "(fn/multi? f)",
              "True if `f` is a multi-arity function.") {
    bender_fixarity(argc, 1);
    return bender_wrap_boolean(bender_checktype(argv[0], BENDER_FUNCTION) &&
                              bender_multi_def_p(bender_unwrap_function(argv[0])->def));
}

BENDER_CORE_FN(cfun_fn_multi_clause,
              "(fn/multi-clause f argc)",
              "The clause of multi-arity function `f` that a call with `argc` "
              "arguments runs. Raises the arity error if no clause takes `argc`.") {
    bender_fixarity(argc, 2);
    BenderFunction *f = bender_getfunction(argv, 0);
    int32_t n = bender_getinteger(argv, 1);
    BenderFunction *c = bender_multi_clause(f, n);
    if (NULL == c) bender_panicf("%v is not a multi-arity function", argv[0]);
    return bender_wrap_function(c);
}

void bender_lib_fn_multi(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("fn/multi-make", cfun_fn_multi_make),
        BENDER_CORE_REG("fn/multi?", cfun_fn_multi_p),
        BENDER_CORE_REG("fn/multi-clause", cfun_fn_multi_clause),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}
