/* AI-authored semantic SSA capture for the ordinary compiler's shadow mode. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <string.h>
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "compile_ssa_internal.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif

BENDERC_PRIVATE void benderc_ssa_init(BenderCompiler *c) {
    c->ssa_sink = NULL;
    c->ssa_functions = NULL;
    c->ssa_defs = NULL;
    c->ssa_next_binding = 0;
    c->ssa_value_count = 0;
    c->ssa_function_limit = 0;
    static const uint8_t option[] = "wpo-ssa";
    const BenderKV *sink = c->env ?
        bender_dict_find_keyword(c->env->data, c->env->capacity, option, sizeof(option) - 1) : NULL;
    if (sink && bender_checktype(sink->key, BENDER_KEYWORD) && bender_checktype(sink->value, BENDER_ARRAY)) {
        c->ssa_sink = bender_unwrap_array(sink->value);
        bender_gcroot(sink->value);
        if (c->source) bender_gcroot(bender_wrap_string(c->source));
    }
}

BENDERC_PRIVATE void benderc_ssa_deinit(BenderCompiler *c) {
    for (int32_t i = 0; i < bender_v_count(c->ssa_functions); i++) {
        bender_v_free(c->ssa_functions[i].values);
        bender_v_free(c->ssa_functions[i].blocks);
        bender_v_free(c->ssa_functions[i].locals);
        bender_v_free(c->ssa_functions[i].loops);
        bender_v_free(c->ssa_functions[i].operand_lists);
    }
    bender_v_free(c->ssa_functions);
    bender_v_free(c->ssa_defs);
    if (c->source) bender_gcunroot(bender_wrap_string(c->source));
    bender_gcunroot(bender_wrap_array(c->ssa_sink));
}

BENDERC_PRIVATE void benderc_ssa_enter(BenderCompiler *c) {
    BenderScope *scope = c->scope;
    if ((scope->flags & BENDER_SCOPE_UNUSED) ||
            (scope->parent && scope->parent->ssa_function < 0)) return;
    if (!(scope->flags & BENDER_SCOPE_FUNCTION)) {
        scope->ssa_function = scope->parent->ssa_function;
        scope->ssa_locals_start = bender_v_count(c->ssa_functions[scope->ssa_function].locals);
        return;
    }
    /* Functions created anywhere in an ordinary while are discarded with its
     * first bytecode lowering. Only the ordinary compiler's finalized IIFE
     * and children are eligible for publication. */
    for (BenderScope *parent = scope->parent; parent && !(parent->flags & BENDER_SCOPE_FUNCTION);
            parent = parent->parent) {
        if (parent->flags & BENDER_SCOPE_WHILE) {
            BenderSsaFunction *fn = c->ssa_functions + parent->ssa_function;
            if (!fn->refusal) fn->refusal = "loop";
            return;
        }
    }
    if (bender_v_count(c->ssa_functions) == SSA_MAX_FUNCTIONS) {
        c->ssa_function_limit = 1;
        return;
    }
    BenderSsaFunction fn = {0};
    SsaBlock entry = {0};
    fn.bytecode_start = scope->bytecode_start;
    fn.ignored_rest_arity = -1;
    bender_v_push(fn.blocks, entry);
    scope->ssa_function = bender_v_count(c->ssa_functions);
    bender_v_push(c->ssa_functions, fn);
    bender_v_push(c->ssa_defs, NULL);
}

BENDERC_PRIVATE void benderc_ssa_finish(BenderCompiler *c, BenderFuncDef *def) {
    int32_t index = c->scope->ssa_function;
    if (index < 0) return;
    c->ssa_defs[index] = def;
    BenderSsaFunction *fn = c->ssa_functions + index;
    if (fn->refusal) return;
    if (fn->cell_stores) {
        int32_t writes = 0;
        for (int32_t pc = 0; pc < def->bytecode_length; pc++)
            writes += (def->bytecode[pc] & 255) == JOP_SET_UPVALUE;
        if (writes != fn->cell_stores) {
            fn->refusal = "cell-store";
            return;
        }
    }
    if (fn->late_inputs || bender_v_count(fn->loops) || ssa_pending_self(fn))
        benderc_ssa_prune_values(fn);
}

BENDERC_PRIVATE BenderSsaFunction *benderc_ssa_current(BenderCompiler *c) {
    int32_t index = c->scope->ssa_function;
    return index < 0 ? NULL : c->ssa_functions + index;
}

BENDERC_PRIVATE void benderc_ssa_leave(BenderCompiler *c) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (fn && fn->locals) bender_v__cnt(fn->locals) = c->scope->ssa_locals_start;
}

BENDERC_PRIVATE void benderc_ssa_refuse(BenderCompiler *c, const char *reason) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (fn && !fn->refusal) fn->refusal = reason;
}

BENDERC_PRIVATE void benderc_ssa_ignored_rest(BenderCompiler *c, int32_t arity) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (fn) fn->ignored_rest_arity = arity;
}

BENDERC_PRIVATE void benderc_ssa_mutable_capture(BenderCompiler *c, int32_t owner) {
    if (owner < 0) return;
    BenderSsaFunction *fn = c->ssa_functions + owner;
    if (!fn->refusal) fn->refusal = "mutable-capture";
}

BENDERC_PRIVATE SsaType benderc_ssa_type(const BenderSsaFunction *fn, int32_t handle) {
    return handle > 0 ? fn->values[handle - 1].type : SSA_ANY;
}

static int ssa_check_value_budget(BenderCompiler *c, BenderSsaFunction *fn) {
    if (bender_v_count(fn->values) - ssa_pending_self(fn) < SSA_MAX_FUNCTION_VALUES &&
            c->ssa_value_count < SSA_MAX_COMPILE_VALUES) return 1;
    fn->refusal = "value-budget";
    return 0;
}

