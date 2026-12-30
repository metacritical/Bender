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

/* AI-authored (bytecode increment 3, codegen generation 3): conditions
 * compiled in control context, and the generation-3 switch.
 *
 * `if` and `while` conditions used to be compiled as values: `and`/`or`
 * (macros that expand to nested `if`s binding gensyms) materialized their
 * result through join copies and the consumer tested it again. Here a
 * condition is compiled into jumps instead. A form compiled with `want`
 * falls through when its truthiness equals `want`; the jumps taken when it
 * differs are collected on an "away" list for the caller to patch, and
 * jumps to the fall-through point itself on a "thru" list. Only these
 * forms are compiled in control context:
 *
 * - `(not x)`, `(nil? x)`, `(= nil x)`, `(not= nil x)` heads, resolved by
 *   the increment 1 classifier (`benderc_branch_cond`);
 * - after macro expansion, the `if` and `do` specials;
 * - everything else is a leaf: compiled as a value exactly as before and
 *   tested with one conditional jump.
 *
 * Inside an `if`, a branch that is the very symbol the condition tested
 * (the `and`/`or` expansions' `(if (def s v) rest s)`, `(if s s rest)`)
 * or a literal constant has a known truthiness on that path, so it emits
 * no code. A gensym binding `(def _s v)` whose only use is that branch is
 * not bound at all, so v itself is classified (a nil test in an `and`
 * operand becomes jmpni/jmpnn).
 *
 * Exactness: every leaf is compiled by benderc_value with default options,
 * in the order the value-context code compiled it, so its instructions,
 * faulting sourcemap entries, macro expansions, lints and errors are the
 * same. The control code itself is only forward jumps, which cannot fault
 * and are not quantum poll points (only calls and backward jumps poll), so
 * poll points are unchanged. A skipped symbol is still resolved (captures,
 * deprecation lints, use marks). Constant conditions keep the original
 * swap-and-throw-away path. A condition that is a single leaf emits exactly
 * the generation-2 instructions. */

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

#include <stdlib.h>

/* Generation 3 is the default; BENDER_CODEGEN_COALESCE=0 or a truthy
 * :no-coalesce-codegen key in the compile environment restores generation
 * 2 byte-for-byte. It needs the generation-2 base (superinstructions on). */
BENDERC_PRIVATE int benderc_ctlcond_codegen_requested(BenderTable *env, int superop_codegen) {
    if (!superop_codegen) return 0;
    if (bender_truthy(bender_table_get_keyword(env, "no-coalesce-codegen"))) return 0;
    const char *v = getenv("BENDER_CODEGEN_COALESCE");
    return !(v && v[0] == '0' && v[1] == '\0');
}

BENDERC_PRIVATE int32_t benderc_codegen_generation(const BenderCompiler *c) {
    if (!c->superop_codegen) return 1;
    return c->ctlcond_codegen ? BENDER_CODEGEN_GENERATION : 2;
}

static void cj_patch(BenderCompiler *c, const BendercJump *list, int32_t to) {
    for (int32_t i = 0; i < bender_v_count(list); i++) {
        int32_t pc = list[i].pc;
        if ((c->buffer[pc] & 0x7F) == JOP_JUMP) {
            check_24bit_jump(c, pc, to);
            c->buffer[pc] |= (uint32_t)(to - pc) << 8;
        } else {
            check_16bit_jump(c, pc, to);
            c->buffer[pc] |= (uint32_t)(to - pc) << 16;
        }
    }
}

static void cj_append(BendercJump **dst, const BendercJump *src) {
    for (int32_t i = 0; i < bender_v_count(src); i++) bender_v_push(*dst, src[i]);
}

static void cj_emit_jump(BenderCompiler *c, BendercJump **list) {
    BendercJump jump = {.pc = bender_v_count(c->buffer)};
    bender_v_push(*list, jump);
    benderc_emit(c, JOP_JUMP);
}

static void cj_free(BendercJumps *j) {
    bender_v_free(j->away);
    bender_v_free(j->thru);
    j->away = NULL;
    j->thru = NULL;
}

/* Resolve a result: a known outcome that differs from want leaves. */
static void cj_settle(BenderCompiler *c, int r, int want, BendercJumps *j) {
    if (r != BENDERC_CJ_DYN && (r == BENDERC_CJ_TRUE) != want) cj_emit_jump(c, &j->away);
}

