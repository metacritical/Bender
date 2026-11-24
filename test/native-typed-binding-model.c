/* AI-authored analysis-only copied-model tests; no executor is involved. */
#include "../src/core/native_typed_binding.h"
#include <assert.h>
#include <stdint.h>

/* Inspection results cannot safely be treated as a boolean permission. */
typedef char inspection_different_is_nonzero[(BENDER_TB_DIFFERENT != 0) ? 1 : -1];
typedef char inspection_equal_is_nonzero[(BENDER_TB_MODEL_EQUAL != 0) ? 1 : -1];
#define CHECK(x) assert(x)
#define DIFFERENT(field) do { b = a; b.field++; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT); } while (0)
static BenderTypedBindingInspection inspect(const BenderTypedBindingModel *a,
                                            const BenderTypedBindingModel *b) {
    return bender_typed_binding_inspect_models(a, b);
}
int main(void) {
    BenderTypedBindingModel a = {0}, b, saved;
    uint32_t i;
    a.schema = 1; a.profile = 1; a.flags = 2; a.slotcount = 8;
    a.arity = 1; a.min_arity = 1; a.max_arity = 2;
    a.word_count = 9; a.constant_count = 3; a.env_count = 2; a.mask_bytes = 2;
    for (i = 0; i < a.word_count; i++) a.words[i] = i + 10;
    a.constants[0].kind = 1;
    a.constants[1].kind = 2; a.constants[1].bits = 1;
    a.constants[2].kind = 3; a.constants[2].bits = UINT64_C(0x8000000000000000);
    a.environments[0] = -1; a.environments[1] = 4;
    a.mask[0] = 0x81; a.mask[1] = 1;
    b = a; CHECK(inspect(&a, &b) == BENDER_TB_MODEL_EQUAL);
    CHECK(!bender_native_typed_binding_authorizes(&a, &b));
    b.words[0]++; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    CHECK(!bender_native_typed_binding_authorizes(&a, &b));
    b.unsupported = 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    CHECK(!bender_native_typed_binding_authorizes(&a, &b));
    CHECK(!bender_native_typed_binding_authorizes(0, 0));
    DIFFERENT(profile); DIFFERENT(flags); DIFFERENT(slotcount);
    DIFFERENT(arity); DIFFERENT(min_arity); DIFFERENT(max_arity);
    b = a; b.word_count = 8; b.mask_bytes = 1;
    CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    b = a; b.constant_count--; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    b = a; b.env_count--; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    for (i = 0; i < a.word_count; i++) {
        b = a; b.words[i] ^= 1; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    }
    for (i = 0; i < a.env_count; i++) {
        b = a; b.environments[i]++; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    }
    b = a; b.constants[1].bits = 0; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    b = a; b.constants[1].kind = 3; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    b = a; b.constants[2].bits = 0; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    a.constants[2].bits = UINT64_C(0x7ff8000000000001); b = a;
    b.constants[2].bits++; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    b = a; b.mask[0] ^= 1; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    b = a; b.mask[1] ^= 1; CHECK(inspect(&a, &b) == BENDER_TB_DIFFERENT);
    b = a; b.mask[1] |= 2; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.mask_bytes = 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.constants[0].kind = 0; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.constants[0].bits = 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.constants[1].bits = 2; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.unsupported = 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.schema = 2; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.profile = 0; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.word_count = BENDER_TB_WORD_LIMIT + 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.constant_count = BENDER_TB_CONSTANT_LIMIT + 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.env_count = BENDER_TB_ENV_LIMIT + 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    b = a; b.mask_bytes = BENDER_TB_MASK_LIMIT + 1; CHECK(inspect(&a, &b) == BENDER_TB_REFUSED);
    CHECK(inspect(0, &a) == BENDER_TB_REFUSED);
    /* ABA and copies: equality is only current content, not history or identity. */
    saved = a; b = a; b.words[0]++; CHECK(inspect(&saved, &b) == BENDER_TB_DIFFERENT);
    b.words[0]--; CHECK(inspect(&saved, &b) == BENDER_TB_MODEL_EQUAL);
    b.words[BENDER_TB_WORD_LIMIT - 1]++; CHECK(inspect(&saved, &b) == BENDER_TB_MODEL_EQUAL);
    return 0;
}