BENDERC_PRIVATE int32_t benderc_ssa_emit(BenderCompiler *c, SsaValue value) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return 0;
    /* The bytecode emitter can continue compiling after a break. No SSA
     * value may use that terminated path as its block.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    if (fn->current_block < 0) {
        fn->refusal = "special-form";
        return 0;
    }
    if (!ssa_check_value_budget(c, fn)) return 0;
    value.block = fn->current_block;
    value.source = c->current_mapping;
    value.pc = bender_v_count(c->buffer) - fn->bytecode_start;
    if (value.op == SSA_CONST && (value.type == SSA_STRING || value.type == SSA_KEYWORD ||
            value.type == SSA_FUNCTION || value.type == SSA_TUPLE || value.type == SSA_SYMBOL))
        benderc_pin(c, value.literal);
    if (value.name) benderc_pin(c, bender_wrap_symbol(value.name));
    bender_v_push(fn->values, value);
    c->ssa_value_count++;
    return bender_v_count(fn->values);
}

static SsaType ssa_literal_type(BenderType kind) {
    switch (kind) {
        case BENDER_NUMBER: return SSA_NUMBER;
        case BENDER_BOOLEAN: return SSA_BOOLEAN;
        case BENDER_NIL: return SSA_NIL;
        case BENDER_STRING: return SSA_STRING;
        case BENDER_KEYWORD: return SSA_KEYWORD;
        case BENDER_SYMBOL: return SSA_SYMBOL;
        case BENDER_FUNCTION: return SSA_FUNCTION;
        case BENDER_TUPLE: return SSA_TUPLE;
        /* C function pointers are immediate values. Keep the exact boxed
         * identity in the live graph, with no lexical target or signature.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        case BENDER_CFUNCTION: return SSA_ANY;
        default: return SSA_BOTTOM;
    }
}

/* Bytecode can fold [stdin 0] into a tuple constant. Check nested VM
 * tuples before publishing the literal, with bounded work and no callbacks.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static int ssa_literal_tree(Bender x, int *fuel, int depth) {
    if (depth == SSA_MAX_LITERAL_DEPTH || *fuel == 0) return 0;
    --*fuel;
    SsaType type = ssa_literal_type(bender_type(x));
    if (type != SSA_TUPLE) return type != SSA_BOTTOM;
    BenderTuple tuple = bender_unwrap_tuple(x);
    int32_t length = bender_tuple_length(tuple);
    for (int32_t i = 0; i < length; i++)
        if (!ssa_literal_tree(tuple[i], fuel, depth + 1)) return 0;
    return 1;
}

BENDERC_PRIVATE int32_t benderc_ssa_constant(BenderCompiler *c, Bender x, const uint8_t *name) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return 0;
    BenderType kind = bender_type(x);
    SsaType type = ssa_literal_type(kind);
    int fuel = SSA_MAX_LITERAL_NODES;
    /* Only bytecode loads the actual value. SSA records where it flows.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    if (kind == BENDER_ABSTRACT || (type == SSA_TUPLE && !ssa_literal_tree(x, &fuel, 0)))
        return benderc_ssa_emit(c, (SsaValue){.op = SSA_OPAQUE_CONST, .type = SSA_ANY, .name = name});
    if (type == SSA_BOTTOM) {
        benderc_ssa_refuse(c, "constant-kind");
        return 0;
    }
    return benderc_ssa_emit(c, (SsaValue){.op = SSA_CONST, .type = type, .literal = x, .name = name});
}

static int32_t ssa_new_binding(BenderCompiler *c, BenderSsaFunction *fn) {
    if (c->ssa_next_binding == INT32_MAX) {
        if (!fn->refusal) fn->refusal = "binding-budget";
        return 0;
    }
    /* Keep declaration identity even if only a child has a graph. */
    return ++c->ssa_next_binding;
}

BENDERC_PRIVATE int32_t benderc_ssa_name(BenderCompiler *c, const uint8_t *sym, int32_t param,
                                       int32_t initializer, int32_t *binding) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn) return 0;
    *binding = ssa_new_binding(c, fn);
    if (!*binding) return 0;
    if (param < 0 && initializer == 0) {
        benderc_ssa_refuse(c, "binding-initializer");
        return 0;
    }
    return benderc_ssa_emit(c, (SsaValue){
        .op = param >= 0 ? SSA_PARAM : SSA_BIND, .type = benderc_ssa_type(fn, initializer),
        .operands.args = {initializer}, .index = param, .binding = *binding, .name = sym
    });
}

