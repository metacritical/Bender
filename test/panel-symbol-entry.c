/* Enter the equality PC without executing the candidate's preceding ldc.
 * Compare both operand orders with VM equality. AI-authored by OpenAI GPT-6.2 Astra. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <string.h>
#include "native.c"

static void resume_at_compare(const BenderNativeCode *code, Bender lhs, Bender literal_slot,
                              int negate, int vm_handles) {
    enum { COMPARE = 8, RETURN = 9 };
    assert(code->length == 10 && code->slotcount == 6);
    uint32_t words[10];
    memcpy(words, code->words, sizeof words);
    BenderFuncDef def = {0};
    def.bytecode = words;
    def.bytecode_length = code->length;
    def.slotcount = code->slotcount;
    def.native_code = code;
    Bender slots[6] = {lhs, bender_wrap_nil(), bender_wrap_integer(42), literal_slot,
                       bender_wrap_true(), bender_wrap_false()};
    Bender expected[6];
    memcpy(expected, slots, sizeof slots);
    if (!vm_handles) expected[2] = bender_wrap_boolean(bender_equals(lhs, literal_slot) != negate);
    BenderFiber fiber = {0};
    fiber.data = slots;
    uint32_t *pc = words + COMPARE;
    assert(code->execute(&fiber, &def, &pc) == BENDER_NATIVE_VM);
    assert(pc == words + (vm_handles ? COMPARE : RETURN));
    assert(!memcmp(slots, expected, sizeof slots));
}

int main(void) {
    assert(!bender_init());
    Bender plus = bender_csymbolv("plus");
    Bender minus = bender_csymbolv("minus");
    Bender string1 = bender_wrap_string(bender_cstring("same"));
    Bender string2 = bender_wrap_string(bender_cstring("same"));
    Bender tuple = bender_wrap_tuple(bender_tuple_n(&plus, 1));
    for (int neq = 0; neq <= 1; ++neq) {
        const BenderNativeCode *code = neq ? &nx_2_code : &nx_1_code;
        resume_at_compare(code, plus, plus, neq, 0);
        resume_at_compare(code, minus, plus, neq, 0);
        resume_at_compare(code, bender_ckeywordv("plus"), plus, neq, 0);
        resume_at_compare(code, tuple, plus, neq, 0);
        resume_at_compare(code, string1, string2, neq, 0);
        resume_at_compare(code, bender_wrap_number(-0.0), bender_wrap_number(0.0), neq, 0);
        resume_at_compare(code, tuple, tuple, neq, 1);
    }
    bender_deinit();
    return 0;
}
