/* AI-authored C1: conservative stable captured BINDINGS, diagnostic only. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "bytecode_capture_model.h"
#endif
#include <string.h>

typedef struct {
    int32_t writes[256], definition[256];
    BenderCaptureValueKind kinds[256];
    uint64_t bits[256];
    int32_t closure_slot;
    BenderCaptureLimits cap;
    BenderCaptureResult *out;
} CaptureScan;

static int capture_fail(CaptureScan *s, BenderCaptureReason reason) {
    s->out->reason = reason;
    return 0;
}
static int capture_work(CaptureScan *s, int32_t count) {
    if (count < 0 || count > s->cap.max_work - s->out->work)
        return capture_fail(s, C1_REASON_LIMIT);
    s->out->work += count;
    return 1;
}
static int capture_limits(CaptureScan *s, const BenderCaptureLimits *limit) {
    s->cap = (BenderCaptureLimits){C1_CAPTURE_WORDS, 256, C1_CAPTURE_CELLS,
                                 C1_CAPTURE_WORK, C1_CAPTURE_BYTES};
    if (limit) {
        if (limit->max_words < 0 || limit->max_words > s->cap.max_words ||
                limit->max_slots < 0 || limit->max_slots > s->cap.max_slots ||
                limit->max_cells < 0 || limit->max_cells > s->cap.max_cells ||
                limit->max_work < 0 || limit->max_work > s->cap.max_work ||
                limit->max_bytes > s->cap.max_bytes)
            return capture_fail(s, C1_REASON_LIMIT);
        s->cap = *limit;
    }
    s->out->accounted_bytes = sizeof(*s) + sizeof(*s->out) + 256 * sizeof(int);
    return s->out->accounted_bytes <= s->cap.max_bytes || capture_fail(s, C1_REASON_LIMIT);
}
/* All scalar caps precede every verifier loop / pointed-to array walk. This is
 * not an allocation-extent certificate: finalized backing storage is precondition. */