BENDERC_PRIVATE int32_t benderc_ssa_self(BenderCompiler *c, const uint8_t *sym) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn) return 0;
    /* Reserve the dominating entry position even if a descendant is the
     * first to read self. Only a resolved read consumes a binding and
     * value budget; publication removes a placeholder that stayed unused.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    SsaValue value = {
        .op = SSA_SELF, .type = SSA_FUNCTION, .name = sym,
        .block = fn->current_block, .source = c->current_mapping,
        .pc = bender_v_count(c->buffer) - fn->bytecode_start
    };
    benderc_pin(c, bender_wrap_symbol(sym));
    bender_v_push(fn->values, value);
    fn->self_value = bender_v_count(fn->values);
    return fn->self_value;
}

static SsaLocal *ssa_local(BenderSsaFunction *fn, int32_t binding) {
    int32_t low = 0, high = bender_v_count(fn->locals);
    while (low < high) {
        int32_t mid = low + (high - low) / 2;
        SsaLocal *local = fn->locals + mid;
        if (local->binding == binding) return local;
        if (local->binding < binding) low = mid + 1;
        else high = mid;
    }
    return NULL;
}

BENDERC_PRIVATE void benderc_ssa_local(BenderCompiler *c, int32_t declaration) {
    if (!declaration) return;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    SsaLocal local = {fn->values[declaration - 1].binding, declaration};
    bender_v_push(fn->locals, local);
    fn->mutable_events++;
}

BENDERC_PRIVATE int32_t benderc_ssa_write_target(BenderCompiler *c, const SymPair *pair, int32_t owner) {
    if (owner != c->scope->ssa_function ||
            (pair->slot.flags & (BENDER_SLOT_MUTABLE | BENDER_SLOT_REF)) != BENDER_SLOT_MUTABLE)
        return 0;
    return pair->slot.ssa_value;
}

BENDERC_PRIVATE int32_t benderc_ssa_write(BenderCompiler *c, int32_t declaration, int32_t value) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return 0;
    const SsaValue *decl = declaration ? fn->values + declaration - 1 : NULL;
    SsaLocal *local = decl ? ssa_local(fn, decl->binding) : NULL;
    if (!local || !value) {
        benderc_ssa_refuse(c, "lexical-binding");
        return 0;
    }
    int32_t version = benderc_ssa_emit(c, (SsaValue){
        .op = SSA_MOVE, .type = benderc_ssa_type(fn, value), .operands.args = {value},
        .binding = decl->binding, .name = decl->name
    });
    if (version) {
        local->version = version;
        fn->mutable_events++;
    }
    return version;
}

static int32_t ssa_read_binding(BenderCompiler *c, const SymPair *pair, BenderSsaFunction *owner) {
    if (pair->ssa_binding || !owner->self_value || owner->self_value != pair->slot.ssa_value)
        return pair->ssa_binding;
    if (ssa_pending_self(owner)) {
        /* A refused owner can still supply a lexical ID to its descendants.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        int32_t binding = ssa_new_binding(c, owner);
        if (!binding) return 0;
        if (!owner->refusal && ssa_check_value_budget(c, owner)) c->ssa_value_count++;
        owner->self_binding = binding;
        owner->values[owner->self_value - 1].binding = binding;
    }
    return owner->self_binding;
}

BENDERC_PRIVATE int32_t benderc_ssa_read(BenderCompiler *c, const SymPair *pair, int32_t owner, int mutable) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn) return 0;
    /* A child can still retain self when its own body cannot be captured.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    int32_t binding = owner >= 0 ? ssa_read_binding(c, pair, c->ssa_functions + owner) : 0;
    if (fn->refusal) return 0;
    int capture = owner != c->scope->ssa_function;
    if (!binding || (mutable && capture && (pair->slot.flags & BENDER_SLOT_REF))) {
        benderc_ssa_refuse(c, "lexical-binding");
        return 0;
    }
    int32_t declaration = capture ? 0 : pair->slot.ssa_value;
    if (mutable && !capture) {
        SsaLocal *local = ssa_local(fn, binding);
        declaration = local ? local->version : 0;
    }
    if (!capture && !declaration) {
        benderc_ssa_refuse(c, "lexical-binding");
        return 0;
    }
    return benderc_ssa_emit(c, (SsaValue){
        .op = capture ? (mutable ? SSA_CELL_LOAD : SSA_CAPTURE) : SSA_READ,
        .type = benderc_ssa_type(fn, declaration),
        .operands.args = {declaration}, .related_function = owner,
        .binding = binding, .name = pair->sym, .index = -1
    });
}

/* Once lexical propagation has chosen the environment, record the high
 * half of its LDU word. Folded or unused reads have no slot. A debug
 * symbol map can omit bindings from other scopes in the same frame.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDERC_PRIVATE void benderc_ssa_capture_cell(BenderCompiler *c, BenderSlot slot) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal || slot.ssa_value <= 0 || slot.ssa_value > bender_v_count(fn->values) ||
            (uint32_t)slot.index > 255 || (uint32_t)slot.envindex > 255) return;
    SsaValue *v = fn->values + slot.ssa_value - 1;
    if (v->op == SSA_CAPTURE || v->op == SSA_CELL_LOAD) v->index = (slot.index << 8) | slot.envindex;
}

BENDERC_PRIVATE void benderc_ssa_check_slot(BenderCompiler *c, BenderSlot slot) {
    if (!(slot.flags & BENDER_SLOT_MUTABLE) || !slot.ssa_value) return;
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    const SsaValue *value = fn->values + slot.ssa_value - 1;
    if (value->op == SSA_CELL_LOAD && slot.envindex >= 0) return; /* Checked at actual LDU. */
    /* Call and constructor operands retain raw registers until every operand has
     * compiled. A later operand can change a mutable register, unlike an
     * eager SSA read. Refuse ambiguous cases instead of changing evaluation. */
    if (value->op != SSA_READ && value->op != SSA_MOVE) {
        benderc_ssa_refuse(c, "deferred-mutable-operand");
        return;
    }
    SsaLocal *local = ssa_local(fn, value->binding);
    int32_t version = value->op == SSA_READ ? value->operands.args[0] : slot.ssa_value;
    if (local && local->version != version) benderc_ssa_refuse(c, "deferred-mutable-operand");
}

BENDERC_PRIVATE int32_t benderc_ssa_pair(BenderCompiler *c, const BenderSlot *args) {
    benderc_ssa_check_slot(c, args[0]);
    benderc_ssa_check_slot(c, args[1]);
    if (!args[0].ssa_value || !args[1].ssa_value ||
            ((args[0].flags | args[1].flags) & BENDER_SLOT_SPLICED)) {
        benderc_ssa_refuse(c, "constructor");
        return 0;
    }
    return benderc_ssa_emit(c, (SsaValue){
        .op = SSA_PAIR, .type = SSA_TUPLE, .operands.args = {args[0].ssa_value, args[1].ssa_value}
    });
}

