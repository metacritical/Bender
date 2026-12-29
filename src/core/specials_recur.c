/* AI-authored: checked self recursion using Bender's existing tail calls. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "emit.h"
#include "vector.h"
#endif

/* Preserve ordinary calls to existing bindings named recur. Check binding
 * presence without recording captures or calling a missing-symbol handler. */
BENDERC_PRIVATE int benderc_recur_shadowed(BenderCompiler *c, const uint8_t *name) {
    for (BenderScope *scope = c->scope; scope; scope = scope->parent) {
        for (int32_t i = 0; i < bender_v_count(scope->syms); ++i) {
            if (scope->syms[i].sym == name) return 1;
        }
    }
    return bender_resolve_ext(c->env, name).type != BENDER_BINDING_NONE;
}

BENDERC_PRIVATE BenderSlot benderc_recur(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    BenderSlot result = benderc_cslot(bender_wrap_nil());
    BenderScope *fn = c->scope;
    while (fn && !(fn->flags & BENDER_SCOPE_FUNCTION)) fn = fn->parent;
    if (!fn || (fn->flags & BENDER_SCOPE_TOP)) {
        benderc_cerror(c, "recur requires an enclosing function or clj/loop");
        return result;
    }
    if (!(opts.flags & BENDER_FOPTS_TAIL)) {
        benderc_cerror(c, "recur is only allowed in tail position");
        return result;
    }
    if (fn->recur_arity < 0) {
        benderc_cerror(c, "recur requires fixed positional parameters");
        return result;
    }
    if (argn != fn->recur_arity) {
        benderc_error(c, bender_formatc("recur expects %d argument%s, got %d",
                                       fn->recur_arity, fn->recur_arity == 1 ? "" : "s", argn));
        return result;
    }

    BenderSlot *slots = NULL;
    BenderFopts argopts = benderc_fopts_default(c);
    for (int32_t i = 0; i < argn; ++i) {
        BenderSlot arg = benderc_value(argopts, argv[i]);
        if (c->result.status == BENDER_COMPILE_ERROR) {
            benderc_freeslots(c, slots);
            return result;
        }
        /* A later argument may change a mutable binding or global reference. */
        if (i + 1 < argn && (arg.flags & (BENDER_SLOT_MUTABLE | BENDER_SLOT_REF))) {
            BenderSlot value = benderc_farslot(c);
            benderc_copy(c, value, arg);
            benderc_freeslot(c, arg);
            arg = value;
        }
        bender_v_push(slots, arg);
    }

    BenderSlot self = benderc_cslot(bender_wrap_nil());
    self.flags = BENDER_SLOT_NAMED | BENDER_FUNCTION;
    self.index = fn->selftail_slot;
    if (self.index < 0 || !benderc_selftail_try(opts, slots, self)) {
        benderc_pushslots(c, slots);
        BenderSlot target = benderc_farslot(c);
        benderc_emit_s(c, JOP_LOAD_SELF, target, 1);
        benderc_emit_s(c, JOP_TAILCALL, target, 0);
        benderc_freeslot(c, target);
    }
    benderc_freeslots(c, slots);
    result.flags = BENDER_SLOT_RETURNED;
    return result;
}
