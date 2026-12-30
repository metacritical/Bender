/* AI-authored structured CFG and mutable-local versions for semantic capture. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "compile_ssa_internal.h"
#include "vector.h"
#endif

enum {
    SSA_MAX_BREAK_SNAPSHOT_ITEMS = 16384,
    SSA_MAX_EXIT_OPERAND_ITEMS = 65536
};

static int32_t ssa_block(BenderSsaFunction *fn) {
    int32_t id = bender_v_count(fn->blocks);
    SsaBlock block = {0};
    bender_v_push(fn->blocks, block);
    return id;
}

static int ssa_branch(BenderCompiler *c, int32_t value, uint8_t false_jump) {
    if (!value) {
        benderc_ssa_refuse(c, "condition-value");
        return 0;
    }
    /* Normalize lowered nil tests to equality, with truthy/falsy successors. */
    if (false_jump == JOP_JUMP_IF_NIL || false_jump == JOP_JUMP_IF_NOT_NIL) {
        int32_t nil = benderc_ssa_constant(c, bender_wrap_nil(), NULL);
        value = benderc_ssa_emit(c, (SsaValue){
            .op = SSA_EQ, .type = SSA_BOOLEAN, .operands.args = {value, nil}
        });
    }
    return benderc_ssa_emit(c, (SsaValue){
        .op = SSA_BRANCH, .type = SSA_BOTTOM, .operands.args = {value}
    }) != 0;
}

static int ssa_jump_when_truthy(uint8_t op) {
    return op == JOP_JUMP_IF || op == JOP_JUMP_IF_NIL;
}

static int32_t ssa_split(BenderCompiler *c, BenderSsaFunction *fn, int32_t value, uint8_t false_jump) {
    if (!ssa_branch(c, value, false_jump)) return -1;
    int32_t left = ssa_block(fn);
    int32_t right = ssa_block(fn);
    int invert = ssa_jump_when_truthy(false_jump);
    fn->blocks[fn->current_block] = (SsaBlock){{invert ? right : left, invert ? left : right}, 2};
    fn->current_block = left;
    return right;
}

static int ssa_jump(BenderCompiler *c) {
    return benderc_ssa_emit(c, (SsaValue){.op = SSA_JUMP, .type = SSA_BOTTOM}) != 0;
}