/* Constructors consume the final pushed values. Keep their exact order and identity
 * only when each deferred read still names the version the VM will push.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static int32_t ssa_constructor(BenderCompiler *c, const BenderSlot *args, SsaOp op,
                               SsaType type, const char *budget_reason) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return 0;
    int32_t count = bender_v_count(args);
    if (count > SSA_MAX_CONSTRUCTOR_ELEMENTS) {
        benderc_ssa_refuse(c, budget_reason);
        return 0;
    }
    if (op == SSA_MAKE_TABLE && (count & 1)) {
        benderc_ssa_refuse(c, "constructor");
        return 0;
    }
    for (int32_t i = 0; i < count; i++) {
        if (!args[i].ssa_value || (args[i].flags & BENDER_SLOT_SPLICED)) {
            benderc_ssa_refuse(c, "constructor");
            return 0;
        }
        benderc_ssa_check_slot(c, args[i]);
    }
    int32_t handle = benderc_ssa_emit(c, (SsaValue){
        .op = op, .type = type,
        .operands.list = {bender_v_count(fn->operand_lists), count}
    });
    if (handle) {
        for (int32_t i = 0; i < count; i++) bender_v_push(fn->operand_lists, args[i].ssa_value);
    }
    return handle;
}

BENDERC_PRIVATE int32_t benderc_ssa_array(BenderCompiler *c, const BenderSlot *args) {
    return ssa_constructor(c, args, SSA_MAKE_ARRAY, SSA_ARRAY, "array-operand-budget");
}

BENDERC_PRIVATE int32_t benderc_ssa_table(BenderCompiler *c, const BenderSlot *args) {
    return ssa_constructor(c, args, SSA_MAKE_TABLE, SSA_TABLE, "table-operand-budget");
}

BENDERC_PRIVATE int32_t benderc_ssa_tuple_build(BenderCompiler *c, const BenderSlot *args, int bracket) {
    return ssa_constructor(c, args, bracket ? SSA_BRACKET_BUILD : SSA_TUPLE_BUILD,
                           SSA_TUPLE, "tuple-operand-budget");
}

/* Bound the pattern precheck independently of the later bytecode walk.
 * Only fixed indexed patterns with ordinary symbol leaves are modeled.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
static int ssa_binding_pattern(Bender pattern, int depth, int *fuel) {
    if (depth <= 0 || *fuel == 0) return 0;
    --*fuel;
    if (bender_checktype(pattern, BENDER_SYMBOL)) return !bender_symeq(pattern, "&");
    const Bender *items = NULL;
    int32_t count = 0;
    if (!bender_indexed_view(pattern, &items, &count)) return 0;
    for (int32_t i = 0; i < count; i++)
        if (!ssa_binding_pattern(items[i], depth - 1, fuel)) return 0;
    return 1;
}

BENDERC_PRIVATE void benderc_ssa_check_binding_pattern(BenderCompiler *c, Bender pattern) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal || bender_checktype(pattern, BENDER_SYMBOL)) return;
    int fuel = SSA_MAX_FUNCTION_VALUES;
    if (!ssa_binding_pattern(pattern, c->recursion_guard, &fuel))
        benderc_ssa_refuse(c, "destructuring");
}

BENDERC_PRIVATE int32_t benderc_ssa_destructure_index(BenderCompiler *c, BenderSlot receiver,
                                                    int32_t index, int32_t pc) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal || !receiver.ssa_value) return 0;
    benderc_ssa_check_slot(c, receiver);
    /* This is the binding opcode itself: GET_INDEX below 256, strict IN
     * above it. Neither is a call through an ambient get/in binding.
     * AI-authored by OpenAI GPT-6.2 Sol Fast. */
    int32_t handle = benderc_ssa_emit(c, (SsaValue){
        .op = SSA_DESTRUCTURE_INDEX, .type = SSA_ANY,
        .operands.args = {receiver.ssa_value}, .index = index
    });
    if (handle) fn->values[handle - 1].pc = pc - fn->bytecode_start;
    return handle;
}

static int ssa_prove_pair_origins(const BenderSsaFunction *fn, int32_t root) {
    /* Edges decrease in ID, so one backward scan visits shared origins
     * once. Keep the work set small on recursive compiler stacks. */
    uint8_t needed[(SSA_MAX_FUNCTION_HANDLES + 7) / 8] = {0};
    needed[(root - 1) / 8] = (uint8_t)(1u << ((root - 1) % 8));
    for (int32_t handle = root; handle > 0; --handle) {
        if (!(needed[(handle - 1) / 8] & (1u << ((handle - 1) % 8)))) continue;
        const SsaValue *value = fn->values + handle - 1;
        int operands;
        switch (value->op) {
            case SSA_PAIR: continue;
            case SSA_BIND: case SSA_READ: case SSA_MOVE:
                operands = 1;
                break;
            case SSA_PHI:
                /* Branch joins are emitted after both predecessor blocks.
                 * A loop header is reserved before its latch exists. */
                if (value->exit_phi ||
                        value->preds[0] < 0 || value->preds[0] >= value->block ||
                        value->preds[1] < 0 || value->preds[1] >= value->block ||
                        value->preds[0] == value->preds[1]) return 0;
                operands = 2;
                break;
            default: return 0;
        }
        for (int i = 0; i < operands; i++) {
            int32_t input = value->operands.args[i];
            if (input <= 0 || input >= handle) return 0;
            needed[(input - 1) / 8] |= (uint8_t)(1u << ((input - 1) % 8));
        }
    }
    return 1;
}

static int32_t ssa_pair_get(BenderCompiler *c, const BenderSsaFunction *fn, const BenderSlot *args) {
    if (!args[1].ssa_value || !(args[1].flags & BENDER_SLOT_CONSTANT) ||
            !bender_checktype(args[1].constant, BENDER_NUMBER)) return 0;
    double index = bender_unwrap_number(args[1].constant);
    if (index != 0 && index != 1) return 0;
    /* Keep the single-origin fast path for direct pairs and lexical reads.
     * The call compiler has checked deferred mutable slots. */
    int32_t handle = args[0].ssa_value;
    if (handle <= 0 || handle > bender_v_count(fn->values)) return 0;
    for (;;) {
        const SsaValue *value = fn->values + handle - 1;
        if (value->op == SSA_PAIR) break;
        if (value->op == SSA_PHI || value->op == SSA_MOVE) {
            if (!ssa_prove_pair_origins(fn, handle)) return 0;
            break;
        }
        if (value->op != SSA_BIND && value->op != SSA_READ) return 0;
        int32_t input = value->operands.args[0];
        if (input <= 0 || input >= handle) return 0;
        handle = input;
    }
    /* Built-in get and in agree for these two fields of a proven pair. */
    return benderc_ssa_emit(c, (SsaValue){
        .op = SSA_PAIR_GET, .type = SSA_ANY, .operands.args = {args[0].ssa_value},
        .index = (int32_t)index
    });
}

