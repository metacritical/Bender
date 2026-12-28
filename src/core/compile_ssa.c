/* AI-authored semantic SSA capture for the ordinary compiler's shadow mode. */

#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif

enum {
    SSA_MAX_FUNCTIONS = 1024,
    SSA_MAX_FUNCTION_VALUES = 1024,
    SSA_MAX_COMPILE_VALUES = 32768,
    SSA_MAX_CALL_ARGUMENTS = 64
};

typedef enum {
    SSA_ANY, SSA_BOTTOM, SSA_NUMBER, SSA_BOOLEAN, SSA_NIL,
    SSA_STRING, SSA_KEYWORD, SSA_FUNCTION, SSA_TUPLE
} SsaType;

typedef enum {
    SSA_PARAM, SSA_CONST, SSA_CAPTURE, SSA_ADD, SSA_SUB, SSA_MUL,
    SSA_DIV, SSA_BAND, SSA_BOR, SSA_BXOR,
    SSA_LT, SSA_EQ, SSA_GT, SSA_LTE, SSA_GTE, SSA_NEQ, /* Boolean comparison range. */
    SSA_PHI, SSA_BRANCH, SSA_JUMP, SSA_RETURN, SSA_BIND, SSA_READ,
    SSA_CLOSURE, SSA_CALL, SSA_PAIR, SSA_PAIR_GET
} SsaOp;

typedef struct {
    int32_t succ[2];
    int count;
} SsaBlock;

typedef struct {
    BenderSourceMapping source;
    int32_t pc;
    int32_t block;
    union {
        int32_t args[2];
        struct {
            int32_t start;
            int32_t count;
        } call;
    } operands;
    int32_t preds[2];
    int32_t binding;
    int32_t related_function; /* Capture owner or child closure. */
    int32_t index; /* Parameter position or pair field. */
    const uint8_t *name;
    Bender literal;
    SsaType type;
    SsaOp op;
} SsaValue;

struct BenderSsaFunction {
    SsaValue *values;
    SsaBlock *blocks;
    /* One-based value handles. Call operands are stored in contiguous slices,
     * bounded by the value and per-call argument budgets. */
    int32_t *call_operands;
    const char *refusal;
    BenderTuple path;
    int32_t current_block;
    int32_t bytecode_start;
};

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
        bender_v_free(c->ssa_functions[i].call_operands);
    }
    bender_v_free(c->ssa_functions);
    bender_v_free(c->ssa_defs);
    if (c->source) bender_gcunroot(bender_wrap_string(c->source));
    bender_gcunroot(bender_wrap_array(c->ssa_sink));
}

BENDERC_PRIVATE void benderc_ssa_enter(BenderCompiler *c) {
    BenderScope *scope = c->scope;
    /* A non-function while body that creates closures is discarded and
     * lowered again as a synthetic function. Skip that first pass. */
    if ((scope->flags & (BENDER_SCOPE_UNUSED | BENDER_SCOPE_WHILE)) ||
            (scope->parent && scope->parent->ssa_function < 0)) return;
    if (!(scope->flags & BENDER_SCOPE_FUNCTION)) {
        scope->ssa_function = scope->parent->ssa_function;
        return;
    }
    if (bender_v_count(c->ssa_functions) == SSA_MAX_FUNCTIONS) {
        c->ssa_function_limit = 1;
        return;
    }
    BenderSsaFunction fn = {0};
    SsaBlock entry = {0};
    fn.bytecode_start = scope->bytecode_start;
    bender_v_push(fn.blocks, entry);
    scope->ssa_function = bender_v_count(c->ssa_functions);
    bender_v_push(c->ssa_functions, fn);
    bender_v_push(c->ssa_defs, NULL);
}

BENDERC_PRIVATE void benderc_ssa_finish(BenderCompiler *c, BenderFuncDef *def) {
    int32_t index = c->scope->ssa_function;
    if (index >= 0) c->ssa_defs[index] = def;
}

static BenderSsaFunction *ssa_current(BenderCompiler *c) {
    int32_t index = c->scope->ssa_function;
    return index < 0 ? NULL : c->ssa_functions + index;
}

BENDERC_PRIVATE void benderc_ssa_refuse(BenderCompiler *c, const char *reason) {
    BenderSsaFunction *fn = ssa_current(c);
    if (fn && !fn->refusal) fn->refusal = reason;
}

static SsaType ssa_type(const BenderSsaFunction *fn, int32_t handle) {
    return handle > 0 ? fn->values[handle - 1].type : SSA_ANY;
}

