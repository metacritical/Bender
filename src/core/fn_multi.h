/* AI-authored: VM-level arity dispatch for multi-arity functions
 * (fn_multi.c). SPDX-License-Identifier: MIT */

#ifndef BENDER_FN_MULTI_H
#define BENDER_FN_MULTI_H

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "fiber.h"
#endif

/* A multi-arity dispatcher's FuncDef has an arity range no argc satisfies.
 * The compiler never produces one. */
#define bender_multi_def_p(def) ((def)->min_arity > (def)->max_arity)

/* The clause a call with `argc` arguments runs, or nil (no panic). Only
 * meaningful when bender_multi_def_p(def). */
Bender bender_multi_lookup(const BenderFuncDef *def, int32_t argc);

/* Cold path of every call site, after funcframe/funcframe_tail rejected
 * `func` on arity: if `func` is a multi-arity dispatcher, push the frame of
 * the clause for the pending argc (tail or not) and return the clause.
 * Returns NULL when `func` is not a dispatcher, so the caller raises its
 * usual arity error. Raises the multi-arity error when no clause takes the
 * argc. */
BenderFunction *bender_multi_frame(BenderFiber *fiber, BenderFunction *func, int tail);

/* The table entry for argc (a clause or nil), with no further checks. */
static inline Bender bender_multi_entry(const BenderFuncDef *def, int32_t argc) {
    int32_t t = def->constants_length - 2;
    if (t < 0) return bender_wrap_nil();
    return ((uint32_t) argc < (uint32_t) t) ? def->constants[argc] : def->constants[t];
}

/* As bender_multi_frame (never tail), but returns NULL instead of raising
 * when no clause takes the argc (fiber creation, bender_pcall). */
BenderFunction *bender_multi_try_frame(BenderFiber *fiber, BenderFunction *func);

/* The clause for argc of a dispatcher, raising the multi-arity error if
 * there is none; NULL if `func` is not a dispatcher. */
BenderFunction *bender_multi_clause(const BenderFunction *func, int32_t argc);

void bender_lib_fn_multi(BenderTable *env);

#endif
