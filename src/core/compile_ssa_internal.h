/* AI-authored internal records shared by semantic capture and its CFG builder. */
#ifndef BENDER_COMPILE_SSA_INTERNAL_H
#define BENDER_COMPILE_SSA_INTERNAL_H

enum {
    SSA_NO_NORMAL_EXIT = -2, /* Distinct from a pending break at -1. */
    SSA_MAX_FUNCTIONS = 1024,
    SSA_MAX_FUNCTION_VALUES = 1024,
    SSA_MAX_FUNCTION_HANDLES = SSA_MAX_FUNCTION_VALUES + 1, /* One uncharged self placeholder. */
    SSA_MAX_COMPILE_VALUES = 32768,
    SSA_MAX_CALL_ARGUMENTS = 64,
    SSA_MAX_CONSTRUCTOR_ELEMENTS = 64,
    SSA_MAX_LITERAL_NODES = 1024,
    SSA_MAX_LITERAL_DEPTH = 32
};

typedef enum {
    SSA_ANY, SSA_BOTTOM, SSA_NUMBER, SSA_BOOLEAN, SSA_NIL,
    SSA_STRING, SSA_KEYWORD, SSA_FUNCTION, SSA_TUPLE, SSA_SYMBOL, SSA_ARRAY, SSA_TABLE
} SsaType;

typedef enum {
    SSA_PARAM, SSA_CONST, SSA_CAPTURE, SSA_ADD, SSA_SUB, SSA_MUL,
    SSA_DIV, SSA_BAND, SSA_BOR, SSA_BXOR,
    SSA_LT, SSA_EQ, SSA_GT, SSA_LTE, SSA_GTE, SSA_NEQ, /* Boolean comparison range. */
    SSA_PHI, SSA_BRANCH, SSA_JUMP, SSA_RETURN, SSA_BIND, SSA_READ,
    SSA_CLOSURE, SSA_CALL, SSA_PAIR, SSA_PAIR_GET, SSA_MOVE, SSA_MAKE_ARRAY,
    SSA_OPAQUE_CONST, SSA_TUPLE_BUILD, SSA_BRACKET_BUILD, SSA_DESTRUCTURE_INDEX, SSA_SELF,
    SSA_CELL_LOAD, SSA_CELL_STORE, SSA_SLIM, SSA_SRIM, SSA_SRUIM, SSA_MAKE_TABLE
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
        } list;
    } operands;
    int32_t preds[2];
    int32_t binding;
    int32_t related_function; /* Capture owner or child closure. */
    int32_t index; /* Parameter position, pair field or destructuring index. */
    const uint8_t *name;
    Bender literal;
    SsaType type;
    SsaOp op;
    uint8_t unary_minus; /* MULIM has only the left receiver's method lookup. */
    uint8_t exit_phi; /* The argument slice is followed by equally many predecessor IDs. */
    uint8_t materialized; /* A mutable capture must name one actual load. */
    uint8_t late_input; /* Place the load immediately before its sole consumer. */
} SsaValue;

static inline int ssa_has_owner(SsaOp op) {
    return op == SSA_CAPTURE || op == SSA_CELL_LOAD || op == SSA_CELL_STORE;
}

static inline int ssa_has_operand_list(const SsaValue *value) {
    SsaOp op = value->op;
    return value->exit_phi || op == SSA_CALL || op == SSA_MAKE_ARRAY ||
           op == SSA_TUPLE_BUILD || op == SSA_BRACKET_BUILD || op == SSA_MAKE_TABLE;
}

typedef struct {
    int32_t binding;
    int32_t version;
} SsaLocal;

typedef struct {
    int32_t preheader, header, body, latch, exit;
} SsaLoop;

struct BenderSsaFunction {
    SsaValue *values;
    SsaBlock *blocks;
    SsaLocal *locals; /* Live mutable bindings, ordered by declaration ID. */
    SsaLoop *loops; /* In header creation order. */
    /* Contiguous operand slices, plus predecessor IDs for loop-exit phis. */
    int32_t *operand_lists;
    const char *refusal;
    BenderTuple path;
    int32_t current_block;
    int32_t bytecode_start;
    int32_t mutable_events;
    int32_t cell_stores, last_store_end;
    int32_t late_inputs;
    int32_t ignored_rest_arity; /* Required prefix length, or -1 when absent. */
    int32_t self_value; /* Reserved LOAD_SELF handle, zero if absent. */
    int32_t self_binding; /* Set on the first lexical read of self. */
};

/* Calls fetch the callee after pushes. Ordered arithmetic fetches its
 * left input after evaluating the operands. Admit exactly the first
 * fetch at the operation's cursor. AI-authored by OpenAI GPT-6.3 Astra. */
static inline int32_t ssa_late_input(const BenderSsaFunction *fn, const SsaValue *v) {
    if (v->op == SSA_CALL && v->operands.list.count)
        return fn->operand_lists[v->operands.list.start];
    if (v->op >= SSA_ADD && v->op <= SSA_BXOR)
        return v->operands.args[0];
    return 0;
}

static inline int ssa_pending_self(const BenderSsaFunction *fn) {
    return fn->self_value && !fn->self_binding;
}

BENDERC_PRIVATE BenderSsaFunction *benderc_ssa_current(BenderCompiler *c);
BENDERC_PRIVATE int32_t benderc_ssa_emit(BenderCompiler *c, SsaValue value);
BENDERC_PRIVATE SsaType benderc_ssa_type(const BenderSsaFunction *fn, int32_t handle);
BENDERC_PRIVATE void benderc_ssa_prune_values(BenderSsaFunction *fn);

#endif