static int cj_is_paren(Bender x, int32_t len) {
    if (!bender_checktype(x, BENDER_TUPLE)) return 0;
    BenderTuple t = bender_unwrap_tuple(x);
    if (bender_tuple_flag(t) & BENDER_TUPLE_FLAG_BRACKETCTOR) return 0;
    return bender_tuple_length(t) == len;
}

/* The symbol a condition form tests directly: a bare symbol, or the
 * symbol a `(def sym v)` binds (that form evaluates to sym's value). */
static const uint8_t *cj_tested_symbol(Bender a) {
    if (bender_checktype(a, BENDER_SYMBOL)) return bender_unwrap_symbol(a);
    if (cj_is_paren(a, 3)) {
        BenderTuple t = bender_unwrap_tuple(a);
        if (bender_symeq(t[0], "def") && bender_checktype(t[1], BENDER_SYMBOL))
            return bender_unwrap_symbol(t[1]);
    }
    return NULL;
}

/* Literal constants compile to constant slots with no code. */
static int cj_literal(Bender x, int *truth) {
    switch (bender_type(x)) {
        case BENDER_NIL:
        case BENDER_BOOLEAN:
        case BENDER_NUMBER:
        case BENDER_STRING:
        case BENDER_KEYWORD:
            *truth = bender_truthy(x);
            return 1;
        default:
            return 0;
    }
}

/* Does sym occur anywhere in form? Conservatively yes past a budget. */
static int cj_occurs(Bender form, const uint8_t *sym, int32_t *budget) {
    if (--*budget <= 0) return 1;
    switch (bender_type(form)) {
        case BENDER_SYMBOL:
            return bender_unwrap_symbol(form) == sym;
        case BENDER_TUPLE:
        case BENDER_ARRAY: {
            const Bender *data;
            int32_t len;
            bender_indexed_view(form, &data, &len);
            for (int32_t i = 0; i < len; i++)
                if (cj_occurs(data[i], sym, budget)) return 1;
            return 0;
        }
        case BENDER_STRUCT:
        case BENDER_TABLE: {
            const BenderKV *kvs;
            int32_t len, cap;
            bender_dictionary_view(form, &kvs, &len, &cap);
            for (int32_t i = 0; i < cap; i++) {
                if (bender_checktype(kvs[i].key, BENDER_NIL)) continue;
                if (cj_occurs(kvs[i].key, sym, budget) || cj_occurs(kvs[i].value, sym, budget)) return 1;
            }
            return 0;
        }
        default:
            return 0;
    }
}

/* A gensym (the exact `_XXXXXX` format of bender_symbol_gen: no shadow or
 * unused lint) bound nowhere but in `use`, which is that very symbol, and
 * absent from rest. A gensym is unique when created, so a form can only
 * refer to it if it was given it: rest, scanned before expansion, would
 * then contain it (a user-chosen `_name` that a macro in rest could emit
 * never qualifies). */
static int cj_private_gensym(const uint8_t *sym, Bender rest) {
    if (!sym || bender_string_length(sym) != 7 || sym[0] != '_') return 0;
    for (int i = 1; i < 7; i++) {
        uint8_t ch = sym[i];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) return 0;
    }
    int32_t budget = 4096;
    return !cj_occurs(rest, sym, &budget);
}

static int cj_form(BenderCompiler *c, Bender form, int want, BendercJumps *j, int full);

/* A form the value path compiled through benderc_value but this one does
 * not (a dropped def or if tuple) still takes its recursion depth, so the
 * "recursed too deeply" limit is reached at the same forms. */
static int cj_guard_enter(BenderCompiler *c) {
    c->recursion_guard--;
    if (c->result.status == BENDER_COMPILE_ERROR) return 0;
    if (c->recursion_guard <= 0) {
        benderc_cerror(c, "recursed too deeply");
        return 0;
    }
    return 1;
}

/* A branch of an if whose truthiness may be known on its path. */
static int cj_branch(BenderCompiler *c, Bender x, const uint8_t *known_sym, int known_truth,
                     int want, BendercJumps *j) {
    int truth;
    if (known_sym && bender_checktype(x, BENDER_SYMBOL) && bender_unwrap_symbol(x) == known_sym) {
        benderc_resolve(c, known_sym, BENDERC_WPO_READ); /* same compile-time effects as reading it */
        return known_truth ? BENDERC_CJ_TRUE : BENDERC_CJ_FALSE;
    }
    if (cj_literal(x, &truth)) return truth ? BENDERC_CJ_TRUE : BENDERC_CJ_FALSE;
    return cj_form(c, x, want, j, 0);
}

