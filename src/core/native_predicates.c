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
#include "bender-features.h"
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
/* AI-authored: the exact number of interrupt polls the VM makes for one call
 * of predicate i (see bender_native_pred_vm_polls). */
static int32_t bender_native_pred_polls[BENDER_NATIVE_PRED_COUNT];
static Bender bender_native_pred_keys[BENDER_NATIVE_PRED_COUNT];
static int bender_native_pred_keys_ready;
static int bender_native_preds_ready;

/* AI-authored: VM interrupt polls of one call of the predicate `d`, derived
 * from its live bytecode, or 0 when the count is not provably fixed.
 *
 * The VM polls (vm_maybe_auto_suspend) at JOP_CALL, JOP_TAILCALL, the call
 * superinstructions JOP_CALL_K/I/1, JOP_RESUME and at jumps with a
 * non-positive offset. Calling the predicate is one poll at the caller's
 * call PC. Its body adds one poll per call op, and the callee then runs its
 * own polls; the body is accepted only when every call's callee is the core
 * `type` cfunction loaded by the ldc right before the call (no Bender code,
 * so no further polls), and when the body is straight-line so that every
 * path makes the same polls (a body without calls may branch forward).
 * Anything else -- a backward jump, a resume, an unknown callee, a
 * breakpoint bit -- returns 0 and the predicate is left to the VM.
 *
 * The count is derived once, at registration: a breakpoint bit makes it 0
 * only if it is already present then. Counts are not re-derived when a
 * breakpoint is set later, when the predicate is traced, or on a native
 * epoch change, so such a predicate keeps its fast path (and its count).
 * This is not a regression: the fast path never ran the predicate's frame,
 * so breakpoints and traces inside a core predicate were already skipped
 * natively before poll accounting existed.
 *
 * Boot bodies (src/boot/boot.ben), generation 2 codegen:
 *   nil? true? false?          (ld* 1) (eq 2 0 1) (ret 2)           -> 1
 *   empty?                     (ldn 1) (next 2 0 1) (eq ..) (ret)    -> 1
 *   truthy?                    (jmpno 0 3) (ldt 1) (ret 1) ...       -> 1
 *   number? fiber? string? symbol? keyword? buffer? function?
 *   cfunction? table? struct? array? tuple? boolean?
 *                              (ldc 1 0) (call1 2 1 0) (ldc 3 1)
 *                              (eq 1 2 3) (ret 1)                    -> 2
 * Generation 1 (push 0) (ldc 1 0) (call 2 1) ... counts the same. */
static int32_t bender_native_pred_vm_polls(const BenderFuncDef *d, Bender typefn) {
    int32_t polls = 1, calls = 0, jumps = 0;
    if (!d) return 0;
    for (int32_t i = 0; i < d->bytecode_length; i++) {
        uint32_t w = d->bytecode[i];
        uint32_t callee;
        switch (w & 0xFF) {
            case JOP_JUMP:
                if (((int32_t) w >> 8) <= 0) return 0;
                jumps++;
                continue;
            case JOP_JUMP_IF: case JOP_JUMP_IF_NOT:
            case JOP_JUMP_IF_NIL: case JOP_JUMP_IF_NOT_NIL:
                if (((int32_t) w >> 16) <= 0) return 0;
                jumps++;
                continue;
            case JOP_CALL: callee = w >> 16; break;
            case JOP_TAILCALL: callee = w >> 8; break;
            case JOP_CALL_K: case JOP_CALL_I: case JOP_CALL_1:
                callee = (w >> 16) & 0xFF;
                break;
            case JOP_RESUME: return 0;
            default:
                if (w & 0x80) return 0; /* breakpoint bit */
                continue;
        }
        /* A call: its callee must be `type`, loaded by the previous ldc. */
        if (i == 0) return 0;
        {
            uint32_t p = d->bytecode[i - 1];
            int32_t k = (int32_t)(p >> 16);
            if ((p & 0xFF) != JOP_LOAD_CONSTANT || ((p >> 8) & 0xFF) != callee) return 0;
            if (k >= d->constants_length) return 0;
            if (!bender_checktype(typefn, BENDER_CFUNCTION) ||
                    !bender_checktype(d->constants[k], BENDER_CFUNCTION) ||
                    bender_unwrap_cfunction(d->constants[k]) != bender_unwrap_cfunction(typefn))
                return 0;
        }
        polls++;
        calls++;
    }
    if (calls && jumps) return 0;
    return polls;
}

