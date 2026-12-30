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
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#endif

#ifdef BENDER_AMALG
#define BENDERC_PRIVATE static
#else
#define BENDERC_PRIVATE
#endif

/* AI-authored final, opcode-only guarded numeric selection. */
BENDERC_PRIVATE int benderc_numeric_requested(const BenderCompiler *c);
BENDERC_PRIVATE void benderc_numeric_finalize(BenderCompiler *c, BenderFuncDef *root);

/* AI-authored lexical evidence; these hooks are used only with a sink. */
BENDERC_PRIVATE void benderc_wpo_enter_scope(BenderCompiler *c);
BENDERC_PRIVATE void benderc_wpo_discard_scope(BenderCompiler *c);
BENDERC_PRIVATE void benderc_wpo_record(BenderCompiler *c, SymPair *pair, BenderWpoBindingKind kind);

/* AI-authored semantic shadow SSA. Values travel alongside the emitter's
 * slots, but these hooks never resolve identities through allocated storage. */
BENDERC_PRIVATE void benderc_ssa_init(BenderCompiler *c);
BENDERC_PRIVATE void benderc_ssa_deinit(BenderCompiler *c);
BENDERC_PRIVATE void benderc_ssa_enter(BenderCompiler *c);
BENDERC_PRIVATE void benderc_ssa_leave(BenderCompiler *c);
BENDERC_PRIVATE void benderc_ssa_finish(BenderCompiler *c, BenderFuncDef *def);
BENDERC_PRIVATE void benderc_ssa_publish(BenderCompiler *c);
BENDERC_PRIVATE void benderc_ssa_refuse(BenderCompiler *c, const char *reason);
BENDERC_PRIVATE void benderc_ssa_ignored_rest(BenderCompiler *c, int32_t arity);
BENDERC_PRIVATE void benderc_ssa_mutable_capture(BenderCompiler *c, int32_t owner);
BENDERC_PRIVATE void benderc_ssa_capture_cell(BenderCompiler *c, BenderSlot slot);
typedef struct {
    int32_t binding;
    int32_t owner;
} BenderCellTarget;
BENDERC_PRIVATE BenderSlot benderc_resolve_target(BenderCompiler *c, const uint8_t *sym,
                                                BenderWpoBindingKind use, BenderCellTarget *target);
BENDERC_PRIVATE void benderc_ssa_cell_load(BenderCompiler *c, BenderSlot src);
BENDERC_PRIVATE void benderc_ssa_check_cell_immediate(BenderCompiler *c, int32_t lhs);
BENDERC_PRIVATE int32_t benderc_ssa_cell_store(BenderFopts opts, BenderCellTarget target,
                                              const uint8_t *sym, BenderSlot dest, int32_t value, int32_t start);
BENDERC_PRIVATE int32_t benderc_ssa_constant(BenderCompiler *c, Bender x, const uint8_t *name);
BENDERC_PRIVATE int32_t benderc_ssa_name(BenderCompiler *c, const uint8_t *sym, int32_t param,
                                       int32_t initializer, int32_t *binding);
BENDERC_PRIVATE int32_t benderc_ssa_self(BenderCompiler *c, const uint8_t *sym);
BENDERC_PRIVATE int32_t benderc_ssa_read(BenderCompiler *c, const SymPair *pair, int32_t owner, int mutable);
BENDERC_PRIVATE void benderc_ssa_local(BenderCompiler *c, int32_t declaration);
BENDERC_PRIVATE int32_t benderc_ssa_write_target(BenderCompiler *c, const SymPair *pair, int32_t owner);
BENDERC_PRIVATE int32_t benderc_ssa_write(BenderCompiler *c, int32_t declaration, int32_t value);
BENDERC_PRIVATE void benderc_ssa_check_slot(BenderCompiler *c, BenderSlot slot);
BENDERC_PRIVATE int32_t benderc_ssa_pair(BenderCompiler *c, const BenderSlot *args);
BENDERC_PRIVATE int32_t benderc_ssa_array(BenderCompiler *c, const BenderSlot *args);
BENDERC_PRIVATE int32_t benderc_ssa_table(BenderCompiler *c, const BenderSlot *args);
BENDERC_PRIVATE int32_t benderc_ssa_tuple_build(BenderCompiler *c, const BenderSlot *args, int bracket);
BENDERC_PRIVATE int32_t benderc_ssa_binary(BenderCompiler *c, uint32_t tag, const BenderSlot *args);
BENDERC_PRIVATE int32_t benderc_ssa_reduce_step(BenderCompiler *c, int op, int32_t lhs, int32_t rhs);
BENDERC_PRIVATE int32_t benderc_ssa_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args);
BENDERC_PRIVATE int32_t benderc_ssa_boot_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args);
BENDERC_PRIVATE void benderc_ssa_check_binding_pattern(BenderCompiler *c, Bender pattern);
BENDERC_PRIVATE int32_t benderc_ssa_destructure_index(BenderCompiler *c, BenderSlot receiver, int32_t index, int32_t pc);
BENDERC_PRIVATE int32_t benderc_ssa_register_varop_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args);
BENDERC_PRIVATE int32_t benderc_ssa_closure(BenderCompiler *c, int32_t child);
BENDERC_PRIVATE void benderc_ssa_return(BenderCompiler *c, int32_t value);
typedef struct {
    int32_t *versions;
    int32_t locals, left_end, right;
} BenderSsaIf;

