/* Shared mutable bindings are live environment accesses. Their declaring
 * frame still refuses local SSA versioning; child graphs retain ordered,
 * boxed reads and writes independently of the owner's graph.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "compile_ssa_internal.h"
#include "vector.h"
#endif

BENDERC_PRIVATE void benderc_ssa_cell_load(BenderCompiler *c, BenderSlot src) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    int32_t pc = bender_v_count(c->buffer) - fn->bytecode_start;
    if (src.ssa_value <= 0 || src.ssa_value > bender_v_count(fn->values)) goto refused;
    SsaValue *row = fn->values + src.ssa_value - 1;
    if (row->op != SSA_CELL_LOAD || row->materialized || row->block != fn->current_block ||
            row->index != ((src.index << 8) | src.envindex) || row->pc > pc) goto refused;
    /* An ordinary call records its operands after argument evaluation and
     * pushes, just before fetching the callee. The LDU really reads the
     * cell here, even if an argument called a sibling that changed it.
     * Delay this row alone until the matching call. Leave arbitrary
     * deferred arguments on the conservative path below.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    const SsaValue *last = &bender_v_last(fn->values);
    if (last->op == SSA_CALL && last->block == row->block && last->pc == pc &&
            last->operands.list.count > 0 &&
            fn->operand_lists[last->operands.list.start] == src.ssa_value) {
        row->late_callee = 1;
        row->materialized = 1;
        row->pc = pc;
        fn->late_callees++;
        return;
    }
    /* A later operand may call back into the owner before the VM fetches
     * this argument. Only literal loads may intervene. Reject duplicate
     * reads via a returned slot, including a deferred assignment result. */
    for (int32_t i = row->pc; i < pc; i++) {
        switch (c->buffer[fn->bytecode_start + i] & 255) {
            case JOP_LOAD_INTEGER: case JOP_LOAD_CONSTANT: case JOP_LOAD_NIL:
            case JOP_LOAD_TRUE: case JOP_LOAD_FALSE: break;
            default: goto refused;
        }
    }
    row->materialized = 1;
    row->pc = pc;
    return;
refused:
    benderc_ssa_refuse(c, "deferred-mutable-operand");
}

BENDERC_PRIVATE int32_t benderc_ssa_cell_store(BenderFopts opts, BenderCellTarget target,
                                              const uint8_t *sym, BenderSlot dest, int32_t value, int32_t start) {
    BenderCompiler *c = opts.compiler;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return 0;
    int32_t end = bender_v_count(c->buffer);
    if (!value || target.owner < 0 || (uint32_t)dest.index > 255 || (uint32_t)dest.envindex > 255 ||
            end <= start || end <= fn->last_store_end || (c->buffer[end - 1] & 255) != JOP_SET_UPVALUE ||
            (c->buffer[end - 1] >> 16) != (uint32_t)((dest.index << 8) | dest.envindex)) {
        benderc_ssa_refuse(c, "cell-store");
        return 0;
    }
    int32_t handle = benderc_ssa_emit(c, (SsaValue){
        .op = SSA_CELL_STORE, .type = SSA_ANY, .operands.args = {value},
        .related_function = target.owner, .binding = target.binding, .name = sym,
        .index = (dest.index << 8) | dest.envindex
    });
    if (handle) {
        fn->values[handle - 1].pc = end - 1 - fn->bytecode_start;
        fn->mutable_events++;
        fn->cell_stores++;
        fn->last_store_end = end;
        /* Returning a hinted destination emits a fresh LDU, even when the
         * stored value was a constant. Preserve the second access. */
        if (opts.flags & BENDER_FOPTS_TAIL)
            return benderc_ssa_emit(c, (SsaValue){
                .op = SSA_CELL_LOAD, .type = SSA_ANY, .related_function = target.owner,
                .binding = target.binding, .name = sym, .index = (dest.index << 8) | dest.envindex
            });
    }
    return handle;
}