BENDERC_PRIVATE int32_t benderc_ssa_binary(BenderCompiler *c, uint32_t tag, const BenderSlot *args) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return 0;
    int32_t count = bender_v_count(args);
    if (count != 1 && count != 2) return 0;
    int32_t lhs = args[0].ssa_value;
    if (!lhs) return 0;
    int32_t rhs;
    int unary_minus = count == 1 && tag == BENDER_FUN_SUBTRACT;
    if (count == 1) {
        /* Match opreduce's operand order, including method dispatch. Unary
         * minus emits x * -1: rewriting it as 0 - x loses the sign of +0.
         * AI-authored by OpenAI GPT-6.3 Astra. */
        if (unary_minus) {
            tag = BENDER_FUN_MULTIPLY;
            rhs = benderc_ssa_constant(c, bender_wrap_integer(-1), NULL);
        } else if (tag == BENDER_FUN_ADD || tag == BENDER_FUN_MULTIPLY || tag == BENDER_FUN_DIVIDE) {
            rhs = lhs;
            lhs = benderc_ssa_constant(c, bender_wrap_integer(tag == BENDER_FUN_ADD ? 0 : 1), NULL);
        } else {
            return 0;
        }
    } else {
        rhs = args[1].ssa_value;
    }
    if (!lhs || !rhs) return 0;
    SsaOp op;
    switch (tag) {
        case BENDER_FUN_ADD: op = SSA_ADD; break;
        case BENDER_FUN_SUBTRACT: op = SSA_SUB; break;
        case BENDER_FUN_MULTIPLY: op = SSA_MUL; break;
        case BENDER_FUN_DIVIDE: op = SSA_DIV; break;
        case BENDER_FUN_BAND: op = SSA_BAND; break;
        case BENDER_FUN_BOR: op = SSA_BOR; break;
        case BENDER_FUN_BXOR: op = SSA_BXOR; break;
        case BENDER_FUN_LT: op = SSA_LT; break;
        case BENDER_FUN_EQ: op = SSA_EQ; break;
        case BENDER_FUN_GT: op = SSA_GT; break;
        case BENDER_FUN_LTE: op = SSA_LTE; break;
        case BENDER_FUN_GTE: op = SSA_GTE; break;
        case BENDER_FUN_NEQ: op = SSA_NEQ; break;
        case BENDER_FUN_GET: case BENDER_FUN_IN: return ssa_pair_get(c, fn, args);
        default: return 0;
    }
    SsaType type = SSA_ANY;
    if (op >= SSA_LT && op <= SSA_NEQ) type = SSA_BOOLEAN;
    else if (benderc_ssa_type(fn, lhs) == SSA_NUMBER && benderc_ssa_type(fn, rhs) == SSA_NUMBER) type = SSA_NUMBER;
    return benderc_ssa_emit(c, (SsaValue){
        .op = op, .type = type, .operands.args = {lhs, rhs}, .unary_minus = unary_minus
    });
}

/* Follow the emitter's ordered fold after argument evaluation. Each
 * operation has a separate cursor and may dispatch or throw. The cursor
 * is not a recovery PC. AI-authored by OpenAI GPT-6.3 Astra. */
BENDERC_PRIVATE int32_t benderc_ssa_reduce_step(BenderCompiler *c, int opcode, int32_t lhs, int32_t rhs) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal || !lhs || !rhs) return 0;
    SsaOp op;
    switch (opcode) {
        case JOP_ADD: op = SSA_ADD; break;
        case JOP_SUBTRACT: op = SSA_SUB; break;
        case JOP_MULTIPLY: op = SSA_MUL; break;
        case JOP_DIVIDE: op = SSA_DIV; break;
        case JOP_BAND: op = SSA_BAND; break;
        case JOP_BOR: op = SSA_BOR; break;
        case JOP_BXOR: op = SSA_BXOR; break;
        default: return 0;
    }
    SsaType type = benderc_ssa_type(fn, lhs) == SSA_NUMBER && benderc_ssa_type(fn, rhs) == SSA_NUMBER
                   ? SSA_NUMBER : SSA_ANY;
    return benderc_ssa_emit(c, (SsaValue){.op = op, .type = type, .operands.args = {lhs, rhs}});
}

static int32_t ssa_record_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal || !callee.ssa_value) return 0;
    int32_t count = bender_v_count(args);
    if (count > SSA_MAX_CALL_ARGUMENTS) {
        benderc_ssa_refuse(c, "call-operand-budget");
        return 0;
    }
    for (int32_t i = 0; i < count; i++) {
        if (!args[i].ssa_value) return 0;
    }
    int32_t handle = benderc_ssa_emit(c, (SsaValue){
        .op = SSA_CALL, .type = SSA_ANY,
        .operands.list = {bender_v_count(fn->operand_lists), count + 1}
    });
    if (handle) {
        bender_v_push(fn->operand_lists, callee.ssa_value);
        for (int32_t i = 0; i < count; i++) bender_v_push(fn->operand_lists, args[i].ssa_value);
    }
    return handle;
}

