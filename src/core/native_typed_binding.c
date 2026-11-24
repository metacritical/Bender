/* AI-authored test-only model comparison; no live runtime objects or authority. */
#include "native_typed_binding.h"
#include <stddef.h>

static int model_valid(const BenderTypedBindingModel *m) {
    uint32_t i, expected_mask;
    if (!m || m->schema != 1 || !m->profile || m->unsupported ||
        m->word_count > BENDER_TB_WORD_LIMIT ||
        m->constant_count > BENDER_TB_CONSTANT_LIMIT ||
        m->env_count > BENDER_TB_ENV_LIMIT ||
        m->mask_bytes > BENDER_TB_MASK_LIMIT) return 0;
    expected_mask = (m->word_count + 7u) / 8u;
    if (m->mask_bytes != expected_mask) return 0;
    if ((m->word_count & 7u) &&
        (m->mask[m->mask_bytes - 1] & (uint8_t)(0xffu << (m->word_count & 7u)))) return 0;
    for (i = 0; i < m->constant_count; i++) {
        const BenderTypedBindingConstantModel *c = &m->constants[i];
        if (c->kind == 1) { if (c->bits != 0) return 0; }
        else if (c->kind == 2) { if (c->bits > 1) return 0; }
        else if (c->kind != 3) return 0;
    }
    return 1;
}

BenderTypedBindingInspection bender_typed_binding_inspect_models(
    const BenderTypedBindingModel *a, const BenderTypedBindingModel *b) {
    uint32_t i;
    if (!model_valid(a) || !model_valid(b)) return BENDER_TB_REFUSED;
    if (a->schema != b->schema || a->profile != b->profile ||
        a->flags != b->flags || a->slotcount != b->slotcount ||
        a->arity != b->arity || a->min_arity != b->min_arity ||
        a->max_arity != b->max_arity || a->word_count != b->word_count ||
        a->constant_count != b->constant_count || a->env_count != b->env_count ||
        a->mask_bytes != b->mask_bytes) return BENDER_TB_DIFFERENT;
    for (i = 0; i < a->word_count; i++)
        if (a->words[i] != b->words[i]) return BENDER_TB_DIFFERENT;
    for (i = 0; i < a->constant_count; i++)
        if (a->constants[i].kind != b->constants[i].kind ||
            a->constants[i].bits != b->constants[i].bits) return BENDER_TB_DIFFERENT;
    for (i = 0; i < a->env_count; i++)
        if (a->environments[i] != b->environments[i]) return BENDER_TB_DIFFERENT;
    for (i = 0; i < a->mask_bytes; i++)
        if (a->mask[i] != b->mask[i]) return BENDER_TB_DIFFERENT;
    return BENDER_TB_MODEL_EQUAL;
}

int bender_native_typed_binding_authorizes(const BenderTypedBindingModel *a,
                                           const BenderTypedBindingModel *b) {
    (void)a;
    (void)b;
    return 0;
}
