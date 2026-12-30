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

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "emit.h"
#include "vector.h"
#include "util.h"
#include "state.h"
#include "regalloc.h"
#include "superops.h"
#endif

BenderFopts benderc_fopts_default(BenderCompiler *c) {
    BenderFopts ret;
    ret.compiler = c;
    ret.flags = 0;
    ret.hint = benderc_cslot(bender_wrap_nil());
    return ret;
}

/* Throw an error with a bender string. */
void benderc_error(BenderCompiler *c, const uint8_t *m) {
    /* Don't override first error */
    if (c->result.status == BENDER_COMPILE_ERROR) {
        return;
    }
    c->result.status = BENDER_COMPILE_ERROR;
    c->result.error = m;
}

/* Throw an error with a message in a cstring */
void benderc_cerror(BenderCompiler *c, const char *m) {
    benderc_error(c, bender_cstring(m));
}

static const char *bender_lint_level_names[] = {
    "relaxed",
    "normal",
    "strict"
};

/* Emit compiler linter messages */
void benderc_lintf(BenderCompiler *c, BenderCompileLintLevel level, const char *format, ...) {
    if (NULL != c->lints) {
        /* format message */
        va_list args;
        BenderBuffer buffer;
        int32_t len = 0;
        while (format[len]) len++;
        bender_buffer_init(&buffer, len);
        va_start(args, format);
        bender_formatbv(&buffer, format, args);
        va_end(args);
        const uint8_t *str = bender_string(buffer.data, buffer.count);
        bender_buffer_deinit(&buffer);
        /* construct linting payload */
        Bender *payload = bender_tuple_begin(4);
        payload[0] = bender_ckeywordv(bender_lint_level_names[level]);
        payload[1] = c->current_mapping.line == -1 ? bender_wrap_nil() : bender_wrap_integer(c->current_mapping.line);
        payload[2] = c->current_mapping.column == -1 ? bender_wrap_nil() : bender_wrap_integer(c->current_mapping.column);
        payload[3] = bender_wrap_string(str);
        bender_array_push(c->lints, bender_wrap_tuple(bender_tuple_end(payload)));
    }
}

/* Free a slot */
void benderc_freeslot(BenderCompiler *c, BenderSlot s) {
    if (s.flags & (BENDER_SLOT_CONSTANT | BENDER_SLOT_REF | BENDER_SLOT_NAMED)) return;
    if (s.envindex >= 0) return;
    benderc_regalloc_free(&c->scope->ra, s.index);
}

/* Add a slot to a scope with a symbol associated with it (def or var). */
void benderc_nameslot(BenderCompiler *c, const uint8_t *sym, BenderSlot s, uint32_t flags, int32_t ssa_binding) {
    if (!(flags & BENDER_DEFFLAG_NO_SHADOWCHECK)) {
        if (sym[0] != '_') {
            switch (benderc_shadowcheck(c, sym)) {
                default:
                    break;
                case BENDERC_SHADOW_MACRO:
                    benderc_lintf(c, BENDER_C_LINT_NORMAL, "binding %q is shadowing a macro", bender_wrap_symbol(sym));
                    break;
                case BENDERC_SHADOW_LOCAL_HIDES_LOCAL:
                    benderc_lintf(c, BENDER_C_LINT_STRICT, "binding %q is shadowing a binding", bender_wrap_symbol(sym));
                    break;
                case BENDERC_SHADOW_LOCAL_HIDES_GLOBAL:
                    benderc_lintf(c, BENDER_C_LINT_STRICT, "binding %q is shadowing a top-level binding", bender_wrap_symbol(sym));
                    break;
                case BENDERC_SHADOW_GLOBAL_HIDES_GLOBAL:
                    benderc_lintf(c, BENDER_C_LINT_STRICT, "top-level binding %q is shadowing another top-level binding", bender_wrap_symbol(sym));
                    break;
            }
        }
    }
    SymPair sp;
    int32_t cnt = bender_v_count(c->buffer);
    sp.sym = sym;
    sp.sym2 = sym;
    sp.slot = s;
    sp.keep = 0;
    sp.declared = (flags & BENDER_DEFFLAG_DECLARED) ? 1 : 0;
    if (flags & BENDER_DEFFLAG_NO_UNUSED) {
        sp.referenced = 1;
    } else {
        sp.referenced = sym[0] == '_'; /* Fake ref if symbol starts with _ to avoid lints */
    }
    sp.slot.flags |= BENDER_SLOT_NAMED;
    sp.birth_pc = cnt ? cnt - 1 : 0;
    sp.death_pc = UINT32_MAX;
    sp.wpo_binding = -1;
    sp.ssa_binding = ssa_binding;
    bender_v_push(c->scope->syms, sp);
    if (c->wpo_bindings)
        benderc_wpo_record(c, &bender_v_last(c->scope->syms), BENDERC_WPO_BIND);
}

