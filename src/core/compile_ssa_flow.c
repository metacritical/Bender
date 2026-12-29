/* AI-authored structured CFG and mutable-local versions for semantic capture. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "compile_ssa_internal.h"
#include "vector.h"
#endif

static int32_t ssa_block(BenderSsaFunction *fn) {
    int32_t id = bender_v_count(fn->blocks);
    SsaBlock block = {0};
    bender_v_push(fn->blocks, block);
    return id;
}

static int32_t ssa_split(BenderCompiler *c, BenderSsaFunction *fn, int32_t value, uint8_t false_jump) {
    if (!value) {
        benderc_ssa_refuse(c, "condition-value");
        return -1;
    }
    /* Normalize lowered nil tests to equality, with truthy/falsy successors. */
    if (false_jump == JOP_JUMP_IF_NIL || false_jump == JOP_JUMP_IF_NOT_NIL) {
        int32_t nil = benderc_ssa_constant(c, bender_wrap_nil(), NULL);
        value = benderc_ssa_emit(c, (SsaValue){
            .op = SSA_EQ, .type = SSA_BOOLEAN, .operands.args = {value, nil}
        });
    }
    if (!benderc_ssa_emit(c, (SsaValue){
                .op = SSA_BRANCH, .type = SSA_BOTTOM, .operands.args = {value}
            })) return -1;
    int32_t left = ssa_block(fn);
    int32_t right = ssa_block(fn);
    int invert = false_jump == JOP_JUMP_IF || false_jump == JOP_JUMP_IF_NIL;
    fn->blocks[fn->current_block] = (SsaBlock){{invert ? right : left, invert ? left : right}, 2};
    fn->current_block = left;
    return right;
}

static int ssa_jump(BenderCompiler *c) {
    return benderc_ssa_emit(c, (SsaValue){.op = SSA_JUMP, .type = SSA_BOTTOM}) != 0;
}

static int32_t ssa_join_phi(BenderCompiler *c, int32_t left, int32_t right,
                            int32_t left_block, int32_t right_block, int32_t binding) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    SsaType left_type = benderc_ssa_type(fn, left);
    return benderc_ssa_emit(c, (SsaValue){
        .op = SSA_PHI, .type = left_type == benderc_ssa_type(fn, right) ? left_type : SSA_ANY,
        .operands.args = {left, right}, .preds = {left_block, right_block}, .binding = binding
    });
}

BENDERC_PRIVATE void benderc_ssa_if(BenderCompiler *c, BenderSsaIf *flow, int32_t value, uint8_t false_jump) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    flow->right = ssa_split(c, fn, value, false_jump);
    if (flow->right < 0) return;
    flow->locals = bender_v_count(fn->locals);
    for (int32_t i = 0; i < flow->locals; i++) bender_v_push(flow->versions, fn->locals[i].version);
}

BENDERC_PRIVATE void benderc_ssa_else(BenderCompiler *c, BenderSsaIf *flow) {
    if (!ssa_jump(c)) return;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    flow->left_end = fn->current_block;
    fn->current_block = flow->right;
    for (int32_t i = 0; i < flow->locals; i++) {
        int32_t left = fn->locals[i].version;
        fn->locals[i].version = flow->versions[i];
        flow->versions[i] = left;
    }
}

BENDERC_PRIVATE int32_t benderc_ssa_join(BenderCompiler *c, BenderSsaIf *flow, int32_t left, int32_t right) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    int32_t result = 0;
    if (fn && !fn->refusal) {
        if (!left || !right) {
            benderc_ssa_refuse(c, "join-value");
        } else if (ssa_jump(c)) {
            int32_t right_end = fn->current_block;
            int32_t join = ssa_block(fn);
            fn->blocks[flow->left_end] = (SsaBlock){{join}, 1};
            fn->blocks[right_end] = (SsaBlock){{join}, 1};
            fn->current_block = join;
            for (int32_t i = 0; i < flow->locals; i++) {
                SsaLocal *local = fn->locals + i;
                if (flow->versions[i] != local->version)
                    local->version = ssa_join_phi(c, flow->versions[i], local->version,
                                                  flow->left_end, right_end, local->binding);
            }
            result = ssa_join_phi(c, left, right, flow->left_end, right_end, 0);
        }
    }
    bender_v_free(flow->versions);
    return result;
}

