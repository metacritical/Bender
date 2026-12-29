/* AI-authored guarded numeric opcode selection. Compiler-only metadata is
 * consumed after ALL optimization: only low opcode bits change, so existing
 * per-PC profile events/generations, source maps and poll boundaries remain
 * valid. An annotation is an expectation, NEVER an unchecked numeric proof.
 * Keep this pass separate from analysis-only dead-definition retention. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "compile_internal.h"
#include "util.h"
#include "vector.h"
#endif

BENDERC_PRIVATE int benderc_numeric_requested(const BenderCompiler *c) {
    if (c->legacy_codegen) return 0;
    if (bender_truthy(bender_table_get_keyword(c->env, "no-typed-num-codegen"))) return 0;
    const char *v = getenv("BENDER_CODEGEN_TYPED_NUM");
    return !(v && v[0] == '0' && v[1] == '\0');
}

static int numeric_hint_scalar(Bender x) {
    return bender_keyeq(x, "number") || bender_keyeq(x, "double");
}

/* Refuse entire bodies outside this bounded straight-line scalar subset. */
static int numeric_hint_body(BenderFuncDef *d) {
    if (d->arity <= 0 || d->arity != d->min_arity || d->arity != d->max_arity ||
            d->environments_length || d->closure_bitset || d->defs_length ||
            (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                         BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS))) return 0;
    if (bender_verify(d)) return 0;
    for (int32_t pc = 0; pc < d->bytecode_length; pc++) {
        uint32_t w = d->bytecode[pc];
        if (w & 0x80) return 0;
        switch (w & 0x7F) {
            case JOP_NOOP:
            case JOP_LOAD_INTEGER: case JOP_LOAD_CONSTANT:
            case JOP_LOAD_NIL: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE:
            case JOP_MOVE_NEAR: case JOP_MOVE_FAR:
            case JOP_ADD: case JOP_SUBTRACT: case JOP_MULTIPLY: case JOP_DIVIDE:
            case JOP_ADD_NUM: case JOP_SUBTRACT_NUM:
            case JOP_MULTIPLY_NUM: case JOP_DIVIDE_NUM:
            case JOP_ADD_IMMEDIATE: case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY_IMMEDIATE: case JOP_DIVIDE_IMMEDIATE:
            case JOP_RETURN: case JOP_RETURN_NIL:
                break;
            default: return 0;
        }
    }
    return 1;
}

static void numeric_hint_apply(BenderFuncDef *d, Bender hint) {
    Bender params = bender_get(hint, bender_ckeywordv("params"));
    const Bender *items;
    int32_t count;
    if (!bender_indexed_view(params, &items, &count) || count != d->arity) return;
    for (int32_t i = 0; i < count; i++) {
        if (!numeric_hint_scalar(items[i])) return;
    }
    if (!numeric_hint_body(d)) return;
    uint8_t *expected = bender_calloc((size_t)d->slotcount, sizeof(uint8_t));
    if (!expected) BENDER_OUT_OF_MEMORY;
    for (int32_t i = 0; i < count; i++) expected[i] = 1;
    for (int32_t pc = 0; pc < d->bytecode_length; pc++) {
        uint32_t w = d->bytecode[pc], op = w & 0x7F;
        uint32_t a = (w >> 8) & 255, b = (w >> 16) & 255, c = w >> 24;
        int result = 0;
        switch (op) {
            case JOP_NOOP: case JOP_RETURN: case JOP_RETURN_NIL: continue;
            case JOP_LOAD_INTEGER: result = 1; break;
            case JOP_LOAD_CONSTANT:
                result = bender_checktype(d->constants[w >> 16], BENDER_NUMBER); break;
            case JOP_LOAD_NIL: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE:
                a = w >> 8; break;
            case JOP_MOVE_NEAR: result = expected[w >> 16]; break;
            case JOP_MOVE_FAR:
                expected[w >> 16] = expected[a]; continue;
            case JOP_ADD_IMMEDIATE: case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY_IMMEDIATE: case JOP_DIVIDE_IMMEDIATE:
                result = expected[b]; break;
            default:
                /* Snapshot operands before a potentially aliased destination.
                 * Even wrong-hint overload results keep runtime guards at ALL
                 * later operations; this is not native proof propagation. */
                result = expected[b] && expected[c];
                if (result) {
                    switch (op) {
                        case JOP_ADD: op = JOP_ADD_NUM; break;
                        case JOP_SUBTRACT: op = JOP_SUBTRACT_NUM; break;
                        case JOP_MULTIPLY: op = JOP_MULTIPLY_NUM; break;
                        case JOP_DIVIDE: op = JOP_DIVIDE_NUM; break;
                    }
                    d->bytecode[pc] = (w & ~0x7FU) | op;
                }
                break;
        }
        expected[a] = (uint8_t)result;
    }
    bender_free(expected);
}

static void numeric_hint_tree(BenderCompiler *c, BenderFuncDef *d) {
    for (int32_t j = 0; j < d->defs_length; j++) {
        BenderFuncDef *child = d->defs[j];
        for (int32_t i = 0; i < bender_v_count(c->numeric_hints); i++) {
            if (c->numeric_hints[i].child == child) {
                numeric_hint_apply(child, c->numeric_hints[i].hint);
                break;
            }
        }
        numeric_hint_tree(c, child);
    }
}

BENDERC_PRIVATE void benderc_numeric_finalize(BenderCompiler *c, BenderFuncDef *root) {
    if (benderc_numeric_requested(c) && c->numeric_hints) numeric_hint_tree(c, root);
}
