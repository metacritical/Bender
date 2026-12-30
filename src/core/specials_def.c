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

/* AI-authored module split: the binding specials set, var and def: attribute
 * tables, dohead destructuring, local naming, the var and def leaves,
 * bytecode increment 1 def coalescing, and the def analysis-retention
 * sidecar. Moved verbatim from src/core/specials.c (behavior-preserving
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

/* Create a source map for definitions. */
static const Bender *benderc_make_sourcemap(BenderCompiler *c) {
    Bender *tup = bender_tuple_begin(3);
    tup[0] = c->source ? bender_wrap_string(c->source) : bender_wrap_nil();
    tup[1] = bender_wrap_integer(c->current_mapping.line);
    tup[2] = bender_wrap_integer(c->current_mapping.column);
    return bender_tuple_end(tup);
}

BENDERC_PRIVATE BenderSlot benderc_varset(BenderFopts opts, int32_t argn, const Bender *argv) {
    if (argn != 2) {
        benderc_cerror(opts.compiler, "expected 2 arguments to set");
        return benderc_cslot(bender_wrap_nil());
    }
    BenderFopts subopts = benderc_fopts_default(opts.compiler);
    if (bender_checktype(argv[0], BENDER_SYMBOL)) {
        /* Normal var - (set a 1) */
        const uint8_t *sym = bender_unwrap_symbol(argv[0]);
        BenderCellTarget target = {0};
        BenderSlot dest = benderc_resolve_target(opts.compiler, sym, BENDERC_WPO_WRITE, &target);
        if (!(dest.flags & BENDER_SLOT_MUTABLE)) {
            benderc_cerror(opts.compiler, "cannot set constant");
            return benderc_cslot(bender_wrap_nil());
        }
        subopts.flags = BENDER_FOPTS_HINT;
        subopts.hint = dest;
        /* The hinted RHS normally emits SETU itself. AI-authored by OpenAI GPT-6.3 Astra. */
        int32_t start = bender_v_count(opts.compiler->buffer);
        BenderSlot ret = benderc_value(subopts, argv[1]);
        benderc_copy(opts.compiler, dest, ret);
        if (opts.compiler->ssa_sink)
            ret.ssa_value = target.binding
                ? benderc_ssa_cell_store(opts, target, sym, dest, ret.ssa_value, start)
                : benderc_ssa_write(opts.compiler, dest.ssa_value, ret.ssa_value);
        return ret;
    } else if (bender_checktype(argv[0], BENDER_TUPLE)) {
        if (opts.compiler->ssa_sink) benderc_ssa_refuse(opts.compiler, "special-form");
        /* Set a field (setf behavior) - (set (tab :key) 2) */
        const Bender *tup = bender_unwrap_tuple(argv[0]);
        /* Tuple must have 2 elements */
        if (bender_tuple_length(tup) != 2) {
            benderc_cerror(opts.compiler, "expected 2 element tuple for l-value to set");
            return benderc_cslot(bender_wrap_nil());
        }
        BenderSlot ds = benderc_value(subopts, tup[0]);
        BenderSlot key = benderc_value(subopts, tup[1]);
        /* Can't be tail position because we will emit a PUT instruction afterwards */
        /* Also can't drop either */
        opts.flags &= ~(BENDER_FOPTS_TAIL | BENDER_FOPTS_DROP);
        BenderSlot rvalue = benderc_value(opts, argv[1]);
        /* Emit the PUT instruction */
        benderc_emit_sss(opts.compiler, JOP_PUT, ds, key, rvalue, 0);
        return rvalue;
    } else {
        /* Error */
        benderc_cerror(opts.compiler, "expected symbol or tuple for l-value to set");
        return benderc_cslot(bender_wrap_nil());
    }
}