/* Create a slot with a constant */
BenderSlot benderc_cslot(Bender x) {
    BenderSlot ret;
    ret.flags = (1 << bender_type(x)) | BENDER_SLOT_CONSTANT;
    ret.index = -1;
    ret.constant = x;
    ret.envindex = -1;
    ret.ssa_value = 0;
    return ret;
}

/* Get a local slot */
BenderSlot benderc_farslot(BenderCompiler *c) {
    BenderSlot ret;
    ret.flags = BENDER_SLOTTYPE_ANY;
    ret.index = benderc_allocfar(c);
    ret.constant = bender_wrap_nil();
    ret.envindex = -1;
    ret.ssa_value = 0;
    return ret;
}

/* Enter a new scope */
void benderc_scope(BenderScope *s, BenderCompiler *c, int flags, const char *name) {
    BenderScope scope;
    scope.name = name;
    scope.child = NULL;
    scope.consts = NULL;
    scope.syms = NULL;
    scope.envs = NULL;
    scope.defs = NULL;
    scope.bytecode_start = bender_v_count(c->buffer);
    scope.flags = flags;
    scope.parent = c->scope;
    scope.wpo_scope_id = 0;
    scope.wpo_function = -1;
    scope.wpo_record_start = 0;
    scope.ssa_function = -1;
    scope.ssa_locals_start = 0;
    scope.ssa_while = NULL;
    scope.selftail_slot = -1;
    scope.selftail_arity = 0;
    scope.selftail_header = 0;
    scope.recur_arity = -1;
    benderc_regalloc_init(&scope.ua);
    /* Inherit slots */
    if ((!(flags & BENDER_SCOPE_FUNCTION)) && c->scope) {
        benderc_regalloc_clone(&scope.ra, &(c->scope->ra));
    } else {
        benderc_regalloc_init(&scope.ra);
    }
    /* Link parent and child and update pointer */
    if (c->scope)
        c->scope->child = s;
    c->scope = s;
    *s = scope;
    if (c->wpo_bindings) benderc_wpo_enter_scope(c);
    if (c->ssa_sink) benderc_ssa_enter(c);
}

/* Leave a scope. */
void benderc_popscope(BenderCompiler *c) {
    BenderScope *oldscope = c->scope;
    BenderScope *newscope = oldscope->parent;
    if (c->ssa_sink) benderc_ssa_leave(c);
    if ((oldscope->flags & BENDER_SCOPE_UNUSED) && c->wpo_bindings)
        benderc_wpo_discard_scope(c);
    /* A failed/unused function may pop without producing a FuncDef. Never
     * leave its stack address available for a later sibling scope to reuse. */
    for (int32_t i = 0; i < bender_v_count(c->retained_defs); i++) {
        if (c->retained_defs[i].scope == oldscope)
            c->retained_defs[i].scope = NULL;
    }
    /* Move free slots to parent scope if not a new function.
     * We need to know the total number of slots used when compiling the function. */
    if (!(oldscope->flags & (BENDER_SCOPE_FUNCTION | BENDER_SCOPE_UNUSED)) && newscope) {
        /* Parent scopes inherit child's closure flag. Needed
         * for while loops. (if a while loop creates a closure, it
         * is compiled to a tail recursive iife) */
        if (oldscope->flags & BENDER_SCOPE_CLOSURE) {
            newscope->flags |= BENDER_SCOPE_CLOSURE;
        }
        if (newscope->ra.max < oldscope->ra.max) {
            newscope->ra.max = oldscope->ra.max;
        }

        /* Keep upvalue slots and symbols for debugging. */
        for (int32_t i = 0; i < bender_v_count(oldscope->syms); i++) {
            SymPair pair = oldscope->syms[i];
            /* Check for unused symbols */
            if (pair.referenced == 0 && pair.sym) {
                benderc_lintf(c, BENDER_C_LINT_STRICT, "binding %q is unused", bender_wrap_symbol(pair.sym));
            }
            /* The variable should not be lexically accessible */
            pair.sym = NULL;
            if (pair.death_pc == UINT32_MAX) {
                pair.death_pc = (uint32_t) bender_v_count(c->buffer);
            }
            if (pair.keep) {
                /* The variable should also not be included in the locals */
                pair.sym2 = NULL;
                benderc_regalloc_touch(&newscope->ra, pair.slot.index);
            }
            bender_v_push(newscope->syms, pair);
        }
    }

    /* Free the old scope */
    bender_v_free(oldscope->consts);
    bender_v_free(oldscope->syms);
    bender_v_free(oldscope->envs);
    bender_v_free(oldscope->defs);
    benderc_regalloc_deinit(&oldscope->ra);
    benderc_regalloc_deinit(&oldscope->ua);
    /* Update pointer */
    if (newscope)
        newscope->child = NULL;
    c->scope = newscope;
}