/* A pending condition edge identifies the branch block and its taken arm
 * (zero means no edge). Resolve the same sets of edges as the bytecode
 * emitter. A thru merge also connects the live fallthrough with a virtual
 * jump. No condition values are materialized across these edges.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
BENDERC_PRIVATE int32_t benderc_ssa_cond_branch(BenderCompiler *c, BendercJumps *j, int32_t value, uint8_t op) {
    if (!ssa_branch(c, value, op)) return 0;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    int32_t block = fn->current_block;
    int32_t fallthrough = ssa_block(fn);
    int taken = !ssa_jump_when_truthy(op);
    fn->blocks[block].count = 2;
    fn->blocks[block].succ[!taken] = fallthrough;
    fn->current_block = fallthrough;
    j->ssa_test = block;
    return 1 + 2 * block + taken;
}

BENDERC_PRIVATE int32_t benderc_ssa_cond_target(BenderCompiler *c, const BendercJump *list, int fallthrough) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return -1;
    if (fn->current_block < 0) {
        benderc_ssa_refuse(c, "control-condition");
        return -1;
    }
    if (!bender_v_count(list)) {
        if (fallthrough) return fn->current_block;
        benderc_ssa_refuse(c, "control-condition");
        return -1;
    }
    for (int32_t i = 0; i < bender_v_count(list); i++) {
        if (!list[i].ssa_edge) {
            benderc_ssa_refuse(c, "control-condition");
            return -1;
        }
    }
    int32_t target;
    if (fallthrough && bender_v_last(fn->values).block != fn->current_block) {
        target = fn->current_block;
    } else {
        if (fallthrough && !ssa_jump(c)) return -1;
        target = ssa_block(fn);
        if (fallthrough) {
            fn->blocks[fn->current_block] = (SsaBlock){{target}, 1};
            fn->current_block = target;
        }
    }
    for (int32_t i = 0; i < bender_v_count(list); i++) {
        int32_t edge = list[i].ssa_edge - 1;
        fn->blocks[edge / 2].succ[edge % 2] = target;
    }
    return target;
}

BENDERC_PRIVATE int32_t benderc_ssa_cond_mutations(BenderCompiler *c) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    return fn ? fn->mutable_events : 0;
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
    benderc_ssa_if_arms(c, flow, ssa_split(c, fn, value, false_jump));
}

BENDERC_PRIVATE void benderc_ssa_if_arms(BenderCompiler *c, BenderSsaIf *flow, int32_t right) {
    if (right < 0) return;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    flow->right = right;
    /* Conditions reach the split with shared versions. Snapshot the live
     * prefix; each arm's scope removes its own locals before the merge.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    flow->locals = bender_v_count(fn->locals);
    for (int32_t i = 0; i < flow->locals; i++) bender_v_push(flow->versions, fn->locals[i].version);
}

static int ssa_if_check_arm(BenderCompiler *c, BenderSsaFunction *fn, const BenderSsaIf *flow, int32_t other) {
    /* Only a fallthrough arm can join. Its exit must be open and retain the
     * original lexical prefix.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    int32_t block = fn->current_block;
    if (!flow->right || bender_v_count(fn->locals) != flow->locals ||
            (block >= 0 && (block == other || fn->blocks[block].count))) {
        benderc_ssa_refuse(c, "control-join");
        return 0;
    }
    return 1;
}

BENDERC_PRIVATE void benderc_ssa_else(BenderCompiler *c, BenderSsaIf *flow) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal || !ssa_if_check_arm(c, fn, flow, flow->right)) return;
    flow->left_end = fn->current_block;
    if (flow->left_end >= 0 && !ssa_jump(c)) return;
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
    if (fn && !fn->refusal && ssa_if_check_arm(c, fn, flow, flow->left_end)) {
        int32_t right_end = fn->current_block;
        if ((flow->left_end >= 0 && !left) || (right_end >= 0 && !right)) {
            benderc_ssa_refuse(c, "join-value");
        } else if (flow->left_end < 0) {
            result = right_end < 0 ? 0 : right;
        } else if (right_end < 0) {
            /* The left arm's jump skips the bytecode of the right arm.
             * Only its versions and result reach the continuation.
             * AI-authored by OpenAI GPT-6.2 Sol Fast. */
            int32_t join = ssa_block(fn);
            fn->blocks[flow->left_end] = (SsaBlock){{join}, 1};
            fn->current_block = join;
            for (int32_t i = 0; i < flow->locals; i++)
                fn->locals[i].version = flow->versions[i];
            result = left;
        } else if (ssa_jump(c)) {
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

BENDERC_PRIVATE void benderc_ssa_while(BenderCompiler *c, BenderSsaWhile *flow) {
    if (!ssa_jump(c)) return;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    flow->preheader = fn->current_block;
    flow->header = ssa_block(fn);
    flow->locals = bender_v_count(fn->locals);
    fn->blocks[flow->preheader] = (SsaBlock){{flow->header}, 1};
    fn->current_block = flow->header;
    flow->first_phi = bender_v_count(fn->values) + 1;

    /* Reserve header versions before seeing the condition or body. Unknown
     * backedge inputs widen these phis; ordinary derived type rules then
     * remain sound without compiling or expanding the source a second time. */
    for (int32_t i = 0; i < flow->locals; i++) {
        SsaLocal *local = fn->locals + i;
        int32_t phi = benderc_ssa_emit(c, (SsaValue){
            .op = SSA_PHI, .type = SSA_ANY, .operands.args = {local->version},
            .preds = {flow->preheader}, .binding = local->binding
        });
        if (!phi) break;
        local->version = phi;
    }
}

static int ssa_while_versions(BenderCompiler *c, const BenderSsaWhile *flow, int32_t test) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return 0;
    /* Both outcomes must see exactly the loop-header versions. A compound
     * test also checks mutable events across all its short-circuit paths.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    if (test != flow->header || bender_v_count(fn->locals) != flow->locals) {
        benderc_ssa_refuse(c, "loop-condition");
        return 0;
    }
    for (int32_t i = 0; i < flow->locals; i++) {
        if (fn->locals[i].version != flow->first_phi + i) {
            benderc_ssa_refuse(c, "loop-condition");
            return 0;
        }
    }
    return 1;
}

static void ssa_while_body(BenderCompiler *c, BenderSsaWhile *flow, int32_t exit) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    flow->index = bender_v_count(fn->loops);
    SsaLoop loop = {flow->preheader, flow->header, fn->current_block, -1, exit};
    bender_v_push(fn->loops, loop);
    c->scope->ssa_while = flow;
}

/* A tail loop with a literal true test starts its body in the header.
 * There is no failed-test edge. Keep computed tests and breaks out of
 * this shape until their distinct exit semantics are modeled.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDERC_PRIVATE void benderc_ssa_while_forever(BenderFopts opts, BenderSsaWhile *flow, Bender test) {
    BenderCompiler *c = opts.compiler;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    if (!(opts.flags & BENDER_FOPTS_TAIL) || !bender_checktype(test, BENDER_BOOLEAN) ||
            !bender_truthy(test)) {
        benderc_ssa_refuse(c, "special-form");
        return;
    }
    if (ssa_while_versions(c, flow, fn->current_block)) ssa_while_body(c, flow, SSA_NO_NORMAL_EXIT);
}

BENDERC_PRIVATE void benderc_ssa_while_test(BenderCompiler *c, BenderSsaWhile *flow,
                                           int32_t value, uint8_t false_jump) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || !ssa_while_versions(c, flow, fn->current_block)) return;
    int32_t exit = ssa_split(c, fn, value, false_jump);
    if (exit >= 0) ssa_while_body(c, flow, exit);
}

BENDERC_PRIVATE void benderc_ssa_while_arms(BenderCompiler *c, BenderSsaWhile *flow, int32_t test, int32_t exit) {
    if (exit >= 0 && ssa_while_versions(c, flow, test))
        ssa_while_body(c, flow, exit);
}

BENDERC_PRIVATE void benderc_ssa_break(BenderCompiler *c, const BenderScope *target) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    BenderSsaWhile *flow = target->ssa_while;
    if (!flow || target->ssa_function != c->scope->ssa_function ||
            bender_v_count(fn->locals) < flow->locals || fn->loops[flow->index].exit < 0) {
        benderc_ssa_refuse(c, "special-form");
        return;
    }
    if (bender_v_count(flow->breaks) + 1 + flow->locals > SSA_MAX_BREAK_SNAPSHOT_ITEMS) {
        benderc_ssa_refuse(c, "loop-exit-budget");
        return;
    }
    if (!ssa_jump(c)) return;
    /* The real break lands at the failed-test destination. Save just the
     * bindings visible after this while, after evaluating its operand.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    int32_t block = fn->current_block;
    bender_v_push(flow->breaks, block);
    for (int32_t i = 0; i < flow->locals; i++)
        bender_v_push(flow->breaks, fn->locals[i].version);
    fn->blocks[block] = (SsaBlock){{fn->loops[flow->index].exit}, 1};
    fn->current_block = -1;
}

static void ssa_while_exits(BenderCompiler *c, BenderSsaFunction *fn, const BenderSsaWhile *flow) {
    const SsaLoop *loop = fn->loops + flow->index;
    int32_t width = 1 + flow->locals;
    int32_t break_items = bender_v_count(flow->breaks);
    /* Each test or break predecessor has its own terminator row, so the
     * value budget bounds the number of predecessors. Condition blocks are
     * allocated before the exit; break blocks are reached from the body.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    int32_t preds[SSA_MAX_FUNCTION_VALUES];
    int32_t tests = 0;
    for (int32_t block = loop->header; block < loop->exit; block++) {
        if (block == loop->body) continue;
        const SsaBlock *test = fn->blocks + block;
        for (int arm = 0; arm < test->count; arm++) {
            if (test->succ[arm] == loop->exit) {
                preds[tests++] = block;
                break;
            }
        }
    }
    int32_t count = tests;
    for (int32_t edge = 0; edge < break_items; edge += width)
        preds[count++] = flow->breaks[edge];

    for (int32_t i = 0; i < flow->locals; i++) {
        SsaLocal *local = fn->locals + i;
        int32_t normal = local->version;
        int32_t header = flow->first_phi + i;
        int changed = 0;
        for (int32_t edge = 0; edge < break_items; edge += width) {
            int32_t version = flow->breaks[edge + 1 + i];
            if (version != normal && version != header) {
                changed = 1;
                break;
            }
        }
        if (!changed) continue;
        int32_t start = bender_v_count(fn->operand_lists);
        if (start + 2 * count > SSA_MAX_EXIT_OPERAND_ITEMS) {
            benderc_ssa_refuse(c, "loop-exit-budget");
            return;
        }
        int32_t phi = benderc_ssa_emit(c, (SsaValue){
            .op = SSA_PHI, .type = SSA_ANY, .binding = local->binding,
            .exit_phi = 1, .operands.list = {start, count}
        });
        if (!phi) return;
        /* The continuation begins after the closing bytecode jump, whose
         * PC is still current while capturing the latch and exit.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        fn->values[phi - 1].pc++;
        for (int32_t test = 0; test < tests; test++) bender_v_push(fn->operand_lists, normal);
        for (int32_t edge = 0; edge < break_items; edge += width)
            bender_v_push(fn->operand_lists, flow->breaks[edge + 1 + i]);
        for (int32_t pred = 0; pred < count; pred++) bender_v_push(fn->operand_lists, preds[pred]);
        local->version = phi;
    }
}

static void ssa_while_finish(BenderCompiler *c, const BenderSsaWhile *flow) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    if (c->scope->ssa_while != flow || fn->current_block < 0 ||
            fn->blocks[fn->current_block].count || bender_v_count(fn->locals) < flow->locals) {
        /* A source loop needs an open latch with all loop-carried bindings.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        benderc_ssa_refuse(c, "special-form");
        return;
    }
    if (!ssa_jump(c)) return;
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
    if (bender_v_count(flow->breaks)) ssa_while_exits(c, fn, flow);
}

BENDERC_PRIVATE void benderc_ssa_while_end(BenderCompiler *c, const BenderSsaWhile *flow) {
    if (c->scope->flags & BENDER_SCOPE_CLOSURE) benderc_ssa_refuse(c, "loop");
    ssa_while_finish(c, flow);
    c->scope->ssa_while = NULL;
    bender_v_free(flow->breaks);
}

BENDERC_PRIVATE void benderc_ssa_prune_values(BenderSsaFunction *fn) {
    int32_t remap[SSA_MAX_FUNCTION_HANDLES + 1] = {0};
    int32_t next = 0;
    int32_t count = bender_v_count(fn->values);
    /* Reuse the phi/self renumbering pass for late cell loads. Keep the
     * original rows available until all late operands have been checked.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    SsaValue *ordered = NULL;
    if (fn->late_inputs) {
        for (int32_t i = 0; i < count; i++) {
            const SsaValue *v = fn->values + i;
            const int32_t *args = v->operands.args;
            int32_t n = 2;
            if (ssa_has_operand_list(v)) {
                n = v->operands.list.count;
                if (!n) continue;
                args = fn->operand_lists + v->operands.list.start;
            }
            for (int32_t j = 0; j < n; j++) {
                int32_t h = args[j];
                if (!h || !fn->values[h - 1].late_input) continue;
                const SsaValue *load = fn->values + h - 1;
                if (j || h > i || remap[h] || ssa_late_input(fn, v) != h ||
                        load->block != v->block || load->pc != v->pc) {
                    fn->refusal = "deferred-mutable-operand";
                    return;
                }
                remap[h] = -1;
            }
        }
        for (int32_t i = 0; i < count; i++) {
            if (fn->values[i].late_input && !remap[i + 1]) {
                fn->refusal = "deferred-mutable-operand";
                return;
            }
        }
    }
    for (int32_t i = 0; i < count; i++) {
        SsaValue value = fn->values[i];
        if (value.late_input) continue;
        /* Only header phis can have a self-input, and their entry input is
         * already mapped. Any result typed using :any stays valid. */
        if (value.op == SSA_PHI && !value.exit_phi && value.operands.args[1] == i + 1) {
            remap[i + 1] = remap[value.operands.args[0]];
        } else if (value.op == SSA_SELF && !value.binding) {
            /* An unused LOAD_SELF need not appear in the shadow graph.
             * AI-authored by OpenAI GPT-6.2 Sol Fast. */
            continue;
        } else {
            if (fn->late_inputs) {
                int32_t h = ssa_late_input(fn, &value);
                if (h && remap[h] == -1) {
                    bender_v_push(ordered, fn->values[h - 1]);
                    remap[h] = ++next;
                }
                bender_v_push(ordered, value);
            } else {
                fn->values[next] = value;
            }
            next++;
            remap[i + 1] = next;
        }
    }
    if (ordered) {
        bender_v_free(fn->values);
        fn->values = ordered;
    }
    bender_v__cnt(fn->values) = next;
    for (int32_t i = 0; i < next; i++) {
        SsaValue *value = fn->values + i;
        if (ssa_has_operand_list(value)) {
            for (int32_t n = 0; n < value->operands.list.count; n++) {
                int32_t *arg = fn->operand_lists + value->operands.list.start + n;
                *arg = remap[*arg];
            }
        } else {
            value->operands.args[0] = remap[value->operands.args[0]];
            value->operands.args[1] = remap[value->operands.args[1]];
        }
    }
}