/* Add attributes to a global def or var table */
static BenderTable *handleattr(BenderCompiler *c, const char *kind, int32_t argn, const Bender *argv) {
    int32_t i;
    if (argn < 2) {
        benderc_error(c, bender_formatc("expected at least 2 arguments to %s", kind));
        return NULL;
    }
    BenderTable *tab = bender_table(2);
    /* Phase 2a root discipline: this table is held only in C locals across
     * dohead_destructure below, which compiles the bound value (arbitrary
     * code, allocations, collections, and -- since Phase 1.1 -- even
     * suspensions). Pin it for the rest of the compilation. */
    benderc_pin(c, bender_wrap_table(tab));
    const char *binding_name = bender_type(argv[0]) == BENDER_SYMBOL
                               ? ((const char *)bender_unwrap_symbol(argv[0]))
                               : "<multiple bindings>";
    for (i = 1; i < argn - 1; i++) {
        Bender attr = argv[i];
        switch (bender_type(attr)) {
            case BENDER_TUPLE:
                if (argn > 10) {
                    for (int32_t q = 0; q < argn; q++) {
                        BenderString dstr = bender_description(argv[q]);
                        bender_eprintf("  argv[%d] type=%d len=%d: ",
                                      (int) q, (int) bender_type(argv[q]),
                                      (int) bender_string_length(dstr));
                        for (int32_t w = 0; w < bender_string_length(dstr) && w < 70; w++) {
                            bender_eprintf("%c", (char) dstr[w]);
                        }
                        bender_eprintf("\n");
                    }
                }
                benderc_cerror(c, "unexpected form - did you intend to use defn?");
                break;
            default:
                benderc_error(c, bender_formatc("cannot add metadata %v to binding %s", attr, binding_name));
                break;
            case BENDER_KEYWORD:
                bender_table_put(tab, attr, bender_wrap_true());
                break;
            case BENDER_STRING:
                bender_table_put(tab, bender_ckeywordv("doc"), attr);
                break;
            case BENDER_STRUCT:
                bender_table_merge_struct(tab, bender_unwrap_struct(attr));
                break;
        }
    }
    return tab;
}

typedef struct SlotHeadPair {
    Bender lhs;
    BenderSlot rhs;
} SlotHeadPair;

SlotHeadPair *dohead_destructure(BenderCompiler *c, SlotHeadPair *into, BenderFopts opts, Bender lhs, Bender rhs) {
    if (c->recursion_guard <= 0) {
        benderc_error(c, bender_cstring("C stack recursed too deeply"));
        return NULL;
    }
    /* Detect if we can do an optimization to avoid some allocations */
    int can_destructure_lhs = bender_checktype(lhs, BENDER_TUPLE)
                              || bender_checktype(lhs, BENDER_ARRAY);
    int rhs_is_indexed = bender_checktype(rhs, BENDER_ARRAY)
                         || (bender_checktype(rhs, BENDER_TUPLE) && (bender_tuple_flag(bender_unwrap_tuple(rhs)) & BENDER_TUPLE_FLAG_BRACKETCTOR));
    uint32_t has_drop = opts.flags & BENDER_FOPTS_DROP;

    BenderFopts subopts = benderc_fopts_default(c);
    subopts.flags = opts.flags & ~(BENDER_FOPTS_TAIL | BENDER_FOPTS_DROP);

    if (has_drop && can_destructure_lhs && rhs_is_indexed) {
        /* Code is of the form (def [a b] [1 2]), avoid the allocation of two tuples */
        BenderView view_lhs = {0};
        BenderView view_rhs = {0};
        bender_indexed_view(lhs, &view_lhs.items, &view_lhs.len);
        bender_indexed_view(rhs, &view_rhs.items, &view_rhs.len);
        int found_amp = 0;
        int found_splice = 0;
        /* Check for (def [x y z] [(splice [1 2 3]) 4 5 6]), bail out of optimization */
        for (int32_t i = 0; i < view_rhs.len; i++) {
            if (!bender_checktype(view_rhs.items[i], BENDER_TUPLE)) {
                continue;
            }
            BenderTuple tup = bender_unwrap_tuple(view_rhs.items[i]);
            if (bender_tuple_length(tup) == 0) {
                continue;
            }
            if (bender_symeq(tup[0], "splice")) {
                found_splice = 1;
                /* Good error will be generated later. */
                break;
            }
        }
        /* Check for (def [x & more] [1 2 3]), bail out of optimization */
        for (int32_t i = 0; i < view_lhs.len; i++) {
            if (bender_symeq(view_lhs.items[i], "&")) {
                found_amp = 1;
                /* Good error will be generated later. */
                break;
            }
        }
        if (!found_amp && !found_splice) {
            for (int32_t i = 0; i < view_lhs.len; i++) {
                Bender sub_rhs = view_rhs.len <= i ? bender_wrap_nil() : view_rhs.items[i];
                c->recursion_guard--;
                into = dohead_destructure(c, into, subopts, view_lhs.items[i], sub_rhs);
                c->recursion_guard++;
            }
            return into;
        }
    }

    /* No optimization, do the simple way */
    subopts.hint = opts.hint;
    BenderSlot ret = benderc_value(subopts, rhs);
    SlotHeadPair shp = {lhs, ret};
    bender_v_push(into, shp);
    return into;
}