/* Leave a scope but keep a slot allocated. */
void benderc_popscope_keepslot(BenderCompiler *c, BenderSlot retslot) {
    BenderScope *scope;
    benderc_popscope(c);
    scope = c->scope;
    if (scope && retslot.envindex < 0 && retslot.index >= 0) {
        benderc_regalloc_touch(&scope->ra, retslot.index);
    }
}

static int lookup_missing(
    BenderCompiler *c,
    const uint8_t *sym,
    BenderFunction *handler,
    BenderBinding *out) {
    int32_t minar = handler->def->min_arity;
    int32_t maxar = handler->def->max_arity;
    if (minar > 1 || maxar < 1) {
        benderc_error(c, bender_cstring("missing symbol lookup handler must take 1 argument"));
        return 0;
    }
    Bender args[1] = { bender_wrap_symbol(sym) };
    BenderFiber *fiberp = bender_fiber(handler, 64, 1, args);
    if (NULL == fiberp) {
        benderc_error(c, bender_cstring("failed to call missing symbol lookup handler"));
        return 0;
    }
    fiberp->env = c->env;
    int lock = bender_gclock();
    Bender tempOut;
    BenderSignal status;
    /* M4b-2: quantum-INTERRUPT is transparent here (compile must
     * complete) — resume again. Quiesce still unwinds. */
    do {
        status = bender_continue(fiberp, bender_wrap_nil(), &tempOut);
    } while (status == BENDER_SIGNAL_INTERRUPT && bender_vm.quantum &&
            !bender_vm_quiesce_pending());
    bender_gcunlock(lock);
    if (status != BENDER_SIGNAL_OK) {
        benderc_error(c, bender_formatc("(lookup) %V", tempOut));
        return 0;
    }

    /* Convert return value as entry. */
    /* Alternative could use bender_resolve_ext(c->env, sym) to read result from environment. */
    *out = bender_binding_from_entry(tempOut);
    return 1;
}

/* Check if a binding is defined in an upper scope. This lets us check for
 * variable shadowing. */
Shadowing benderc_shadowcheck(BenderCompiler *c, const uint8_t *sym) {
    /* Check locals */
    BenderScope *scope = c->scope;
    int is_global = (scope->flags & BENDER_SCOPE_TOP);
    while (scope) {
        int32_t len = bender_v_count(scope->syms);
        for (int32_t i = len - 1; i >= 0; i--) {
            SymPair *pair = scope->syms + i;
            if (pair->sym == sym) {
                if (is_global) {
                    /* This can happen in a top level form like (def [x [x y]] [1 [2 3]])` where a symbol is reused in one expression */
                    /* bender_assert(!is_global, "shadowing analysis is incorrect. compiler bug"); */
                    return BENDERC_SHADOW_GLOBAL_HIDES_GLOBAL;
                }
                return BENDERC_SHADOW_LOCAL_HIDES_LOCAL;
            }
        }
        scope = scope->parent;
    }
    /* Check globals */
    BenderBinding binding = bender_resolve_ext(c->env, sym);
    if (binding.type == BENDER_BINDING_MACRO || binding.type == BENDER_BINDING_DYNAMIC_MACRO) {
        return BENDERC_SHADOW_MACRO;
    } else if (binding.type == BENDER_BINDING_NONE) {
        return BENDERC_SHADOW_NONE;
    } else {
        if (is_global) {
            return BENDERC_SHADOW_GLOBAL_HIDES_GLOBAL;
        } else {
            return BENDERC_SHADOW_LOCAL_HIDES_GLOBAL;
        }
    }
}