static int cj_branch_known(Bender x, const uint8_t *known_sym, int known_truth, int *truth) {
    if (known_sym && bender_checktype(x, BENDER_SYMBOL) && bender_unwrap_symbol(x) == known_sym) {
        *truth = known_truth;
        return 1;
    }
    return cj_literal(x, truth);
}

/* Leaf: a value tested with one conditional jump (kind from the
 * increment 1 classifier). */
static int cj_leaf(BenderCompiler *c, Bender x, BendercCondKind kind, int want, BendercJumps *j,
                   BenderSourceMapping jumpmap) {
    BenderSlot s = benderc_value(benderc_fopts_default(c), x);
    /* After an error benderc_value yields constant nil; so does this. */
    if (c->result.status == BENDER_COMPILE_ERROR) s = benderc_cslot(bender_wrap_nil());
    if (s.flags & BENDER_SLOT_CONSTANT) {
        int holds;
        switch (kind) {
            case BENDERC_COND_FALSY:
                holds = !bender_truthy(s.constant);
                break;
            case BENDERC_COND_NIL:
                holds = bender_checktype(s.constant, BENDER_NIL);
                break;
            case BENDERC_COND_NOTNIL:
                holds = !bender_checktype(s.constant, BENDER_NIL);
                break;
            default:
                holds = bender_truthy(s.constant);
                break;
        }
        return holds ? BENDERC_CJ_TRUE : BENDERC_CJ_FALSE;
    }
    /* The jump carries the enclosing form's mapping, as when if/while
     * emitted it after compiling the condition value. */
    BenderSourceMapping m = c->current_mapping;
    c->current_mapping = jumpmap;
    uint8_t op = benderc_cond_false_jump(want ? kind : benderc_negate_cond(kind));
    BendercJump jump = {.pc = benderc_emit_si(c, op, s, 0, 0)};
    if (c->ssa_sink) jump.ssa_edge = benderc_ssa_cond_branch(c, j, s.ssa_value, op);
    bender_v_push(j->away, jump);
    c->current_mapping = m;
    return BENDERC_CJ_DYN;
}

/* A branch the caller proved and dropped (a gensym binding that is never
 * bound): known, not compiled. Thrown away, it only lints as benderc_throwaway
 * would for that symbol. */
#define CJ_SKIP_B 1
#define CJ_SKIP_C 2

static void cj_throwaway(BenderCompiler *c, Bender x, int skipped) {
    if (skipped)
        benderc_lintf(c, BENDER_C_LINT_STRICT, "dead code, consider removing %.4q", x);
    else if (!bender_checktype(x, BENDER_NIL))
        benderc_throwaway(benderc_fopts_default(c), x);
}

/* (if a b c) in control context. skip: CJ_SKIP_B (b is known true) or
 * CJ_SKIP_C (c is known false). */