BENDERC_PRIVATE int32_t benderc_ssa_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args) {
    if (callee.flags & BENDER_SLOT_CONSTANT) {
        /* Ordinary C calls pass these positional operands directly to the
         * callee. Arity checks and effects belong to that opaque call.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        if (bender_checktype(callee.constant, BENDER_CFUNCTION))
            return ssa_record_call(c, callee, args);
        if (!bender_checktype(callee.constant, BENDER_FUNCTION)) return 0;
        BenderFuncDef *def = bender_unwrap_function(callee.constant)->def;
        if (def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_STRUCTARG |
                          BENDER_FUNCDEF_FLAG_NAMEDARGS)) return 0;
        /* A fully supplied optional signature (e.g. sort with a comparator)
         * has no VM-supplied operands. Keep the exact function and arguments
         * opaque, including any defaults evaluated inside the callee.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        if (def->min_arity != def->max_arity &&
                (def->arity != def->max_arity || bender_v_count(args) != def->arity)) return 0;
    }
    return ssa_record_call(c, callee, args);
}

/* Keep boot operations as opaque calls even when a store's result
 * is discarded. The optimizer tag alone cannot prove
 * that the resolved function agrees with the emitted opcode.
 * AI-authored by OpenAI GPT-6.3 Astra. */
BENDERC_PRIVATE int32_t benderc_ssa_boot_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args) {
    if (!(callee.flags & BENDER_SLOT_CONSTANT) || !bender_checktype(callee.constant, BENDER_FUNCTION)) return 0;
    const BenderFuncDef *def = bender_unwrap_function(callee.constant)->def;
    uint32_t tag = def->flags & BENDER_FUNCDEF_FLAG_TAG;
    int32_t count = bender_v_count(args);
    if ((uint32_t)def->flags != (tag | BENDER_FUNCDEF_FLAG_HASNAME) || def->arity != def->max_arity ||
            def->constants_length || def->environments_length ||
            def->defs_length || def->named_args_count || def->native_code || !def->bytecode) return 0;
    const uint32_t *code = def->bytecode;
    /* A suspended call keeps its supplied operands. The VM supplies nil
     * for an omitted value and owns the continuation and all live roots.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    if (tag == BENDER_FUN_YIELD || tag == BENDER_FUN_RESUME || tag == BENDER_FUN_CANCEL) {
        int32_t arity = tag == BENDER_FUN_YIELD ? 1 : 2;
        int32_t minimum = tag == BENDER_FUN_CANCEL ? 2 : arity - 1;
        uint32_t instruction = tag == BENDER_FUN_YIELD ? (JOP_SIGNAL | (3u << 24)) :
                               (tag == BENDER_FUN_RESUME ? JOP_RESUME : JOP_CANCEL) | (1u << 24);
        if (count < minimum || count > arity || def->arity != arity || def->min_arity != minimum ||
                def->slotcount != 2 || def->bytecode_length != 2 ||
                code[0] != instruction || code[1] != JOP_RETURN) return 0;
        return ssa_record_call(c, callee, args);
    }
    if (tag == BENDER_FUN_NEXT) {
        /* The boot body and do_next both use nil for an omitted key. Record
         * the original positional operands; nil is only a VM default here.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        if ((count != 1 && count != 2) || def->arity != 2 || def->min_arity != 1 ||
                def->slotcount != 2 || def->bytecode_length != 2 ||
                code[0] != (JOP_NEXT | (1u << 24)) || code[1] != JOP_RETURN) return 0;
        return ssa_record_call(c, callee, args);
    }
    if (def->arity != 3) return 0;
    if (tag == BENDER_FUN_PUT) {
        if (count != 3 || def->min_arity != 3 || def->slotcount != 3 ||
                def->bytecode_length != 2 || code[0] != (JOP_PUT | (1u << 16) | (2u << 24)) ||
                code[1] != JOP_RETURN) return 0;
    } else {
        if (tag != BENDER_FUN_GET && tag != BENDER_FUN_IN) return 0;
        /* do_get emits a lookup followed by a nil-only default selection.
         * The boot body makes the same selection. Keep the already evaluated
         * third operand on the opaque call to the exact resolved value.
         * AI-authored by OpenAI GPT-6.2 Sol Fast. */
        if (count != 2 && !(tag == BENDER_FUN_GET && count == 3)) return 0;
        uint32_t op = tag == BENDER_FUN_GET ? JOP_GET : JOP_IN;
        if (def->min_arity != 2 || def->slotcount != 4 ||
                def->bytecode_length != 6 || code[0] != (op | (1u << 24)) ||
                code[1] != (JOP_LOAD_NIL | (3u << 8)) ||
                code[2] != (JOP_EQUALS | (3u << 8) | (3u << 24)) ||
                code[3] != (JOP_JUMP_IF | (3u << 8) | (2u << 16)) ||
                code[4] != JOP_RETURN || code[5] != (JOP_RETURN | (2u << 8))) return 0;
    }
    return ssa_record_call(c, callee, args);
}

/* At binary arity, the boot reduction and the specialized emitter can agree
 * on a single operation after argument evaluation. Keep its result and
 * effects opaque, including shift range errors and reverse dispatch.
 * A tag alone is not proof: check the boot template from corelib.c in full.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
BENDERC_PRIVATE int32_t benderc_ssa_register_varop_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args) {
    if (bender_v_count(args) != 2 || !(callee.flags & BENDER_SLOT_CONSTANT) ||
            !bender_checktype(callee.constant, BENDER_FUNCTION)) return 0;
    const BenderFuncDef *def = bender_unwrap_function(callee.constant)->def;
    uint32_t tag = def->flags & BENDER_FUNCDEF_FLAG_TAG;
    uint32_t op, nullary = 1;
    switch (tag) {
        case BENDER_FUN_REMAINDER: op = JOP_REMAINDER; nullary = 0; break;
        case BENDER_FUN_MODULO: op = JOP_MODULO; nullary = 0; break;
        case BENDER_FUN_DIVIDE_FLOOR: op = JOP_DIVIDE_FLOOR; break;
        case BENDER_FUN_LSHIFT: op = JOP_SHIFT_LEFT; break;
        case BENDER_FUN_RSHIFT: op = JOP_SHIFT_RIGHT; break;
        case BENDER_FUN_RSHIFTU: op = JOP_SHIFT_RIGHT_UNSIGNED; break;
        default: return 0;
    }
    /* Immediate shifts agree with the boot register op for a numeric left
     * operand: the signed byte count passes the register RHS range check.
     * Otherwise they use one-sided lookup and a different missing-method
     * error. Share the emitter's immediate gate, including its exclusion of
     * -0.0. AI-authored by OpenAI GPT-6.2 Sol Fast. */
    int8_t imm;
    int one_sided = 0;
    if ((tag == BENDER_FUN_LSHIFT || tag == BENDER_FUN_RSHIFT || tag == BENDER_FUN_RSHIFTU) &&
            benderc_slot_can_be_imm(args[1], &imm)) {
        const BenderSsaFunction *fn = benderc_ssa_current(c);
        if (!fn || fn->refusal || !args[0].ssa_value || !args[1].ssa_value) return 0;
        one_sided = benderc_ssa_type(fn, args[0].ssa_value) != SSA_NUMBER;
        if (one_sided && fn->values[args[1].ssa_value - 1].op != SSA_CONST) return 0;
    }
    const uint32_t expected[] = {
        JOP_LENGTH | (1u << 8),
        JOP_EQUALS_IMMEDIATE | (2u << 8) | (1u << 16),
        JOP_JUMP_IF_NOT | (2u << 8) | (3u << 16),
        JOP_LOAD_INTEGER | (3u << 8) | (nullary << 16),
        JOP_RETURN | (3u << 8),
        JOP_EQUALS_IMMEDIATE | (2u << 8) | (1u << 16) | (1u << 24),
        JOP_JUMP_IF_NOT | (2u << 8) | (5u << 16),
        JOP_LOAD_INTEGER | (3u << 8) | (1u << 16),
        JOP_GET_INDEX | (4u << 8),
        op | (3u << 8) | (3u << 16) | (4u << 24),
        JOP_RETURN | (3u << 8),
        JOP_GET_INDEX | (3u << 8),
        JOP_LOAD_INTEGER | (5u << 8) | (1u << 16),
        JOP_IN | (4u << 8) | (5u << 24),
        op | (3u << 8) | (3u << 16) | (4u << 24),
        JOP_ADD_IMMEDIATE | (5u << 8) | (5u << 16) | (1u << 24),
        JOP_EQUALS | (2u << 8) | (5u << 16) | (1u << 24),
        JOP_JUMP_IF_NOT | (2u << 8) | ((uint32_t)(uint16_t)-4 << 16),
        JOP_RETURN | (3u << 8)
    };
    if ((uint32_t)def->flags != (tag | BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_HASNAME) ||
            def->arity != 0 || def->min_arity != 0 || def->max_arity != INT32_MAX ||
            def->slotcount != 6 || def->constants_length || def->environments_length ||
            def->defs_length || def->named_args_count || def->native_code || !def->bytecode ||
            def->bytecode_length != (int32_t)(sizeof(expected) / sizeof(*expected)) ||
            memcmp(def->bytecode, expected, sizeof(expected))) return 0;
    /* Unknown receivers use the immediate opcode's one-sided dispatch.
     * Keep the signed literal operand but never substitute the two-sided
     * boot call. AI-authored by OpenAI GPT-6.3 Astra. */
    if (one_sided) {
        return benderc_ssa_emit(c, (SsaValue){
            .op = tag == BENDER_FUN_LSHIFT ? SSA_SLIM : tag == BENDER_FUN_RSHIFT ? SSA_SRIM : SSA_SRUIM,
            .type = SSA_ANY, .operands.args = {args[0].ssa_value, args[1].ssa_value}
        });
    }
    return ssa_record_call(c, callee, args);
}