static int capture_shape(CaptureScan *s, const BenderFuncDef *d) {
    if (!d || d->slotcount < 0 || d->slotcount > s->cap.max_slots ||
            d->bytecode_length <= 0 || d->bytecode_length > s->cap.max_words - s->out->scanned_words ||
            d->constants_length < 0 || d->constants_length > 256 ||
            d->defs_length < 0 || d->defs_length > 1 ||
            d->environments_length < 0 || d->environments_length > 1 ||
            d->symbolmap_length < 0 || d->symbolmap_length > C1_CAPTURE_WORDS)
        return capture_fail(s, C1_REASON_LIMIT);
    if (!d->bytecode || (d->constants_length && !d->constants) ||
            (d->defs_length && !d->defs) || (d->environments_length && !d->environments) ||
            (d->symbolmap_length && !d->symbolmap)) return capture_fail(s, C1_REASON_INPUT);
    if (d->arity < 0 || d->arity > d->slotcount || d->min_arity != d->arity ||
            d->max_arity != d->arity) return capture_fail(s, C1_REASON_SHAPE);
    if (d->native_code || d->native_verified ||
            (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_STRUCTARG |
                         BENDER_FUNCDEF_FLAG_NAMEDARGS | BENDER_FUNCDEF_FLAG_FFI_ALIAS |
                         BENDER_FUNCDEF_FLAG_FFI_ALIAS_DECL))) return capture_fail(s, C1_REASON_CONTEXT);
    s->out->scanned_words += d->bytecode_length;
    return 1;
}
static int capture_verify(CaptureScan *s, BenderFuncDef *d) {
    if (!capture_work(s, 2 * d->bytecode_length + d->symbolmap_length)) return 0;
    return !bender_verify(d) || capture_fail(s, C1_REASON_VERIFY);
}
static int capture_literal(CaptureScan *s, const BenderFuncDef *d, uint32_t w,
                           int32_t pc, int32_t *slot) {
    uint32_t op = w & 127;
    BenderCaptureValueKind kind;
    uint64_t bits = 0;
    *slot = (int32_t)(w >> 8);
    if (op == JOP_LOAD_INTEGER) {
        double value = (double)((int32_t)w >> 16);
        *slot &= 255;
        kind = C1_VALUE_NUMBER;
        memcpy(&bits, &value, sizeof(value));
    } else if (op == JOP_LOAD_CONSTANT) {
        *slot &= 255;
        Bender value = d->constants[w >> 16]; /* verifier checked index */
        if (bender_checktype(value, BENDER_NUMBER)) {
            double number = bender_unwrap_number(value);
            kind = C1_VALUE_NUMBER;
            memcpy(&bits, &number, sizeof(number));
        } else if (bender_checktype(value, BENDER_BOOLEAN)) {
            kind = C1_VALUE_BOOLEAN; bits = !!bender_unwrap_boolean(value);
        } else if (bender_checktype(value, BENDER_NIL)) kind = C1_VALUE_NIL;
        else return capture_fail(s, C1_REASON_VALUE);
    } else if (op == JOP_LOAD_NIL) kind = C1_VALUE_NIL;
    else if (op == JOP_LOAD_TRUE || op == JOP_LOAD_FALSE) {
        kind = C1_VALUE_BOOLEAN; bits = op == JOP_LOAD_TRUE;
    } else return capture_fail(s, op == JOP_MOVE_NEAR || op == JOP_MOVE_FAR ?
                                     C1_REASON_ALIAS : C1_REASON_SHAPE);
    s->writes[*slot]++;
    s->definition[*slot] = pc;
    s->kinds[*slot] = kind;
    s->bits[*slot] = bits;
    return 1;
}
static int capture_parent(CaptureScan *s, const BenderFuncDef *p) {
    int32_t closure_slot = -1;
    for (int32_t pc = 0; pc < p->bytecode_length; pc++) {
        if (!capture_work(s, 1)) return 0;
        uint32_t w = p->bytecode[pc], op = w & 127;
        if (w & 128) return capture_fail(s, C1_REASON_CONTEXT);
        if (op == JOP_NOOP) continue;
        if (op == JOP_CLOSURE) {
            if (s->out->closure_pc >= 0 || (w >> 16) != 0)
                return capture_fail(s, C1_REASON_SHAPE);
            closure_slot = (w >> 8) & 255;
            s->closure_slot = closure_slot;
            s->writes[closure_slot]++;
            s->out->closure_pc = pc;
        } else if (op == JOP_RETURN) {
            if (pc != p->bytecode_length - 1 || s->out->closure_pc < 0 ||
                    (int32_t)(w >> 8) != closure_slot) return capture_fail(s, C1_REASON_RETURN);
        } else {
            int32_t slot;
            if (!capture_literal(s, p, w, pc, &slot)) return 0;
            if (closure_slot == slot) return capture_fail(s, C1_REASON_ALIAS);
        }
    }
    if ((p->bytecode[p->bytecode_length - 1] & 127) != JOP_RETURN || closure_slot < 0)
        return capture_fail(s, C1_REASON_RETURN);
    return 1;
}
static int capture_use(CaptureScan *s, const BenderFuncDef *p, int32_t slot, int32_t pc) {
    BenderCaptureResult *r = s->out;
    if (slot == s->closure_slot) return capture_fail(s, C1_REASON_ALIAS);
    if (p->closure_bitset) {
        if (!capture_work(s, 1)) return 0;
        if (!(p->closure_bitset[slot >> 5] & (UINT32_C(1) << (slot & 31))))
            return capture_fail(s, C1_REASON_ENV);
    }
    int32_t index = 0;
    while (index < r->cell_count) {
        if (!capture_work(s, 1)) return 0;
        if (r->cells[index].slot == slot) break;
        index++;
    }
    if (index == r->cell_count) {
        if (index == s->cap.max_cells) return capture_fail(s, C1_REASON_LIMIT);
        int parameter = slot < p->arity;
        if ((parameter && s->writes[slot] != 0) || (!parameter &&
                (s->writes[slot] != 1 || s->definition[slot] < 0 ||
                 s->definition[slot] >= r->closure_pc || s->kinds[slot] == C1_VALUE_UNKNOWN)))
            return capture_fail(s, C1_REASON_WRITE);
        BenderCaptureCell *cell = r->cells + r->cell_count++;
        cell->slot = slot;
        cell->definition_pc = parameter ? -1 : s->definition[slot];
        cell->entry_parameter = parameter;
        cell->first_use_pc = pc;
        cell->value_kind = parameter ? C1_VALUE_UNKNOWN : s->kinds[slot];
        cell->deep_scalar = !parameter;
        cell->primitive_bits = parameter ? 0 : s->bits[slot];
    }
    r->cells[index].use_count++;
    r->uses[r->use_count++] = (BenderCaptureUse){1, pc, 0, slot, index};
    return 1;
}
static int capture_child(CaptureScan *s, const BenderFuncDef *p, const BenderFuncDef *c) {
    int initialized[256] = {0};
    for (int32_t pc = 0; pc < c->bytecode_length; pc++) {
        if (!capture_work(s, 1)) return 0;
        uint32_t w = c->bytecode[pc], op = w & 127;
        if (w & 128) return capture_fail(s, C1_REASON_CONTEXT);
        if (op == JOP_NOOP) continue;
        if (op == JOP_LOAD_UPVALUE) {
            int32_t dst = (w >> 8) & 255, env = (w >> 16) & 255, slot = w >> 24;
            if (env || slot >= p->slotcount) return capture_fail(s, C1_REASON_ENV);
            if (!capture_use(s, p, slot, pc)) return 0;
            initialized[dst] = 1;
        } else if (op == JOP_RETURN) {
            if (pc != c->bytecode_length - 1 || !initialized[w >> 8])
                return capture_fail(s, C1_REASON_RETURN);
        } else return capture_fail(s, op == JOP_SET_UPVALUE ? C1_REASON_WRITE : C1_REASON_SHAPE);
    }
    if ((c->bytecode[c->bytecode_length - 1] & 127) != JOP_RETURN)
        return capture_fail(s, C1_REASON_RETURN);
    return s->out->cell_count > 0 || capture_fail(s, C1_REASON_NO_CAPTURE);
}
void bender_capture_analyze(BenderFunction *factory, const BenderCaptureLimits *limit,
                            BenderCaptureResult *result) {
    if (!result) return;
    memset(result, 0, sizeof(*result));
    result->reason = C1_REASON_INPUT;
    result->closure_pc = -1;
    CaptureScan s;
    memset(&s, 0, sizeof(s));
    s.out = result;
    s.closure_slot = -1;
    for (int32_t i = 0; i < 256; i++) s.definition[i] = -1;
    if (!capture_limits(&s, limit) || !factory) return;
    size_t mark = bender_gcshadow_mark();
    bender_gcshadow_push(bender_wrap_function(factory));
    const BenderFuncDef *p = factory->def, *c = NULL;
    if (!capture_shape(&s, p)) goto done;
    if (p->environments_length || p->defs_length != 1) {
        capture_fail(&s, p->defs_length ? C1_REASON_GRAPH : C1_REASON_NO_CAPTURE); goto done;
    }
    c = p->defs[0];
    if (!c || c == p) { capture_fail(&s, C1_REASON_GRAPH); goto done; }
    if (!capture_shape(&s, c)) goto done;
    if (c->defs_length || c->environments_length != 1 || c->arity) {
        capture_fail(&s, C1_REASON_GRAPH); goto done;
    }
    if (c->environments[0] != -1) { capture_fail(&s, C1_REASON_ENV); goto done; }
    if (!capture_verify(&s, (BenderFuncDef *)p) || !capture_verify(&s, (BenderFuncDef *)c) ||
            !capture_parent(&s, p) || !capture_child(&s, p, c)) goto done;
    result->status = C1_STABLE_BINDING;
    result->reason = C1_REASON_NONE;
    result->may_return = 1;
done:
    if (result->status != C1_STABLE_BINDING) {
        result->cell_count = result->use_count = 0;
        memset(result->cells, 0, sizeof(result->cells));
        memset(result->uses, 0, sizeof(result->uses));
        result->closure_pc = -1;
    }
    bender_gcshadow_pop_to(mark);
}