BENDER_API void bender_native_register_predicates(BenderTable *env) {
    int32_t i;
    int found = 0;
    Bender typefn = bender_wrap_nil();
    if (!bender_native_pred_keys_ready) {
        for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
            Bender key = bender_csymbolv(bender_native_pred_names[i]);
            bender_gcroot(key);
            bender_native_pred_keys[i] = key;
        }
        bender_native_pred_keys_ready = 1;
    }
    if (!env) return;
    (void) bender_resolve(env, bender_csymbol("type"), &typefn);
    for (i = 0; i < BENDER_NATIVE_PRED_COUNT; i++) {
        Bender v = bender_wrap_nil();
        BenderBindingType bt = bender_resolve(env,
            bender_unwrap_symbol(bender_native_pred_keys[i]), &v);
        BenderFuncDef *def =
            (bt != BENDER_BINDING_NONE && bender_checktype(v, BENDER_FUNCTION))
                ? bender_unwrap_function(v)->def : NULL;
        int32_t polls = bender_native_pred_vm_polls(def, typefn);
        /* No provable VM poll count: the predicate stays on the VM. */
        if (polls <= 0) def = NULL;
        /* Store the count before the definition that selects it (and
         * retire any previous definition first), so a lookup never pairs a
         * matching def with a stale or zero count; _polled also treats a
         * count <= 0 as a miss. */
        bender_native_pred_defs[i] = NULL;
        bender_native_pred_polls[i] = def ? polls : 0;
        bender_native_pred_defs[i] = def;
        if (def) found++;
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

/* Index of the core predicate whose definition `callee` carries, or -1. */
static int32_t bender_native_pred_index(Bender callee) {
    BenderFuncDef *d;
    if (!bender_checktype(callee, BENDER_FUNCTION)) return -1;
    if (!bender_native_preds_ready) bender_native_predicates_lazy();
    d = bender_unwrap_function(callee)->def;
    for (int32_t i = 0; i < BENDER_NATIVE_PRED_COUNT; i++)
        if (d == bender_native_pred_defs[i]) return i;
    return -1;
}

static int bender_native_pred_eval(int32_t i, Bender x, Bender *out);

BENDER_API int bender_native_core_predicate(Bender callee, int32_t argc,
        const Bender *argv, Bender *out) {
    int32_t i;
    if (argc != 1) return 0;
    i = bender_native_pred_index(callee);
    return i < 0 ? 0 : bender_native_pred_eval(i, argv[0], out);
}

/* AI-authored: see bender.h. Exact poll accounting for the executor fast
 * path. A one-poll predicate polls exactly as the VM's call does. For a
 * predicate whose body makes further polls (the call to `type`), all of them
 * are charged at once when they all pass (bender_native_poll_room); when the
 * first, the call's own, would trip, it trips here at the call PC; otherwise
 * an interrupt falls inside the predicate's body, a frame the fast path does
 * not build, so nothing is consumed and the caller hands the call to the VM,
 * which then interrupts at the same PC with the same count. */
BENDER_API int bender_native_core_predicate_polled(Bender callee, int32_t argc,
        const Bender *argv, Bender *out) {
    int32_t i, n;
    if (argc != 1) return BENDER_NATIVE_PREDICATE_MISS;
    i = bender_native_pred_index(callee);
    if (i < 0) return BENDER_NATIVE_PREDICATE_MISS;
    n = bender_native_pred_polls[i];
    if (n <= 0 || !bender_native_pred_eval(i, argv[0], out)) return BENDER_NATIVE_PREDICATE_MISS;
    if (n == 1)
        return bender_native_poll(1) ? BENDER_NATIVE_PREDICATE_INTERRUPT : BENDER_NATIVE_PREDICATE_HIT;
    if (bender_native_poll_room(n)) {
        bender_native_poll_consume(n);
        return BENDER_NATIVE_PREDICATE_HIT;
    }
    /* !room(1): the call's own poll trips, exactly as bender_native_poll(1). */
    if (!bender_native_poll_room(1) && bender_native_poll(1))
        return BENDER_NATIVE_PREDICATE_INTERRUPT;
    return BENDER_NATIVE_PREDICATE_VM;
}

BENDER_API int32_t bender_native_core_predicate_vm_polls(Bender callee) {
    int32_t i = bender_native_pred_index(callee);
    return i < 0 ? 0 : bender_native_pred_polls[i];
}

/* AI-authored (S4): the predicate without any poll, for S4 bodies that have
 * proven room for every poll of the whole body up front. Returns the number
 * of polls the VM makes for this call (the caller charges them), or 0 with
 * *out untouched when `callee` is not a core predicate or the value is not
 * handled natively. */
BENDER_API int32_t bender_native_core_predicate_n(Bender callee, Bender x, Bender *out) {
    int32_t i = bender_native_pred_index(callee);
    if (i < 0) return 0;
    /* A traced predicate prints a trace line in the VM. */
    if (bender_unwrap_function(callee)->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
    /* A body that calls `type` checks the stack against maxstack inside its
     * own frame: leave a call that could raise "stack overflow" to the VM. */
    if (bender_native_pred_polls[i] > 1) {
        BenderFiber *f = bender_vm.fiber;
        BenderFuncDef *pd = bender_unwrap_function(callee)->def;
        if (NULL == f || (int64_t) f->stacktop + 1 + BENDER_FRAME_SIZE + pd->slotcount + 8 > f->maxstack)
            return 0;
    }
    if (bender_native_pred_polls[i] <= 0 || !bender_native_pred_eval(i, x, out)) return 0;
    return bender_native_pred_polls[i];
}

static int bender_native_pred_eval(int32_t i, Bender x, Bender *out) {
    /* AI-authored: the `type`-based predicates (symbol? .. fiber?) compare
     * (type x), which for an abstract value is the keyword of its type NAME:
     * an abstract type named "number", "table", ... makes number?/table?
     * true in the VM. The tag test below cannot see that, so an abstract
     * argument is left to the VM (one predictable branch, cold for
     * non-abstracts). */
    if (i >= BENDER_NATIVE_PRED_SYMBOL && i <= BENDER_NATIVE_PRED_FIBER &&
            bender_checktype(x, BENDER_ABSTRACT))
        return 0;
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