BENDERC_PRIVATE BenderSsaWhile benderc_ssa_while(BenderCompiler *c) {
    BenderSsaWhile flow = {0};
    if (!ssa_jump(c)) return flow;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    flow.preheader = fn->current_block;
    flow.header = ssa_block(fn);
    flow.locals = bender_v_count(fn->locals);
    fn->blocks[flow.preheader] = (SsaBlock){{flow.header}, 1};
    fn->current_block = flow.header;
    flow.first_phi = bender_v_count(fn->values) + 1;

    /* Reserve header versions before seeing the condition or body. Unknown
     * backedge inputs widen these phis; ordinary derived type rules then
     * remain sound without compiling or expanding the source a second time. */
    for (int32_t i = 0; i < flow.locals; i++) {
        SsaLocal *local = fn->locals + i;
        int32_t phi = benderc_ssa_emit(c, (SsaValue){
            .op = SSA_PHI, .type = SSA_ANY, .operands.args = {local->version},
            .preds = {flow.preheader}, .binding = local->binding
        });
        if (!phi) break;
        local->version = phi;
    }
    return flow;
}

BENDERC_PRIVATE void benderc_ssa_while_test(BenderCompiler *c, BenderSsaWhile *flow,
                                           int32_t value, uint8_t false_jump) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    /* One branching test block, with the same versions on its two outgoing
     * edges. Tests that introduce, assign or branch over locals are refused. */
    if (fn->current_block != flow->header || bender_v_count(fn->locals) != flow->locals) {
        benderc_ssa_refuse(c, "loop-condition");
        return;
    }
    for (int32_t i = 0; i < flow->locals; i++) {
        if (fn->locals[i].version != flow->first_phi + i) {
            benderc_ssa_refuse(c, "loop-condition");
            return;
        }
    }
    int32_t exit = ssa_split(c, fn, value, false_jump);
    if (exit < 0) return;
    flow->index = bender_v_count(fn->loops);
    SsaLoop loop = {flow->preheader, flow->header, fn->current_block, -1, exit};
    bender_v_push(fn->loops, loop);
}

BENDERC_PRIVATE void benderc_ssa_while_end(BenderCompiler *c, const BenderSsaWhile *flow) {
    if (!ssa_jump(c)) return;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    SsaLoop *loop = fn->loops + flow->index;
    loop->latch = fn->current_block;
    fn->blocks[loop->latch] = (SsaBlock){{loop->header}, 1};
    for (int32_t i = 0; i < flow->locals; i++) {
        int32_t handle = flow->first_phi + i;
        SsaValue *phi = fn->values + handle - 1;
        SsaLocal *local = fn->locals + i;
        phi->operands.args[1] = local->version;
        phi->preds[1] = loop->latch;
        /* On a failed test, see the header version, including the zero-trip
         * path. A self-input means no iteration changes this binding. */
        local->version = local->version == handle ? phi->operands.args[0] : handle;
    }
    fn->current_block = loop->exit;
}

BENDERC_PRIVATE void benderc_ssa_prune_loop_phis(BenderSsaFunction *fn) {
    int32_t remap[SSA_MAX_FUNCTION_VALUES + 1] = {0};
    int32_t next = 0;
    int32_t count = bender_v_count(fn->values);
    for (int32_t i = 0; i < count; i++) {
        SsaValue value = fn->values[i];
        /* Only header phis can have a self-input, and their entry input is
         * already mapped. Any result typed using :any stays valid. */
        if (value.op == SSA_PHI && value.operands.args[1] == i + 1) {
            remap[i + 1] = remap[value.operands.args[0]];
        } else {
            fn->values[next++] = value;
            remap[i + 1] = next;
        }
    }
    bender_v__cnt(fn->values) = next;
    for (int32_t i = 0; i < next; i++) {
        SsaValue *value = fn->values + i;
        if (value->op == SSA_CALL) continue;
        value->operands.args[0] = remap[value->operands.args[0]];
        value->operands.args[1] = remap[value->operands.args[1]];
    }
    for (int32_t i = 0; i < bender_v_count(fn->call_operands); i++)
        fn->call_operands[i] = remap[fn->call_operands[i]];
}