static int cj_if(BenderCompiler *c, Bender a, Bender b, Bender cc, int want, BendercJumps *j, int skip,
                 Bender amap) {
    /* a is this if's own condition (classified in full, as benderc_if
     * does), unless it is the value of a dropped binding (amap). */
    int a_full = !bender_checktype(amap, BENDER_TUPLE);
    BenderScope ifscope, tempscope;
    BendercJumps ja = {0};
    int r, ra, tb = 1, tc = 0, rb, rc;
    const uint8_t *sym = cj_tested_symbol(a);
    int32_t mutations = 0;
    benderc_scope(&ifscope, c, 0, "if");
    /* (if (def _s v) b _s) with _s nowhere else: test v itself; _s is
     * never bound. */
    if (!skip && sym && !bender_checktype(a, BENDER_SYMBOL) && bender_checktype(cc, BENDER_SYMBOL) &&
            bender_unwrap_symbol(cc) == sym && cj_private_gensym(sym, b)) {
        amap = a;
        a = bender_unwrap_tuple(a)[2];
        a_full = 0;
        skip = CJ_SKIP_C;
    }
    if (skip) sym = NULL;
    int kb = (skip & CJ_SKIP_B) || cj_branch_known(b, sym, 1, &tb);
    int kc = (skip & CJ_SKIP_C) || cj_branch_known(cc, sym, 0, &tc);
    /* A branch known on its path takes the condition's jumps directly. */
    int a_want = (!kc && kb) ? 0 : 1;
    /* Capture the dynamic short-circuit form whose bypass arm needs no
     * evaluation. Both outcomes must retain the incoming mutable versions.
     * Refusal leaves the ordinary bytecode lowering in charge.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    if (c->ssa_sink) {
        j->ssa_compound = 1;
        if (kb == kc) benderc_ssa_refuse(c, "control-condition");
        mutations = benderc_ssa_cond_mutations(c);
    }
    {
        /* A dropped (def _s v) still lends v its mapping, as when the
         * def form was compiled. */
        BenderSourceMapping last = c->current_mapping;
        if (bender_checktype(amap, BENDER_TUPLE) && bender_tuple_sm_line(bender_unwrap_tuple(amap)) >= 0) {
            c->current_mapping.line = bender_tuple_sm_line(bender_unwrap_tuple(amap));
            c->current_mapping.column = bender_tuple_sm_column(bender_unwrap_tuple(amap));
        }
        /* The dropped def of the and pattern was one frame. */
        int sim = (skip & CJ_SKIP_C) && bender_checktype(amap, BENDER_TUPLE);
        ra = (!sim || cj_guard_enter(c)) ? cj_form(c, a, a_want, &ja, a_full) : BENDERC_CJ_FALSE;
        if (c->result.status != BENDER_COMPILE_ERROR) {
            if (sim) c->recursion_guard++;
            c->current_mapping = last;
        }
    }
    if (c->result.status == BENDER_COMPILE_ERROR) {
        /* The value path saw a constant nil condition here. */
        cj_free(&ja);
        ra = BENDERC_CJ_FALSE;
    }
    if (c->ssa_sink && (ra != BENDERC_CJ_DYN || mutations != benderc_ssa_cond_mutations(c)))
        benderc_ssa_refuse(c, "control-condition");
    if (ra != BENDERC_CJ_DYN && !bender_v_count(ja.away) && !bender_v_count(ja.thru)) {
        /* Constant condition: as benderc_if, compile the taken branch and
         * throw the other away. */
        int t = ra == BENDERC_CJ_TRUE;
        Bender taken = t ? b : cc, other = t ? cc : b;
        int taken_skip = skip & (t ? CJ_SKIP_B : CJ_SKIP_C);
        int other_skip = skip & (t ? CJ_SKIP_C : CJ_SKIP_B);
        benderc_scope(&tempscope, c, 0, "if-true");
        r = taken_skip ? (t ? BENDERC_CJ_TRUE : BENDERC_CJ_FALSE) : cj_branch(c, taken, NULL, 0, want, j);
        benderc_popscope(c);
        cj_throwaway(c, other, other_skip);
        benderc_popscope(c);
        /* The value path's if yields its target slot, never a constant, so
         * an if is never a constant condition for its consumer either: the
         * consumer compiles both of its own bodies, as before. */
        cj_settle(c, r, want, j);
        return BENDERC_CJ_DYN;
    }
    cj_settle(c, ra, a_want, &ja);
    if (a_want == 0) {
        /* b is known: a true goes where b's outcome goes. */
        cj_append((tb == want) ? &j->thru : &j->away, ja.away);
        benderc_scope(&tempscope, c, 0, "if-true");
        if (!(skip & CJ_SKIP_B)) cj_branch(c, b, sym, 1, want, j);
        benderc_popscope(c);
        cj_patch(c, ja.thru, bender_v_count(c->buffer));
        if (c->ssa_sink) benderc_ssa_cond_target(c, ja.thru, 1);
        benderc_scope(&tempscope, c, 0, "if-false");
        rc = (skip & CJ_SKIP_C) ? BENDERC_CJ_FALSE : cj_branch(c, cc, sym, 0, want, j);
        if (c->ssa_sink && rc != BENDERC_CJ_DYN) benderc_ssa_refuse(c, "control-condition");
        cj_settle(c, rc, want, j);
        benderc_popscope(c);
    } else if (kc) {
        /* c is known: a false goes where c's outcome goes. */
        cj_append((tc == want) ? &j->thru : &j->away, ja.away);
        cj_patch(c, ja.thru, bender_v_count(c->buffer));
        if (c->ssa_sink) benderc_ssa_cond_target(c, ja.thru, 1);
        benderc_scope(&tempscope, c, 0, "if-true");
        rb = (skip & CJ_SKIP_B) ? BENDERC_CJ_TRUE : cj_branch(c, b, sym, 1, want, j);
        if (c->ssa_sink && rb != BENDERC_CJ_DYN) benderc_ssa_refuse(c, "control-condition");
        cj_settle(c, rb, want, j);
        benderc_popscope(c);
        benderc_scope(&tempscope, c, 0, "if-false");
        if (!(skip & CJ_SKIP_C)) cj_branch(c, cc, sym, 0, want, j);
        benderc_popscope(c);
    } else {
        cj_patch(c, ja.thru, bender_v_count(c->buffer));
        benderc_scope(&tempscope, c, 0, "if-true");
        rb = cj_branch(c, b, sym, 1, want, j);
        if (rb != BENDERC_CJ_DYN && (rb == BENDERC_CJ_TRUE) != want) cj_emit_jump(c, &j->away);
        else cj_emit_jump(c, &j->thru);
        benderc_popscope(c);
        cj_patch(c, ja.away, bender_v_count(c->buffer));
        benderc_scope(&tempscope, c, 0, "if-false");
        cj_settle(c, cj_branch(c, cc, sym, 0, want, j), want, j);
        benderc_popscope(c);
    }
    cj_free(&ja);
    benderc_popscope(c);
    if (c->ssa_sink && mutations != benderc_ssa_cond_mutations(c))
        benderc_ssa_refuse(c, "control-condition");
    return BENDERC_CJ_DYN;
}

