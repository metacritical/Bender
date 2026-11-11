/* AI-authored regression for preexisting signed-shift UB in inliner remapping.
 * Boundary arithmetic is a supplemental bitfield oracle, NOT full-size 24-bit
 * inliner coverage. Actual inliner fixtures below are small, verified bytecode.
 * Compile by including the exact isolated source-verified amalgamation. */
#ifndef C0_AMALGAMATION
#error "source-verified amalgamation required"
#endif
#include C0_AMALGAMATION
#include <assert.h>
#include <stdio.h>

/* Independent multiplication/mask oracle: never left-shift a signed offset. */
static uint32_t field_oracle(int32_t delta, unsigned shift) {
    uint64_t modulus = UINT64_C(1) << (32 - shift);
    int64_t normalized = delta;
    if (normalized < 0) normalized += (int64_t)modulus;
    return (uint32_t)((uint64_t)normalized * (UINT64_C(1) << shift));
}
static int32_t signed_field(uint32_t word, unsigned shift) {
    uint32_t field = word >> shift;
    uint32_t modulus = UINT32_C(1) << (32 - shift);
    return (int32_t)((int64_t)field - ((field & (modulus / 2)) ? modulus : 0));
}
static void boundaries(void) {
    for (unsigned shift = 8; shift <= 16; shift += 8) {
        int32_t max = (int32_t)((UINT32_C(1) << (31 - shift)) - 1);
        const int32_t values[] = {-max - 1, -max, -34, -1, 0, 1, 34, max - 1, max};
        for (size_t i = 0; i < sizeof(values) / sizeof(*values); i++) {
            uint32_t encoded = (uint32_t)values[i] << shift;
            assert(encoded == field_oracle(values[i], shift));
            assert(signed_field(encoded, shift) == values[i]);
        }
    }
}
static BenderFuncDef *def_words(const uint32_t *words, int count) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->slotcount = 3; d->arity = d->min_arity = d->max_arity = 1;
    d->bytecode_length = count;
    d->bytecode = bender_malloc((size_t)count * sizeof(uint32_t));
    memcpy(d->bytecode, words, (size_t)count * sizeof(uint32_t));
    assert(!bender_verify(d));
    return d;
}
static void actual(const uint32_t *words, int count, int branch_pc,
                   int32_t delta, unsigned shift, int n, int answer) {
    BenderFuncDef *original = def_words(words, count);
    uint32_t *code = bender_bytecode_inline_chunk(original, 2, 0, 0);
    /* No return expansion precedes these branch sites. Last return becomes
     * movn resultslot, then append normal return to model non-tail caller. */
    uint32_t lowmask = shift == 8 ? 255u : 65535u;
    assert(code[branch_pc] == ((words[branch_pc] & lowmask) | field_oracle(delta, shift)));
    assert(signed_field(code[branch_pc], shift) == delta);
    int length = bender_v_count(code);
    uint32_t *copy = bender_malloc((size_t)(length + 1) * sizeof(uint32_t));
    memcpy(copy, code, (size_t)length * sizeof(uint32_t));
    copy[length] = JOP_RETURN | (2u << 8);
    bender_v_free(code);
    BenderFuncDef *inlined = def_words(copy, length + 1);
    bender_free(copy);
    BenderFunction *a = bender_thunk(original), *b = bender_thunk(inlined);
    bender_gcroot(bender_wrap_function(a)); bender_gcroot(bender_wrap_function(b));
    Bender arg = bender_wrap_integer(n), x, y;
    assert(bender_pcall(a, 1, &arg, &x, NULL) == BENDER_SIGNAL_OK);
    assert(bender_pcall(b, 1, &arg, &y, NULL) == BENDER_SIGNAL_OK);
    assert(bender_equals(x, y) && bender_unwrap_number(y) == answer);
    assert(!memcmp(original->bytecode, words, (size_t)count * sizeof(uint32_t)));
    bender_gcunroot(bender_wrap_function(a)); bender_gcunroot(bender_wrap_function(b));
}
int main(void) {
    assert(!bender_init()); boundaries();
    const uint32_t forward_jump[] = {JOP_JUMP | (2u << 8), JOP_LOAD_INTEGER | (99u << 16), JOP_RETURN};
    actual(forward_jump, 3, 0, 2, 8, 7, 7);
    const uint32_t backward_jump[] = {JOP_ADD_IMMEDIATE | (255u << 24),
        JOP_GREATER_THAN_IMMEDIATE | (1u << 8),
        JOP_JUMP_IF_NOT | (1u << 8) | (2u << 16),
        JOP_JUMP | field_oracle(-3, 8), JOP_RETURN};
    actual(backward_jump, 5, 3, -3, 8, 3, 0);
    const uint32_t forward_cond[] = {JOP_JUMP_IF | (2u << 16), JOP_LOAD_INTEGER | (9u << 16), JOP_RETURN};
    actual(forward_cond, 3, 0, 2, 16, 7, 7);
    const uint32_t backward_cond[] = {JOP_ADD_IMMEDIATE | (255u << 24),
        JOP_GREATER_THAN_IMMEDIATE | (1u << 8),
        JOP_JUMP_IF | (1u << 8) | field_oracle(-2, 16), JOP_RETURN};
    actual(backward_cond, 4, 2, -2, 16, 3, 0);
    /* Existing verifier accepts an in-range zero-offset jump, but it loops;
     * test encoding only. Out-of-range target remains rejected, not expanded. */
    const uint32_t zero[] = {JOP_JUMP, JOP_RETURN};
    BenderFuncDef *d = def_words(zero, 2);
    uint32_t *code = bender_bytecode_inline_chunk(d, 2, 0, 0);
    assert(code[0] == JOP_JUMP); bender_v_free(code);
    d->bytecode[0] = JOP_JUMP | (2u << 8); assert(bender_verify(d) == 5);
    d->bytecode[0] = JOP_JUMP;
    bender_deinit(); puts("AI-authored inliner branch words/boundaries/execution parity passed");
    return 0;
}