static int32_t ssa_emit(BenderCompiler *c, SsaValue value) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn || fn->refusal) return 0;
    if (bender_v_count(fn->values) == SSA_MAX_FUNCTION_VALUES ||
            c->ssa_value_count == SSA_MAX_COMPILE_VALUES) {
        fn->refusal = "value-budget";
        return 0;
    }
    value.block = fn->current_block;
    value.source = c->current_mapping;
    value.pc = bender_v_count(c->buffer) - fn->bytecode_start;
    if (value.op == SSA_CONST && (value.type == SSA_STRING || value.type == SSA_KEYWORD ||
            value.type == SSA_FUNCTION || value.type == SSA_TUPLE))
        benderc_pin(c, value.literal);
    if (value.name) benderc_pin(c, bender_wrap_symbol(value.name));
    bender_v_push(fn->values, value);
    c->ssa_value_count++;
    return bender_v_count(fn->values);
}

BENDERC_PRIVATE int32_t benderc_ssa_constant(BenderCompiler *c, Bender x, const uint8_t *name) {
    SsaType type;
    switch (bender_type(x)) {
        case BENDER_NUMBER: type = SSA_NUMBER; break;
        case BENDER_BOOLEAN: type = SSA_BOOLEAN; break;
        case BENDER_NIL: type = SSA_NIL; break;
        case BENDER_STRING: type = SSA_STRING; break;
        case BENDER_KEYWORD: type = SSA_KEYWORD; break;
        case BENDER_FUNCTION: type = SSA_FUNCTION; break;
        case BENDER_TUPLE: type = SSA_TUPLE; break;
        default: benderc_ssa_refuse(c, "constant-kind"); return 0;
    }
    return ssa_emit(c, (SsaValue){.op = SSA_CONST, .type = type, .literal = x, .name = name});
}

BENDERC_PRIVATE int32_t benderc_ssa_name(BenderCompiler *c, const uint8_t *sym, int32_t param,
                                       int32_t initializer, int32_t *binding) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn) return 0;
    if (c->ssa_next_binding == INT32_MAX) {
        benderc_ssa_refuse(c, "binding-budget");
        return 0;
    }
    /* Keep declaration identity even if only a child has a graph. */
    *binding = ++c->ssa_next_binding;
    if (param < 0 && initializer == 0) {
        benderc_ssa_refuse(c, "binding-initializer");
        return 0;
    }
    return ssa_emit(c, (SsaValue){
        .op = param >= 0 ? SSA_PARAM : SSA_BIND, .type = ssa_type(fn, initializer),
        .operands.args = {initializer}, .index = param, .binding = *binding, .name = sym
    });
}

BENDERC_PRIVATE int32_t benderc_ssa_read(BenderCompiler *c, const SymPair *pair, int32_t owner, int mutable) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn || fn->refusal) return 0;
    if (mutable || owner < 0 || pair->ssa_binding == 0) {
        benderc_ssa_refuse(c, "lexical-binding");
        return 0;
    }
    int capture = owner != c->scope->ssa_function;
    int32_t declaration = capture ? 0 : pair->slot.ssa_value;
    if (!capture && !declaration) {
        benderc_ssa_refuse(c, "lexical-binding");
        return 0;
    }
    return ssa_emit(c, (SsaValue){
        .op = capture ? SSA_CAPTURE : SSA_READ, .type = ssa_type(fn, declaration),
        .operands.args = {declaration}, .related_function = owner,
        .binding = pair->ssa_binding, .name = pair->sym
    });
}

BENDERC_PRIVATE int32_t benderc_ssa_pair(BenderCompiler *c, const BenderSlot *args) {
    if (!args[0].ssa_value || !args[1].ssa_value ||
            ((args[0].flags | args[1].flags) & BENDER_SLOT_SPLICED)) {
        benderc_ssa_refuse(c, "constructor");
        return 0;
    }
    return ssa_emit(c, (SsaValue){
        .op = SSA_PAIR, .type = SSA_TUPLE, .operands.args = {args[0].ssa_value, args[1].ssa_value}
    });
}

static int32_t ssa_pair_get(BenderCompiler *c, const BenderSsaFunction *fn, const BenderSlot *args) {
    if (!args[1].ssa_value || !(args[1].flags & BENDER_SLOT_CONSTANT) ||
            !bender_checktype(args[1].constant, BENDER_NUMBER)) return 0;
    double index = bender_unwrap_number(args[1].constant);
    if (index != 0 && index != 1) return 0;
    /* Built-in get and in agree for these two fields of a proven pair. */
    for (int32_t handle = args[0].ssa_value; handle > 0;) {
        const SsaValue *value = fn->values + handle - 1;
        if (value->op == SSA_PAIR)
            return ssa_emit(c, (SsaValue){
                .op = SSA_PAIR_GET, .type = SSA_ANY, .operands.args = {args[0].ssa_value},
                .index = (int32_t)index
            });
        if (value->op != SSA_BIND && value->op != SSA_READ) break;
        handle = value->operands.args[0];
    }
    return 0;
}