/* Def or var a symbol in a local scope */
static int namelocal(BenderCompiler *c, const uint8_t *head, int32_t flags, BenderSlot ret, uint32_t def_flags) {
    int32_t ssa_value = 0, ssa_binding = 0;
    if (c->ssa_sink) {
        ssa_value = benderc_ssa_name(c, head, -1, ret.ssa_value, &ssa_binding);
        if (flags & BENDER_SLOT_MUTABLE) benderc_ssa_local(c, ssa_value);
    }
    int isUnnamedRegister = !(ret.flags & BENDER_SLOT_NAMED) &&
                            ret.index > 0 &&
                            ret.envindex >= 0;
    /* optimization for `(def x my-def)` - don't emit a movn/movf instruction, we can just alias my-def */
    /* TODO - implement optimization for `(def x my-var)` correctly as well w/ de-aliasing */
    int coalesced = 0;
    int canAlias = !(flags & BENDER_SLOT_MUTABLE) &&
                   !(ret.flags & BENDER_SLOT_MUTABLE) &&
                   (ret.flags & BENDER_SLOT_NAMED) &&
                   (ret.index >= 0) &&
                   (ret.envindex == -1);
    if (canAlias) {
        ret.flags &= ~BENDER_SLOT_MUTABLE;
        isUnnamedRegister = 1; /* don't free slot after use - is an alias for another slot */
    } else if (!isUnnamedRegister && c->def_coalesce_index >= 0 &&
               ret.envindex < 0 && ret.index == c->def_coalesce_index) {
        /* Copy coalescing (bytecode increment 1, item c): benderc_def /
         * benderc_var proved this rhs temp is an allocated, otherwise
         * unowned local; name it in place instead of `movn named temp`. */
        isUnnamedRegister = 1; /* the name now owns the slot: never free it */
        c->def_coalesce_index = -1; /* consumed; see benderc_bind_pair */
        coalesced = 1;
    } else if (!isUnnamedRegister) {
        /* Slot is not able to be named */
        BenderSlot localslot = benderc_farslot(c);
        benderc_copy(c, localslot, ret);
        ret = localslot;
    }
    ret.flags |= flags;
    if (c->scope->flags & BENDER_SCOPE_TOP) {
        def_flags |= BENDER_DEFFLAG_NO_UNUSED;
    }
    ret.ssa_value = ssa_value;
    benderc_nameslot(c, head, ret, def_flags, ssa_binding);
    if (coalesced) {
        /* benderc_nameslot dates the binding from the last emitted
         * instruction, which here is the producer itself (the call that
         * writes the slot), so a debugger stopped at that call would list
         * the binding with the temp's stale value. Date it from the next
         * instruction instead, i.e. once the value is in the slot. (On the
         * copy path the last instruction is the movn, as before.) */
        c->scope->syms[bender_v_count(c->scope->syms) - 1].birth_pc =
            (uint32_t) bender_v_count(c->buffer);
    }
    return !isUnnamedRegister;
}

/* AI-authored (`declare`, src/clj/core.ben): the binding of `sym` made in
 * the CURRENT scope (the latest one), or NULL. Inner scopes and enclosing
 * scopes never count: a def inside a function body does not fill a declare
 * made outside it. */
static SymPair *same_scope_binding(BenderCompiler *c, const uint8_t *sym) {
    for (int32_t i = bender_v_count(c->scope->syms) - 1; i >= 0; i--) {
        if (c->scope->syms[i].sym == sym) return c->scope->syms + i;
    }
    return NULL;
}