/* (do ...) in control context: as benderc_do, the last form decides. */
static int cj_do(BenderCompiler *c, int32_t argn, const Bender *argv, int want, BendercJumps *j) {
    BenderScope doscope;
    int r = BENDERC_CJ_FALSE; /* (do) is nil */
    if (argn == 0) {
        if (c->ssa_sink) benderc_ssa_refuse(c, "control-condition");
        return r;
    }
    BenderFopts subopts = benderc_fopts_default(c);
    benderc_scope(&doscope, c, 0, "do");
    /* The or expansion (do (def _g v) (if _g _g rest)), _g nowhere else:
     * (if v _g rest) with _g known true and never bound. */
    if (argn == 2 && cj_is_paren(argv[1], 4)) {
        const uint8_t *g = cj_tested_symbol(argv[0]);
        BenderTuple t = bender_unwrap_tuple(argv[1]);
        if (g && !bender_checktype(argv[0], BENDER_SYMBOL) && bender_symeq(t[0], "if") &&
                bender_checktype(t[1], BENDER_SYMBOL) && bender_unwrap_symbol(t[1]) == g &&
                bender_checktype(t[2], BENDER_SYMBOL) && bender_unwrap_symbol(t[2]) == g &&
                cj_private_gensym(g, t[3])) {
            BenderSourceMapping last = c->current_mapping;
            if (bender_tuple_sm_line(t) >= 0) {
                c->current_mapping.line = bender_tuple_sm_line(t);
                c->current_mapping.column = bender_tuple_sm_column(t);
            }
            /* The if tuple was one frame (its def sibling's frame is
             * taken by it: both at the same depth). */
            r = cj_guard_enter(c) ? cj_if(c, bender_unwrap_tuple(argv[0])[2], t[2], t[3], want, j, CJ_SKIP_B, argv[0])
                : BENDERC_CJ_FALSE;
            if (c->result.status != BENDER_COMPILE_ERROR) {
                c->recursion_guard++;
                c->current_mapping = last;
            }
            benderc_popscope(c);
            return r;
        }
    }
    /* A scoped condition evaluates its prefix on entry and each time
     * execution returns to this test. Preserve those rows in order; the
     * last form alone owns the outgoing edges. No new mutable version may
     * cross an edge without a matching condition phi.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    int32_t mutations = c->ssa_sink ? benderc_ssa_cond_mutations(c) : 0;
    for (int32_t i = 0; i < argn - 1; i++) {
        subopts.flags = BENDER_FOPTS_DROP;
        benderc_freeslot(c, benderc_value(subopts, argv[i]));
    }
    r = cj_form(c, argv[argn - 1], want, j, 0);
    if (c->ssa_sink && (r != BENDERC_CJ_DYN || mutations != benderc_ssa_cond_mutations(c)))
        benderc_ssa_refuse(c, "control-condition");
    benderc_popscope(c);
    return r;
}

/* Compile form so that it falls through when its truthiness is want.
 * Returns BENDERC_CJ_TRUE/FALSE when its truthiness is known (any code
 * emitted for side effects falls through, no jump was added), else
 * BENDERC_CJ_DYN. Known means exactly what the value path saw as a
 * constant slot: a constant leaf, possibly under not/nil? or as the last
 * form of a do; an if form never is. */
static int cj_form(BenderCompiler *c, Bender form, int want, BendercJumps *j, int full) {
    Bender inner = form;
    BendercCondKind kind = BENDERC_COND_TRUTHY;
    /* Quantum poll points stay those of generation 2: generation 2
     * lowered (nil? x) and (not x) (calls, so poll points) only in an if
     * or while condition itself (full); a nested operand only loses the
     * ldn/eq of (= nil x) / (not= nil x), which never poll. */
    if (full || cj_is_paren(form, 3)) kind = benderc_branch_cond(c, form, &inner);
    if (kind == BENDERC_COND_NIL || kind == BENDERC_COND_NOTNIL) {
        if (full) return cj_leaf(c, inner, kind, want, j, c->current_mapping);
        /* Nested: the value path compiled the (= nil x) tuple itself, one
         * frame deep and under its mapping, around x. */
        BenderSourceMapping last = c->current_mapping;
        BenderTuple t = bender_unwrap_tuple(form);
        if (!cj_guard_enter(c)) return BENDERC_CJ_FALSE;
        if (bender_tuple_sm_line(t) >= 0) {
            c->current_mapping.line = bender_tuple_sm_line(t);
            c->current_mapping.column = bender_tuple_sm_column(t);
        }
        int r = cj_leaf(c, inner, kind, want, j, last);
        if (c->result.status == BENDER_COMPILE_ERROR) return BENDERC_CJ_FALSE;
        c->current_mapping = last;
        c->recursion_guard++;
        return r;
    }
    if (kind == BENDERC_COND_FALSY) {
        int r = cj_form(c, inner, !want, j, 0);
        return r == BENDERC_CJ_DYN ? r : (r == BENDERC_CJ_TRUE ? BENDERC_CJ_FALSE : BENDERC_CJ_TRUE);
    }
    /* Truthiness of inner: form itself, or form under an even number of
     * nots (as benderc_if compiles the inner form). */
    form = inner;
    /* As benderc_value: guard, expand macros (updating the mapping), then
     * dispatch; the mapping is restored afterwards. */
    BenderSourceMapping last_mapping = c->current_mapping;
    c->recursion_guard--;
    if (c->result.status == BENDER_COMPILE_ERROR) return BENDERC_CJ_FALSE;
    if (c->recursion_guard <= 0) {
        benderc_cerror(c, "recursed too deeply");
        return BENDERC_CJ_FALSE;
    }
    const BenderSpecial *spec = NULL;
    int macroi = BENDER_MAX_MACRO_EXPAND;
    Bender x = form;
    while (macroi && c->result.status != BENDER_COMPILE_ERROR && macroexpand1(c, x, &x, &spec))
        macroi--;
    if (macroi == 0) {
        benderc_cerror(c, "recursed too deeply in macro expansion");
        return BENDERC_CJ_FALSE;
    }
    if (c->result.status == BENDER_COMPILE_ERROR) return BENDERC_CJ_FALSE;
    int r;
    const Bender *tup = spec ? bender_unwrap_tuple(x) : NULL;
    int32_t argn = spec ? bender_tuple_length(tup) - 1 : 0;
    if (spec && spec->compile == benderc_if && argn >= 2 && argn <= 3) {
        r = cj_if(c, tup[1], tup[2], argn == 3 ? tup[3] : bender_wrap_nil(), want, j, 0, bender_wrap_nil());
    } else if (spec && spec->compile == benderc_do) {
        r = cj_do(c, argn, tup + 1, want, j);
    } else {
        /* benderc_value re-expands nothing (x is expanded) and sets the
         * same mapping; keep the recursion depth of the value path. */
        c->recursion_guard++;
        r = cj_leaf(c, x, BENDERC_COND_TRUTHY, want, j, last_mapping);
        c->recursion_guard--;
    }
    if (c->result.status == BENDER_COMPILE_ERROR) return BENDERC_CJ_FALSE;
    c->current_mapping = last_mapping;
    c->recursion_guard++;
    return r;
}

BENDERC_PRIVATE int benderc_condjump(BenderCompiler *c, Bender form, int want, BendercJumps *j) {
    return cj_form(c, form, want, j, 1);
}

BENDERC_PRIVATE void benderc_condjump_patch(BenderCompiler *c, const BendercJump *list, int32_t to) {
    cj_patch(c, list, to);
}

BENDERC_PRIVATE void benderc_condjump_free(BendercJumps *j) {
    cj_free(j);
}