BENDERC_PRIVATE int32_t benderc_ssa_binary(BenderCompiler *c, uint32_t tag, const BenderSlot *args) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn || fn->refusal || bender_v_count(args) != 2) return 0;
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
    int32_t lhs = args[0].ssa_value;
    int32_t rhs = args[1].ssa_value;
    if (!lhs || !rhs) return 0;
    SsaType type = SSA_ANY;
    if (op >= SSA_LT && op <= SSA_NEQ) type = SSA_BOOLEAN;
    else if (ssa_type(fn, lhs) == SSA_NUMBER && ssa_type(fn, rhs) == SSA_NUMBER) type = SSA_NUMBER;
    return ssa_emit(c, (SsaValue){.op = op, .type = type, .operands.args = {lhs, rhs}});
}

BENDERC_PRIVATE int32_t benderc_ssa_call(BenderCompiler *c, BenderSlot callee, const BenderSlot *args) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn || fn->refusal || !callee.ssa_value) return 0;
    if (callee.flags & BENDER_SLOT_CONSTANT) {
        if (!bender_checktype(callee.constant, BENDER_FUNCTION)) return 0;
        BenderFuncDef *def = bender_unwrap_function(callee.constant)->def;
        if (def->min_arity != def->max_arity ||
                (def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_STRUCTARG |
                               BENDER_FUNCDEF_FLAG_NAMEDARGS))) return 0;
    }
    int32_t count = bender_v_count(args);
    if (count > SSA_MAX_CALL_ARGUMENTS) {
        benderc_ssa_refuse(c, "call-operand-budget");
        return 0;
    }
    for (int32_t i = 0; i < count; i++) {
        if (!args[i].ssa_value) return 0;
    }
    int32_t handle = ssa_emit(c, (SsaValue){
        .op = SSA_CALL, .type = SSA_ANY,
        .operands.call = {bender_v_count(fn->call_operands), count + 1}
    });
    if (handle) {
        bender_v_push(fn->call_operands, callee.ssa_value);
        for (int32_t i = 0; i < count; i++) bender_v_push(fn->call_operands, args[i].ssa_value);
    }
    return handle;
}

BENDERC_PRIVATE int32_t benderc_ssa_closure(BenderCompiler *c, int32_t child) {
    if (child < 0) {
        benderc_ssa_refuse(c, "closure-identity");
        return 0;
    }
    return ssa_emit(c, (SsaValue){.op = SSA_CLOSURE, .type = SSA_FUNCTION, .related_function = child});
}

BENDERC_PRIVATE void benderc_ssa_return(BenderCompiler *c, int32_t value) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn || fn->refusal) return;
    if (!value) {
        benderc_ssa_refuse(c, "return-value");
        return;
    }
    BenderSourceMapping previous = c->current_mapping;
    c->current_mapping = fn->values[value - 1].source;
    ssa_emit(c, (SsaValue){.op = SSA_RETURN, .type = SSA_BOTTOM, .operands.args = {value}});
    c->current_mapping = previous;
}

static int32_t ssa_block(BenderSsaFunction *fn) {
    int32_t id = bender_v_count(fn->blocks);
    SsaBlock block = {0};
    bender_v_push(fn->blocks, block);
    return id;
}

BENDERC_PRIVATE int32_t benderc_ssa_branch(BenderCompiler *c, int32_t value, uint8_t false_jump) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn || fn->refusal) return -1;
    if (!value) {
        benderc_ssa_refuse(c, "condition-value");
        return -1;
    }
    /* The bytecode condition classifier may lower a nil test directly.
     * Normalize it to equality, and wire truthy/falsy successors in order. */
    if (false_jump == JOP_JUMP_IF_NIL || false_jump == JOP_JUMP_IF_NOT_NIL) {
        int32_t nil = benderc_ssa_constant(c, bender_wrap_nil(), NULL);
        value = ssa_emit(c, (SsaValue){.op = SSA_EQ, .type = SSA_BOOLEAN, .operands.args = {value, nil}});
    }
    if (!ssa_emit(c, (SsaValue){.op = SSA_BRANCH, .type = SSA_BOTTOM, .operands.args = {value}})) return -1;
    int32_t left = ssa_block(fn);
    int32_t right = ssa_block(fn);
    int invert = false_jump == JOP_JUMP_IF || false_jump == JOP_JUMP_IF_NIL;
    fn->blocks[fn->current_block] = (SsaBlock){{invert ? right : left, invert ? left : right}, 2};
    fn->current_block = left;
    return right;
}