static int is_declare(BenderTable *reftab) {
    return reftab && reftab->count && bender_truthy(bender_table_get_keyword(reftab, "declared"));
}

/* AI-authored: `fn/multi` is what the fn special rewrites multi-arity forms
 * to, so once defined (src/clj/core.ben) it may not be rebound. Only a
 * symbol starting with "fn/m" pays for the lookup. */
static int reserved_name(BenderCompiler *c, const uint8_t *sym) {
    BenderBinding b;
    if (sym[0] != 'f' || sym[1] != 'n' || sym[2] != '/' || sym[3] != 'm') return 0;
    if (bender_cstrcmp(sym, "fn/multi")) return 0;
    b = bender_resolve_ext(c->env, sym);
    if (b.type == BENDER_BINDING_NONE) return 0;
    benderc_cerror(c, "fn/multi is reserved (multi-arity fn and defn expand to it)");
    return 1;
}

static int varleaf(
    BenderCompiler *c,
    const uint8_t *sym,
    BenderSlot s,
    BenderTable *reftab) {
    if (reserved_name(c, sym)) return 0;
    /* AI-authored: `declare` of a name this scope already binds (its own
     * environment entry at top level) leaves the binding alone. */
    if (is_declare(reftab) && ((c->scope->flags & BENDER_SCOPE_TOP)
                               ? bender_checktype(bender_table_rawget(c->env, bender_wrap_symbol(sym)), BENDER_TABLE)
                               : NULL != same_scope_binding(c, sym)))
        return 1;
    if (c->scope->flags & BENDER_SCOPE_TOP) {
        /* Global var, generate var */
        BenderSlot refslot;
        BenderTable *entry = bender_table_clone(reftab);

        int is_redef = c->is_redef;

        BenderArray *ref;
        BenderBinding old_binding;
        if (is_redef && (old_binding = bender_resolve_ext(c->env, sym),
                         old_binding.type == BENDER_BINDING_VAR)) {
            ref = bender_unwrap_array(old_binding.value);
        } else {
            ref = bender_array(1);
            bender_array_push(ref, bender_wrap_nil());
        }

        bender_table_put(entry, bender_ckeywordv("ref"), bender_wrap_array(ref));
        bender_table_put(entry, bender_ckeywordv("source-map"),
                        bender_wrap_tuple(benderc_make_sourcemap(c)));
        bender_table_put(c->env, bender_wrap_symbol(sym), bender_wrap_table(entry));
        refslot = benderc_cslot(bender_wrap_array(ref));
        benderc_emit_ssu(c, JOP_PUT_INDEX, refslot, s, 0, 0);
        return 1;
    } else {
        int no_unused = reftab && reftab->count && bender_truthy(bender_table_get_keyword(reftab, "unused"));
        int no_shadow = reftab && reftab->count && bender_truthy(bender_table_get_keyword(reftab, "shadow"));
        uint32_t def_flags = 0;
        if (no_unused) def_flags |= BENDER_DEFFLAG_NO_UNUSED;
        if (no_shadow) def_flags |= BENDER_DEFFLAG_NO_SHADOWCHECK;
        if (is_declare(reftab)) {
            /* A later def fills this slot outside the ordinary SSA write
             * hook. Refuse here while the declaration is unambiguous.
             * AI-authored by OpenAI GPT-6.3 Astra. */
            if (c->ssa_sink) benderc_ssa_refuse(c, "forward-declaration");
            def_flags |= BENDER_DEFFLAG_DECLARED;
        }
        return namelocal(c, sym, BENDER_SLOT_MUTABLE, s, def_flags);
    }
}

/* AI-authored (bytecode increment 1, item c): may the leaf for a symbol
 * binding name the rhs slot in place? Only a fresh, still-allocated,
 * unnamed local temp qualifies: never a constant, a named local (which may
 * alias), a mutable or ref slot, a capture, a splice, a slot reached
 * through a hint (owned by the enclosing expression), the reserved
 * temporary registers 240-255, or a slot that an intrinsic already freed
 * (identity returns such as (+ x)). Under the legacy kill switch the rhs
 * is always copied, as before. */