BENDERC_PRIVATE int32_t benderc_ssa_closure(BenderCompiler *c, int32_t child) {
    if (child < 0) {
        benderc_ssa_refuse(c, "closure-identity");
        return 0;
    }
    return benderc_ssa_emit(c, (SsaValue){.op = SSA_CLOSURE, .type = SSA_FUNCTION, .related_function = child});
}

BENDERC_PRIVATE void benderc_ssa_return(BenderCompiler *c, int32_t value) {
    BenderSsaFunction *fn = benderc_ssa_current(c);
    if (!fn || fn->refusal) return;
    /* A closed tail loop cannot reach the syntactic nil return.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    if (fn->current_block == SSA_NO_NORMAL_EXIT && !value) return;
    if (!value) {
        benderc_ssa_refuse(c, "return-value");
        return;
    }
    BenderSourceMapping previous = c->current_mapping;
    c->current_mapping = fn->values[value - 1].source;
    benderc_ssa_emit(c, (SsaValue){.op = SSA_RETURN, .type = SSA_BOTTOM, .operands.args = {value}});
    c->current_mapping = previous;
}

/* Publication only: match recorded identities against optimized children.
 * Even an optimizer that removes and renumbers children cannot mislabel a
 * graph. Never inspect bytecode or attach a final PC here. */
static void ssa_paths(BenderCompiler *c, int32_t i, BenderTuple path) {
    BenderFuncDef *def = c->ssa_defs[i];
    c->ssa_functions[i].path = path;
    int32_t depth = bender_tuple_length(path);
    for (int32_t child = 0; child < def->defs_length; child++) {
        for (int32_t j = i + 1; j < bender_v_count(c->ssa_defs); j++) {
            if (c->ssa_defs[j] != def->defs[child]) continue;
            Bender *child_path = bender_tuple_begin(depth + 1);
            for (int32_t n = 0; n < depth; n++) child_path[n] = path[n];
            child_path[depth] = bender_wrap_integer(child);
            ssa_paths(c, j, bender_tuple_end(child_path));
            break;
        }
    }
}

static void ssa_put(BenderKV *record, const char *key, Bender value) {
    bender_struct_put(record, bender_ckeywordv(key), value);
}

static void ssa_put_integer(BenderKV *record, const char *key, int32_t value) {
    ssa_put(record, key, bender_wrap_integer(value));
}

static Bender ssa_indices(const int32_t *xs, int32_t n, int32_t offset) {
    Bender *items = bender_tuple_begin(n);
    for (int32_t i = 0; i < n; i++) items[i] = bender_wrap_integer(xs[i] + offset);
    return bender_wrap_tuple(bender_tuple_end(items));
}

static Bender ssa_block_record(const SsaBlock *block, int32_t id) {
    BenderKV *record = bender_struct_begin(2);
    ssa_put_integer(record, "id", id);
    ssa_put(record, "succ", ssa_indices(block->succ, block->count, 0));
    return bender_wrap_struct(bender_struct_end(record));
}

static Bender ssa_value_record(BenderCompiler *c, const BenderSsaFunction *fn, int32_t id) {
    const SsaValue *value = fn->values + id;
    static const char *const types[] = {
        "any", "bottom", "number", "boolean", "nil", "string", "keyword", "function", "tuple", "symbol", "array", "table"
    };
    static const char *const ops[] = {
        "param", "const", "capture", "add", "sub", "mul", "div", "band", "bor", "bxor",
        "lt", "eq", "gt", "lte", "gte", "neq",
        "phi", "branch", "jump", "return", "bind", "read", "closure", "call", "pair", "pair-get", "move", "array",
        "opaque-const", "tuple-build", "bracket-build", "destructure-index", "self", "cell-load", "cell-store",
        "slim", "srim", "sruim", "table"
    };
    int has_index = value->op == SSA_PARAM || value->op == SSA_PAIR_GET || value->op == SSA_DESTRUCTURE_INDEX ||
                    (ssa_has_owner(value->op) && value->index >= 0);
    int fields = 8 + (value->op == SSA_PHI) + has_index + (value->op == SSA_CLOSURE) +
                 ssa_has_owner(value->op) + !!value->name + !!value->binding +
                 (value->op == SSA_CONST && value->type != SSA_NIL) + value->unary_minus;
    BenderKV *record = bender_struct_begin(fields);
    ssa_put_integer(record, "id", id);
    ssa_put_integer(record, "block", value->block);
    ssa_put(record, "op", bender_ckeywordv(ops[value->op]));
    ssa_put(record, "type", bender_ckeywordv(types[value->type]));
    if (ssa_has_operand_list(value)) {
        int32_t count = value->operands.list.count;
        const int32_t *args = count ? fn->operand_lists + value->operands.list.start : NULL;
        ssa_put(record, "args", ssa_indices(args, count, -1));
    } else {
        const int32_t *args = value->operands.args;
        ssa_put(record, "args", ssa_indices(args, !!args[0] + !!args[1], -1));
    }
    ssa_put_integer(record, "pc", value->pc);
    ssa_put_integer(record, "line", value->source.line);
    ssa_put_integer(record, "column", value->source.column);
    if (value->unary_minus) ssa_put(record, "unary-minus", bender_wrap_boolean(1));
    if (value->op == SSA_PHI) {
        int32_t count = value->exit_phi ? value->operands.list.count : 2;
        const int32_t *preds = value->exit_phi
                              ? fn->operand_lists + value->operands.list.start + count : value->preds;
        ssa_put(record, "preds", ssa_indices(preds, count, 0));
    }
    if (has_index) ssa_put_integer(record, "index", value->index);
    if (value->name) ssa_put(record, "name", bender_wrap_symbol(value->name));
    if (value->binding) ssa_put_integer(record, "binding", value->binding - 1);
    if (value->op == SSA_CONST && value->type != SSA_NIL) ssa_put(record, "literal", value->literal);
    if (ssa_has_owner(value->op) || value->op == SSA_CLOSURE)
        ssa_put(record, ssa_has_owner(value->op) ? "owner-path" : "child-path",
                bender_wrap_tuple(c->ssa_functions[value->related_function].path));
    return bender_wrap_struct(bender_struct_end(record));
}

static Bender ssa_loop_records(const BenderSsaFunction *fn, int32_t count) {
    Bender *items = bender_tuple_begin(count);
    for (int32_t i = 0; i < count; i++) {
        const SsaLoop *loop = fn->loops + i;
        BenderKV *record = bender_struct_begin(loop->exit < 0 ? 4 : 5);
        ssa_put_integer(record, "preheader", loop->preheader);
        ssa_put_integer(record, "header", loop->header);
        ssa_put_integer(record, "body", loop->body);
        ssa_put_integer(record, "latch", loop->latch);
        if (loop->exit >= 0) ssa_put_integer(record, "exit", loop->exit);
        items[i] = bender_wrap_struct(bender_struct_end(record));
    }
    return bender_wrap_tuple(bender_tuple_end(items));
}

static Bender ssa_graph(BenderCompiler *c, const BenderSsaFunction *fn) {
    const char *refusal = fn->refusal;
    if (!refusal) {
        for (int32_t i = 0; i < bender_v_count(fn->values); i++) {
            const SsaValue *value = fn->values + i;
            if (value->op == SSA_CELL_LOAD && !value->materialized) {
                refusal = "deferred-mutable-operand";
                break;
            }
            if ((ssa_has_owner(value->op) || value->op == SSA_CLOSURE) &&
                    !c->ssa_functions[value->related_function].path) {
                refusal = "pruned-function";
                break;
            }
        }
    }
    int32_t loops = bender_v_count(fn->loops);
    int ignored_rest = fn->ignored_rest_arity >= 0;
    /* Distinguish loop captures from the acyclic schema consumers qualify.
     * The graph verifier may still inspect their ordinary SSA edges and uses. */
    BenderKV *record = bender_struct_begin((refusal ? 2 : 3 + !!loops + ignored_rest) + !!c->source);
    ssa_put(record, "path", bender_wrap_tuple(fn->path));
    if (c->source) ssa_put(record, "source", bender_wrap_string(c->source));
    if (refusal) {
        ssa_put(record, "refusal", bender_ckeywordv(refusal));
    } else {
        int32_t blocks = bender_v_count(fn->blocks);
        int32_t values = bender_v_count(fn->values);
        Bender *block_items = bender_tuple_begin(blocks);
        for (int32_t i = 0; i < blocks; i++) block_items[i] = ssa_block_record(fn->blocks + i, i);
        ssa_put(record, "blocks", bender_wrap_tuple(bender_tuple_end(block_items)));
        Bender *value_items = bender_tuple_begin(values);
        for (int32_t i = 0; i < values; i++) value_items[i] = ssa_value_record(c, fn, i);
        ssa_put(record, "values", bender_wrap_tuple(bender_tuple_end(value_items)));
        if (loops) ssa_put(record, "loops", ssa_loop_records(fn, loops));
        if (ignored_rest) ssa_put_integer(record, "ignored-rest", fn->ignored_rest_arity);
    }
    return bender_wrap_struct(bender_struct_end(record));
}

BENDERC_PRIVATE void benderc_ssa_publish(BenderCompiler *c) {
    int32_t count = bender_v_count(c->ssa_functions);
    BenderArray *sink = c->ssa_sink;
    if (!count || count > INT32_MAX - sink->count) return;
    int32_t total = sink->count + count;
    if ((uint64_t) total > SIZE_MAX / sizeof(Bender)) return;
    /* Bounded serialization, with no callbacks. Tuples and structs under
     * construction are not individually rooted until appended to the sink. */
    int lock = bender_gclock();
    bender_array_ensure(sink, total, (uint64_t)total * 2 > SIZE_MAX / sizeof(Bender) ? 1 : 2);
    ssa_paths(c, 0, bender_tuple_n(NULL, 0));
    if (c->ssa_function_limit) {
        c->ssa_functions[0].refusal = "function-budget";
        count = 1;
    }
    for (int32_t i = 0; i < count; i++) {
        const BenderSsaFunction *fn = c->ssa_functions + i;
        if (fn->path) bender_array_push(sink, ssa_graph(c, fn));
    }
    bender_gcunlock(lock);
}