typedef struct BenderSsaWhile {
    int32_t *breaks;
    int32_t preheader, header, first_phi, locals, index;
} BenderSsaWhile;

BENDERC_PRIVATE void benderc_ssa_if(BenderCompiler *c, BenderSsaIf *flow, int32_t value, uint8_t false_jump);
BENDERC_PRIVATE void benderc_ssa_if_arms(BenderCompiler *c, BenderSsaIf *flow, int32_t right);
BENDERC_PRIVATE void benderc_ssa_else(BenderCompiler *c, BenderSsaIf *flow);
BENDERC_PRIVATE int32_t benderc_ssa_join(BenderCompiler *c, BenderSsaIf *flow, int32_t left, int32_t right);
BENDERC_PRIVATE void benderc_ssa_while(BenderCompiler *c, BenderSsaWhile *flow);
BENDERC_PRIVATE void benderc_ssa_while_forever(BenderFopts opts, BenderSsaWhile *flow, Bender test);
BENDERC_PRIVATE void benderc_ssa_while_test(BenderCompiler *c, BenderSsaWhile *flow, int32_t value, uint8_t false_jump);
BENDERC_PRIVATE void benderc_ssa_while_arms(BenderCompiler *c, BenderSsaWhile *flow, int32_t test, int32_t exit);
BENDERC_PRIVATE void benderc_ssa_while_end(BenderCompiler *c, const BenderSsaWhile *flow);
BENDERC_PRIVATE void benderc_ssa_break(BenderCompiler *c, const BenderScope *target);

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
BENDERC_PRIVATE BenderSlot benderc_recur(BenderFopts opts, int32_t argn, const Bender *argv);
BENDERC_PRIVATE int benderc_recur_shadowed(BenderCompiler *c, const uint8_t *name);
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
BENDERC_PRIVATE BendercCondKind benderc_negate_cond(BendercCondKind kind);

/* AI-authored (bytecode increment 3): conditions compiled in control
 * context (specials_ctlcond.c), used by if and while. A form compiled with
 * `want` falls through when its truthiness equals want; `away` collects the
 * jumps taken when it differs, `thru` jumps to the fall-through point.
 * benderc_condjump returns BENDERC_CJ_TRUE/FALSE when the truthiness is
 * known (no jump was added), else BENDERC_CJ_DYN. */
typedef struct {
    int32_t pc;
    int32_t ssa_edge;
} BendercJump;

typedef struct {
    BendercJump *away;
    BendercJump *thru;
    int32_t ssa_test;
    int ssa_compound;
} BendercJumps;
#define BENDERC_CJ_DYN 0
#define BENDERC_CJ_TRUE 1
#define BENDERC_CJ_FALSE 2
BENDERC_PRIVATE int benderc_ctlcond_codegen_requested(BenderTable *env, int superop_codegen);
BENDERC_PRIVATE int32_t benderc_codegen_generation(const BenderCompiler *c);
BENDERC_PRIVATE int benderc_condjump(BenderCompiler *c, Bender form, int want, BendercJumps *j);
BENDERC_PRIVATE void benderc_condjump_patch(BenderCompiler *c, const BendercJump *list, int32_t to);
BENDERC_PRIVATE void benderc_condjump_free(BendercJumps *j);
BENDERC_PRIVATE int32_t benderc_ssa_cond_mutations(BenderCompiler *c);
BENDERC_PRIVATE int32_t benderc_ssa_cond_branch(BenderCompiler *c, BendercJumps *j, int32_t value, uint8_t op);
BENDERC_PRIVATE int32_t benderc_ssa_cond_target(BenderCompiler *c, const BendercJump *list, int fallthrough);
/* Generation-3 if (from the condition on) and while (specials_ctlflow.c). */
BENDERC_PRIVATE BenderSlot benderc_if_ctlcond(BenderFopts opts, Bender condform, Bender truebody,
        Bender falsebody, BenderSlot target);
BENDERC_PRIVATE BenderSlot benderc_while_ctlcond(BenderFopts opts, int32_t argn, const Bender *argv);

/* Macro expansion step (compile_value.c), shared with the control-context
 * condition compiler. */
BENDERC_PRIVATE int macroexpand1(BenderCompiler *c, Bender x, Bender *out, const BenderSpecial **spec);

/* Call compilation (compile_call.c), used by benderc_value. */
BENDERC_PRIVATE BenderSlot benderc_call(BenderFopts opts, BenderSlot *slots, BenderSlot fun, const Bender *form);

BENDERC_PRIVATE int benderc_slot_can_be_imm(BenderSlot slot, int8_t *out);

/* AI-authored self tail calls as jumps (compile_selftail.c). fn calls
 * begin right after binding its self slot when every parameter is a plain
 * symbol; benderc_call tries the jump before emitting a tail call and
 * returns 1 when it emitted one. */
BENDERC_PRIVATE void benderc_selftail_begin(BenderCompiler *c, BenderSlot self, int32_t arity);
BENDERC_PRIVATE int benderc_selftail_try(BenderFopts opts, BenderSlot *slots, BenderSlot fun);

#endif