BENDERC_PRIVATE int32_t benderc_ssa_else(BenderCompiler *c, int32_t right_block) {
    if (right_block < 0 || !ssa_emit(c, (SsaValue){.op = SSA_JUMP, .type = SSA_BOTTOM})) return -1;
    BenderSsaFunction *fn = ssa_current(c);
    int32_t left_end = fn->current_block;
    fn->current_block = right_block;
    return left_end;
}

BENDERC_PRIVATE int32_t benderc_ssa_join(BenderCompiler *c, int32_t left_block, int32_t left, int32_t right) {
    BenderSsaFunction *fn = ssa_current(c);
    if (!fn || fn->refusal) return 0;
    if (left_block < 0 || !left || !right) {
        benderc_ssa_refuse(c, "join-value");
        return 0;
    }
    if (!ssa_emit(c, (SsaValue){.op = SSA_JUMP, .type = SSA_BOTTOM})) return 0;
    int32_t right_block = fn->current_block;
    int32_t join = ssa_block(fn);
    fn->blocks[left_block] = (SsaBlock){{join}, 1};
    fn->blocks[right_block] = (SsaBlock){{join}, 1};
    fn->current_block = join;
    SsaType left_type = ssa_type(fn, left);
    return ssa_emit(c, (SsaValue){
        .op = SSA_PHI, .type = left_type == ssa_type(fn, right) ? left_type : SSA_ANY,
        .operands.args = {left, right}, .preds = {left_block, right_block}
    });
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
        "any", "bottom", "number", "boolean", "nil", "string", "keyword", "function", "tuple"
    };
    static const char *const ops[] = {
        "param", "const", "capture", "add", "sub", "mul", "div", "band", "bor", "bxor",
        "lt", "eq", "gt", "lte", "gte", "neq",
        "phi", "branch", "jump", "return", "bind", "read", "closure", "call", "pair", "pair-get"
    };
    int has_index = value->op == SSA_PARAM || value->op == SSA_PAIR_GET;
    int fields = 8 + (value->op == SSA_PHI) + has_index + (value->op == SSA_CLOSURE) +
                 (value->op == SSA_CAPTURE) + !!value->name + !!value->binding +
                 (value->op == SSA_CONST && value->type != SSA_NIL);
    BenderKV *record = bender_struct_begin(fields);
    ssa_put_integer(record, "id", id);
    ssa_put_integer(record, "block", value->block);
    ssa_put(record, "op", bender_ckeywordv(ops[value->op]));
    ssa_put(record, "type", bender_ckeywordv(types[value->type]));
    if (value->op == SSA_CALL) {
        ssa_put(record, "args", ssa_indices(fn->call_operands + value->operands.call.start,
                                           value->operands.call.count, -1));
    } else {
        const int32_t *args = value->operands.args;
        ssa_put(record, "args", ssa_indices(args, !!args[0] + !!args[1], -1));
    }
    ssa_put_integer(record, "pc", value->pc);
    ssa_put_integer(record, "line", value->source.line);
    ssa_put_integer(record, "column", value->source.column);
    if (value->op == SSA_PHI) ssa_put(record, "preds", ssa_indices(value->preds, 2, 0));
    if (has_index) ssa_put_integer(record, "index", value->index);
    if (value->name) ssa_put(record, "name", bender_wrap_symbol(value->name));
    if (value->binding) ssa_put_integer(record, "binding", value->binding - 1);
    if (value->op == SSA_CONST && value->type != SSA_NIL) ssa_put(record, "literal", value->literal);
    if (value->op == SSA_CAPTURE || value->op == SSA_CLOSURE)
        ssa_put(record, value->op == SSA_CAPTURE ? "owner-path" : "child-path",
                bender_wrap_tuple(c->ssa_functions[value->related_function].path));
    return bender_wrap_struct(bender_struct_end(record));
}

static Bender ssa_graph(BenderCompiler *c, const BenderSsaFunction *fn) {
    const char *refusal = fn->refusal;
    if (!refusal) {
        for (int32_t i = 0; i < bender_v_count(fn->values); i++) {
            const SsaValue *value = fn->values + i;
            if ((value->op == SSA_CAPTURE || value->op == SSA_CLOSURE) &&
                    !c->ssa_functions[value->related_function].path) {
                refusal = "pruned-function";
                break;
            }
        }
    }
    BenderKV *record = bender_struct_begin((refusal ? 2 : 3) + !!c->source);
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