static int benderc_def_can_coalesce(BenderCompiler *c, BenderFopts opts, Bender lhs, BenderSlot rhs) {
    if (c->legacy_codegen) return 0;
    if (!bender_checktype(lhs, BENDER_SYMBOL)) return 0;
    if (opts.flags & BENDER_FOPTS_HINT) return 0;
    if (rhs.flags & (BENDER_SLOT_CONSTANT | BENDER_SLOT_NAMED | BENDER_SLOT_MUTABLE |
                     BENDER_SLOT_REF | BENDER_SLOT_RETURNED | BENDER_SLOT_SPLICED)) return 0;
    if (rhs.envindex >= 0 || rhs.index < 0) return 0;
    if (rhs.index >= 0xF0 && rhs.index <= 0xFF) return 0;
    return benderc_regalloc_check(&c->scope->ra, rhs.index);
}

/* Bind one dohead pair, coalescing when allowed. Returns the slot the def
 * or var form evaluates to: the rhs itself on the copy path (unchanged),
 * or the now-named slot, so that callers (do, upscope) never free it. */
static BenderSlot benderc_bind_pair(BenderCompiler *c, BenderFopts opts, SlotHeadPair pair,
                                    int (*leaf)(BenderCompiler *, const uint8_t *, BenderSlot, BenderTable *),
                                    BenderTable *attr, int32_t extra_flags, int indexed_binding) {
    if (c->ssa_sink && indexed_binding) {
        /* Expanding an initializer can mutate a shared pattern, including
         * a nested leaf with no names. Recheck the actual pending pair
         * before emitting any of its lookups. AI-authored by OpenAI GPT-6.3 Astra. */
        benderc_ssa_check_binding_pattern(c, pair.lhs);
        /* The literal fast path compiles every selected RHS before any leaf
         * names its slot. Check the version at consumption, not compilation.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        if (!pair.rhs.ssa_value) benderc_ssa_refuse(c, "binding-initializer");
        benderc_ssa_check_slot(c, pair.rhs);
    }
    if (!benderc_def_can_coalesce(c, opts, pair.lhs, pair.rhs)) {
        destructure(c, pair.lhs, pair.rhs, leaf, attr);
        return pair.rhs;
    }
    int32_t saved = c->def_coalesce_index;
    c->def_coalesce_index = pair.rhs.index;
    destructure(c, pair.lhs, pair.rhs, leaf, attr);
    /* A top-level var binds through a ref cell, not namelocal, and leaves
     * the index unconsumed: that rhs stays an ordinary temp. */
    int consumed = c->def_coalesce_index == -1;
    c->def_coalesce_index = saved;
    if (!consumed) return pair.rhs;
    BenderSlot named = pair.rhs;
    named.flags |= extra_flags | BENDER_SLOT_NAMED;
    return named;
}

static void check_metadata_lint(BenderCompiler *c, BenderTable *attr_table) {
    if (!(c->scope->flags & BENDER_SCOPE_TOP) && attr_table && attr_table->count) {
        /* A macro is a normal lint, other metadata is a strict lint */
        if (bender_truthy(bender_table_get_keyword(attr_table, "macro"))) {
            benderc_lintf(c, BENDER_C_LINT_NORMAL, "macro tag is ignored in inner scopes");
        }
    }
}

BENDERC_PRIVATE BenderSlot benderc_var(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    BenderTable *attr_table = handleattr(c, "var", argn, argv);
    if (c->result.status == BENDER_COMPILE_ERROR) {
        return benderc_cslot(bender_wrap_nil());
    }
    if (c->ssa_sink) {
        if (c->scope->flags & BENDER_SCOPE_TOP) benderc_ssa_refuse(c, "special-form");
        /* A var initializer can write an enclosing assignment's hinted
         * destination before a suspending getter. The ordinary SSA move
         * would appear after that getter. AI-authored by OpenAI GPT-6.3 Astra. */
        else if ((opts.flags & BENDER_FOPTS_HINT) && !bender_checktype(argv[0], BENDER_SYMBOL))
            benderc_ssa_refuse(c, "destructuring-hint");
        else benderc_ssa_check_binding_pattern(c, argv[0]);
    }
    check_metadata_lint(c, attr_table);
    SlotHeadPair *into = NULL;
    into = dohead_destructure(c, into, opts, argv[0], argv[argn - 1]);
    if (c->result.status == BENDER_COMPILE_ERROR) {
        bender_v_free(into);
        return benderc_cslot(bender_wrap_nil());
    }
    BenderSlot ret = benderc_cslot(bender_wrap_nil());
    for (int32_t i = 0; i < bender_v_count(into); i++) {
        ret = benderc_bind_pair(c, opts, into[i], varleaf, attr_table, BENDER_SLOT_MUTABLE,
                                !bender_checktype(argv[0], BENDER_SYMBOL));
    }
    bender_v_free(into);
    return ret;
}

/* AI-authored: the entry made by `(declare sym)` (src/clj/core.ben), if a
 * top-level def of `sym` should fill it. Only the current environment's OWN
 * entry counts (no prototype lookup), and only when `:declared` is the
 * entry's own key: an imported binding is a fresh table whose prototype is
 * the exporter's entry, so a module can never fill another module's var.
 * Macros never fill. */
static BenderTable *declared_entry(BenderCompiler *c, const uint8_t *sym, BenderTable *tab) {
    Bender e = bender_table_rawget(c->env, bender_wrap_symbol(sym));
    if (!bender_checktype(e, BENDER_TABLE)) return NULL;
    BenderTable *entry = bender_unwrap_table(e);
    if (!bender_truthy(bender_table_rawget(entry, bender_ckeywordv("declared")))) return NULL;
    Bender ref = bender_table_rawget(entry, bender_ckeywordv("ref"));
    if (!bender_checktype(ref, BENDER_ARRAY) || bender_unwrap_array(ref)->count < 1) return NULL;
    if (tab && bender_truthy(bender_table_get_keyword(tab, "macro"))) return NULL;
    return entry;
}

/* AI-authored: fill a declared var in place. The def's metadata (:private,
 * :doc, hints, ...) joins the entry, `:declared` is cleared so only the
 * first def fills, and the value is stored through the var's ref cell, which
 * is what code compiled after the `declare` reads. */
static int fill_declared(BenderCompiler *c, const uint8_t *sym, BenderSlot s,
                         BenderTable *tab, BenderTable *entry) {
    BenderArray *ref = bender_unwrap_array(bender_table_rawget(entry, bender_ckeywordv("ref")));
    if (tab) bender_table_merge_table(entry, tab);
    bender_table_remove(entry, bender_ckeywordv("declared"));
    bender_table_put(entry, bender_ckeywordv("ref"), bender_wrap_array(ref));
    bender_table_put(entry, bender_ckeywordv("source-map"),
                    bender_wrap_tuple(benderc_make_sourcemap(c)));
    benderc_emit_ssu(c, JOP_PUT_INDEX, benderc_cslot(bender_wrap_array(ref)), s, 0, 0);
    return namelocal(c, sym, 0, s, BENDER_DEFFLAG_NO_SHADOWCHECK);
}

BENDERC_PRIVATE int defleaf(
    BenderCompiler *c,
    const uint8_t *sym,
    BenderSlot s,
    BenderTable *tab) {
    BenderTable *entry = NULL;
    int is_redef = 0;
    if (reserved_name(c, sym)) return 0;
    if (c->scope->flags & BENDER_SCOPE_TOP) {
        BenderTable *declared = declared_entry(c, sym, tab);
        if (declared) return fill_declared(c, sym, s, tab, declared);
    } else {
        /* AI-authored: a local `declare` in this same scope -- a whole file
         * compiled as one thunk (AOT, mkimage) makes every top-level
         * binding a local of that thunk -- is filled the same way, by
         * storing into the declared var's slot. */
        SymPair *pair = same_scope_binding(c, sym);
        if (pair && pair->declared && !(tab && bender_truthy(bender_table_get_keyword(tab, "macro")))) {
            BenderSlot dest = pair->slot;
            pair->declared = 0;
            if (c->wpo_bindings)
                benderc_wpo_record(c, pair, BENDERC_WPO_WRITE);
            benderc_copy(c, dest, s);
            return 1;
        }
    }
    if (c->scope->flags & BENDER_SCOPE_TOP) {
        entry = bender_table_clone(tab);
        bender_table_put(entry, bender_ckeywordv("source-map"),
                        bender_wrap_tuple(benderc_make_sourcemap(c)));

        is_redef = c->is_redef;
        if (is_redef) bender_table_put(entry, bender_ckeywordv("redef"), bender_wrap_true());

        if (is_redef) {
            BenderBinding binding = bender_resolve_ext(c->env, sym);
            BenderArray *ref;
            if (binding.type == BENDER_BINDING_DYNAMIC_DEF || binding.type == BENDER_BINDING_DYNAMIC_MACRO) {
                ref = bender_unwrap_array(binding.value);
            } else {
                ref = bender_array(1);
                bender_array_push(ref, bender_wrap_nil());
            }
            bender_table_put(entry, bender_ckeywordv("ref"), bender_wrap_array(ref));
            BenderSlot refslot = benderc_cslot(bender_wrap_array(ref));
            benderc_emit_ssu(c, JOP_PUT_INDEX, refslot, s, 0, 0);
        } else {
            BenderSlot valsym = benderc_cslot(bender_ckeywordv("value"));
            BenderSlot tabslot = benderc_cslot(bender_wrap_table(entry));
            benderc_emit_sss(c, JOP_PUT, tabslot, valsym, s, 0);
        }
    }
    int no_unused = tab && tab->count && bender_truthy(bender_table_get_keyword(tab, "unused"));
    int no_shadow = is_redef || (tab && tab->count && bender_truthy(bender_table_get_keyword(tab, "shadow")));
    uint32_t def_flags = 0;
    if (no_unused) def_flags |= BENDER_DEFFLAG_NO_UNUSED;
    if (no_shadow) def_flags |= BENDER_DEFFLAG_NO_SHADOWCHECK;
    int result = namelocal(c, sym, 0, s, def_flags);
    if (entry) {
        /* Add env entry to env AFTER namelocal to avoid the shadowcheck false positive */
        bender_table_put(c->env, bender_wrap_symbol(sym), bender_wrap_table(entry));
    }
    return result;
}

BENDERC_PRIVATE BenderSlot benderc_def(BenderFopts opts, int32_t argn, const Bender *argv) {
    BenderCompiler *c = opts.compiler;
    BenderTable *attr_table = handleattr(c, "def", argn, argv);
    if (c->result.status == BENDER_COMPILE_ERROR) {
        return benderc_cslot(bender_wrap_nil());
    }
    if (c->ssa_sink) {
        if (c->scope->flags & BENDER_SCOPE_TOP) benderc_ssa_refuse(c, "global-definition");
        else benderc_ssa_check_binding_pattern(c, argv[0]);
    }
    check_metadata_lint(c, attr_table);
    /* The expanded binding metadata is authoritative. Only a direct named
     * function literal has a provable one-to-one child identity. */
    Bender hint = bender_table_get_keyword(attr_table, "hint");
    int hinted = bender_checktype(hint, BENDER_TABLE) || bender_checktype(hint, BENDER_STRUCT);
    Bender selections = bender_table_get_keyword(c->env, "analysis-retain-profiled-defs");
    Bender selected_line = bender_wrap_nil();
    if (c->retain_hinted_exports_for_analysis && bender_checktype(argv[0], BENDER_SYMBOL) &&
        bender_checktype(selections, BENDER_TABLE))
        selected_line = bender_table_get(bender_unwrap_table(selections), argv[0]);
    int profiled = bender_checkint(selected_line);
    /* Private hints are checked contracts too; profile selection remains
     * export-only, since private names are not stable module bindings. */
    int retain = c->retain_hinted_exports_for_analysis &&
                 (hinted || (profiled && !bender_truthy(bender_table_get_keyword(attr_table, "private"))));
    BenderScope *fn_scope = c->scope;
    while (fn_scope && !(fn_scope->flags & BENDER_SCOPE_FUNCTION)) fn_scope = fn_scope->parent;
    int32_t defs_before = fn_scope ? bender_v_count(fn_scope->defs) : 0;
    int32_t code_before = bender_v_count(c->buffer);
    opts.flags &= ~BENDER_FOPTS_HINT;
    SlotHeadPair *into = NULL;
    into = dohead_destructure(c, into, opts, argv[0], argv[argn - 1]);
    if (c->result.status == BENDER_COMPILE_ERROR) {
        bender_v_free(into);
        return benderc_cslot(bender_wrap_nil());
    }
    /* ffi/defbind-alias adds {:ffi-alias true} metadata. Mark the direct
     * named function literal's FuncDef so calls compiled later can
     * recognize it without depending on any runtime registration. */
    if (bender_truthy(bender_table_get_keyword(attr_table, "ffi-alias")) &&
            fn_scope && bender_checktype(argv[0], BENDER_SYMBOL) &&
            bender_v_count(into) == 1 &&
            bender_v_count(fn_scope->defs) == defs_before + 1) {
        Bender rhs = argv[argn - 1];
        if (bender_checktype(rhs, BENDER_TUPLE)) {
            BenderTuple form = bender_unwrap_tuple(rhs);
            if (bender_tuple_length(form) >= 3 && bender_symeq(form[0], "fn") &&
                    bender_checktype(form[1], BENDER_SYMBOL) &&
                    bender_equals(form[1], argv[0])) {
                fn_scope->defs[defs_before]->flags |= BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL;
            }
        }
    }
    int numeric_candidate = hinted && benderc_numeric_requested(c);
    if (retain || numeric_candidate) {
        int matched = 0;
        BenderFuncDef *child = NULL;
        Bender rhs = argv[argn - 1];
        if (bender_checktype(argv[0], BENDER_SYMBOL) && bender_checktype(rhs, BENDER_TUPLE)) {
            BenderTuple form = bender_unwrap_tuple(rhs);
            if (bender_tuple_length(form) >= 3 && bender_symeq(form[0], "fn") &&
                bender_checktype(form[1], BENDER_SYMBOL) &&
                bender_equals(form[1], argv[0]) &&
                bender_v_count(into) == 1 && fn_scope &&
                bender_v_count(fn_scope->defs) == defs_before + 1) {
                child = fn_scope->defs[defs_before];
                if (!child->name || !bender_equals(bender_wrap_string(child->name),
                                                   bender_wrap_string(bender_unwrap_symbol(argv[0]))))
                    child = NULL;
                for (int32_t pc = code_before; pc < bender_v_count(c->buffer); pc++) {
                    uint32_t op = c->buffer[pc];
                    if ((op & 0x7F) == JOP_CLOSURE && (op >> 16) == (uint32_t) defs_before &&
                        ((op >> 8) & 0xFF) == (uint32_t) into[0].rhs.index)
                        matched++;
                }
            }
        }
        if (matched == 1 && child && profiled &&
            (!child->sourcemap || child->bytecode_length == 0 ||
             child->sourcemap[0].line != bender_unwrap_integer(selected_line))) {
            profiled = 0;
            if (!hinted)
                bender_eprintf("analysis retention refused for profiled def %v: source line does not match child identity\n", argv[0]);
        }
        if (matched == 1 && child && numeric_candidate) {
            benderc_pin(c, hint);
            BenderNumericHint candidate = {child, hint};
            bender_v_push(c->numeric_hints, candidate);
        }
        if (retain && matched == 1 && child && (hinted || profiled)) {
            BenderRetainedDef entry = {fn_scope, NULL, child, hinted ? hint : bender_wrap_nil(), profiled};
            bender_v_push(c->retained_defs, entry);
        } else if (retain && (matched != 1 || !child)) {
            bender_eprintf("analysis retention refused for %s def %v: cannot prove direct closure identity\n",
                          hinted ? "hinted" : "profiled", argv[0]);
        }
    }
    BenderSlot ret = benderc_cslot(bender_wrap_nil());
    for (int32_t i = 0; i < bender_v_count(into); i++) {
        ret = benderc_bind_pair(c, opts, into[i], defleaf, attr_table, 0,
                                !bender_checktype(argv[0], BENDER_SYMBOL));
    }
    bender_v_free(into);
    return ret;
}