/* Allow searching for symbols. Return information about the symbol */
BenderSlot benderc_resolve(
    BenderCompiler *c,
    const uint8_t *sym,
    BenderWpoBindingKind use) {
    return benderc_resolve_target(c, sym, use, NULL);
}

BENDERC_PRIVATE BenderSlot benderc_resolve_target(BenderCompiler *c, const uint8_t *sym,
                                                BenderWpoBindingKind use, BenderCellTarget *target) {
    BenderSlot ret = benderc_cslot(bender_wrap_nil());
    BenderScope *scope = c->scope;
    SymPair *pair;
    int foundlocal = 1;
    int unused = 0;

    /* Search scopes for symbol, starting from top */
    while (scope) {
        int32_t i, len;
        if (scope->flags & BENDER_SCOPE_UNUSED)
            unused = 1;
        len = bender_v_count(scope->syms);
        /* Search in reverse order */
        for (i = len - 1; i >= 0; i--) {
            pair = scope->syms + i;
            if (pair->sym == sym) {
                ret = pair->slot;
                pair->referenced = 1;
                goto found;
            }
        }
        if (scope->flags & BENDER_SCOPE_FUNCTION)
            foundlocal = 0;
        scope = scope->parent;
    }

    /* Symbol not found - check for global */
    {
        BenderBinding binding = bender_resolve_ext(c->env, sym);
        if (binding.type == BENDER_BINDING_NONE) {
            Bender handler = bender_table_get_keyword(c->env, "missing-symbol");
            switch (bender_type(handler)) {
                case BENDER_NIL:
                    break;
                case BENDER_FUNCTION:
                    if (!lookup_missing(c, sym, bender_unwrap_function(handler), &binding))
                        return benderc_cslot(bender_wrap_nil());
                    break;
                default:
                    benderc_error(c, bender_formatc("invalid lookup handler %V", handler));
                    return benderc_cslot(bender_wrap_nil());
            }
        }

        switch (binding.type) {
            default:
            case BENDER_BINDING_NONE:
                benderc_error(c, bender_formatc("unknown symbol %q", bender_wrap_symbol(sym)));
                return benderc_cslot(bender_wrap_nil());
            case BENDER_BINDING_DEF:
            case BENDER_BINDING_MACRO: /* Macro should function like defs when not in calling pos */
                ret = benderc_cslot(binding.value);
                break;
            case BENDER_BINDING_DYNAMIC_DEF:
            case BENDER_BINDING_DYNAMIC_MACRO:
                ret = benderc_cslot(binding.value);
                ret.flags |= BENDER_SLOT_REF | BENDER_SLOT_NAMED | BENDER_SLOTTYPE_ANY;
                ret.flags &= ~BENDER_SLOT_CONSTANT;
                break;
            case BENDER_BINDING_VAR: {
                ret = benderc_cslot(binding.value);
                ret.flags |= BENDER_SLOT_REF | BENDER_SLOT_NAMED | BENDER_SLOT_MUTABLE | BENDER_SLOTTYPE_ANY;
                ret.flags &= ~BENDER_SLOT_CONSTANT;
                break;
            }
        }
        BenderCompileLintLevel depLevel = BENDER_C_LINT_RELAXED;
        switch (binding.deprecation) {
            case BENDER_BINDING_DEP_NONE:
                break;
            case BENDER_BINDING_DEP_RELAXED:
                depLevel = BENDER_C_LINT_RELAXED;
                break;
            case BENDER_BINDING_DEP_NORMAL:
                depLevel = BENDER_C_LINT_NORMAL;
                break;
            case BENDER_BINDING_DEP_STRICT:
                depLevel = BENDER_C_LINT_STRICT;
                break;
        }
        if (binding.deprecation != BENDER_BINDING_DEP_NONE) {
            benderc_lintf(c, depLevel, "%q is deprecated", bender_wrap_symbol(sym));
        }
        if (c->ssa_sink && use == BENDERC_WPO_READ) {
            if (binding.type == BENDER_BINDING_DEF || binding.type == BENDER_BINDING_MACRO)
                ret.ssa_value = benderc_ssa_constant(c, binding.value, sym);
            else
                benderc_ssa_refuse(c, "dynamic-binding");
        }
        return ret;
    }

    /* Symbol was found */
found:

    if (c->wpo_bindings)
        benderc_wpo_record(c, pair, use);
    if (c->ssa_sink) {
        if (!foundlocal && !unused && (pair->slot.flags & BENDER_SLOT_MUTABLE)) {
            benderc_ssa_mutable_capture(c, scope->ssa_function);
            if (target && !(pair->slot.flags & BENDER_SLOT_REF)) {
                target->binding = pair->ssa_binding;
                target->owner = scope->ssa_function;
            }
        }
        if (use == BENDERC_WPO_READ)
            ret.ssa_value = benderc_ssa_read(c, pair, scope->ssa_function,
                    !!(pair->slot.flags & (BENDER_SLOT_MUTABLE | BENDER_SLOT_REF)));
        if (use == BENDERC_WPO_WRITE)
            ret.ssa_value = benderc_ssa_write_target(c, pair, scope->ssa_function);
    }

    /* Constants can be returned immediately (they are stateless) */
    if (ret.flags & (BENDER_SLOT_CONSTANT | BENDER_SLOT_REF))
        return ret;

    /* Unused references and locals shouldn't add captured envs. */
    if (foundlocal) {
        ret.envindex = -1;
        return ret;
    }
    if (unused) {
        ret.index = 0; /* we must have at least 1 slot if we are calling resolve in scope */
        ret.envindex = -1;
        return ret;
    }

    /* Upvalue instructions encode the parent's slot in one byte. Reject a
     * far slot before recording the capture, rather than truncating it and
     * reading or writing an unrelated parent local at runtime. */
    if (ret.index > 0xFF) {
        benderc_error(c, bender_formatc("cannot capture parent local %q: captured upvalue slot %d exceeds bytecode limit 255",
                                      bender_wrap_symbol(sym), ret.index));
        return benderc_cslot(bender_wrap_nil());
    }

    /* non-local scope needs to expose its environment */
    BenderScope *original_scope = scope;
    pair->keep = 1;
    pair->referenced = 1;
    while (scope && !(scope->flags & BENDER_SCOPE_FUNCTION))
        scope = scope->parent;
    bender_assert(scope, "invalid scopes");
    scope->flags |= BENDER_SCOPE_ENV;

    /* In the function scope, allocate the slot as an upvalue */
    benderc_regalloc_touch(&scope->ua, ret.index);

    /* Iterate through child scopes and make sure environment is propagated */
    scope = scope->child;

    /* Propagate env up to current scope */
    int32_t envindex = -1;
    while (scope) {
        if (scope->flags & BENDER_SCOPE_FUNCTION) {
            int32_t j, len;
            int scopefound = 0;
            /* Check if scope already has env. If so, break */
            len = bender_v_count(scope->envs);
            for (j = 0; j < len; j++) {
                if (scope->envs[j].envindex == envindex) {
                    scopefound = 1;
                    envindex = j;
                    break;
                }
            }
            /* Add the environment if it is not already referenced */
            if (!scopefound) {
                len = bender_v_count(scope->envs);
                BenderEnvRef ref;
                ref.envindex = envindex;
                ref.scope = original_scope;
                bender_v_push(scope->envs, ref);
                envindex = len;
            }
        }
        scope = scope->child;
    }

    ret.envindex = envindex;
    if (c->ssa_sink && use == BENDERC_WPO_READ) benderc_ssa_capture_cell(c, ret);
    return ret;
}
